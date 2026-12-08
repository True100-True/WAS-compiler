#include "ir.h"

#include "../global/msg.h"
#include "../global/file.h"
#include "irbuild.h"

#include <stdbool.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

/*
This is an implementation of System V ABI (Linux/other unix's)
Meaning you can not use this compiler with other then Linux
Or if you are good enough you can develope a Windows version aswell

Make sure to change the warning

*/

static IRFunctionId current_id = 0;
static IRValueId next_value_id = 0;

typedef struct LoopContext {
    size_t *break_jumps;
    size_t break_count;
    size_t break_capacity;
    struct LoopContext *parent;
} LoopContext;

typedef struct {
    size_t indices[2];
    size_t count;
} ConditionBranches;

static LoopContext *current_loop = NULL;

static void warn(AstNode* at, char* message) {
    MSG warn =  {
        .message = message,
        .source_file = g_file->source_file_name,
        .column = at->token.column,
        .line = at->token.line,
        .source_line = get_line(g_file->source_file, at->token.line)
    };
    raise_warning(warn);
}

static void fail(AstNode* at, char* message) {
    MSG err =  {
        .message = message,
        .source_file = g_file->source_file_name,
        .column = at->token.column,
        .line = at->token.line,
        .source_line = get_line(g_file->source_file, at->token.line)
    };
    raise_error(err);
}

static bool climb_ast(AstNode* root, IRProgram* prog, IRBlock* startup);
static bool generate_if(AstNode* node, IRProgram* prog, IRBlock* block);
static bool generate_while(AstNode* node, IRProgram* prog, IRBlock* block);
static bool generate_call(AstNode* node, IRBlock* block, IROperand *result);
static AstNode *find_call_node(AstNode* node);
static bool generate_expression(AstNode* node, IRBlock* block,
                                IROperand *result);
static bool append_condition_branch(AstNode* node, IRBlock* block,
                                    IROpcode opcode, IROperand condition,
                                    ConditionBranches *branches);
static void patch_condition(ConditionBranches *branches, IRBlock* block,
                            IRBlockId target);

static bool append_instruction(AstNode* node, IRBlock* block,
                               const IRInstruction *instruction) {
    if (append_instr(block, instruction) != 0) {
        fail(node, "failed to append IR instruction");
        return false;
    }
    return true;
}

static IRBlockId instruction_target(AstNode* node, IRBlock* block) {
    if (block->instruction_count > UINT32_MAX) {
        fail(node, "too many instructions in block");
        return 0;
    }
    return (IRBlockId)block->instruction_count;
}

static bool get_symbol_operand(AstNode* node, IROperand *operand) {
    if (node == NULL || operand == NULL || node->token.start == NULL ||
        node->token.length == 0 || node->child_node_count != 0 ||
        (node->kind != AST_IDENTIFIER &&
         node->kind != AST_EXPRESSION_STATEMENT) ||
        node->token.type != TOKEN_IDENTIFIER)
        return false;

    *operand = ir_operand_symbol(node->token.start, node->token.length);
    return true;
}

static bool get_ir_operand(AstNode* node, IROperand *operand) {
    if (node == NULL || operand == NULL || node->token.start == NULL)
        return false;

    if (node->kind == AST_LITERAL) {
        switch (node->token.type) {
            case TOKEN_INTEGER_LITERAL:
                *operand = ir_operand_immediate(
                    strtoll(node->token.start, NULL, 10));
                return true;
            case TOKEN_FLOAT_LITERAL:
                *operand = ir_operand_float(strtod(node->token.start, NULL));
                return true;
            case TOKEN_STRING_LITERAL:
                *operand = ir_operand_string(node->token.start,
                                             node->token.length);
                return true;
            case TOKEN_TRUE:
                *operand = ir_operand_immediate(1);
                return true;
            case TOKEN_FALSE:
                *operand = ir_operand_immediate(0);
                return true;
            default:
                return false;
        }
    }

    return get_symbol_operand(node, operand);
}

static bool next_value(AstNode* node, IROperand *value) {
    if (next_value_id == UINT32_MAX) {
        fail(node, "too many IR values");
        return false;
    }
    *value = ir_operand_value(++next_value_id);
    return true;
}

static bool is_comparison(TokenType type) {
    return type == TOKEN_EQUAL || type == TOKEN_NOT_EQUAL ||
           type == TOKEN_GREATER || type == TOKEN_GREATER_EQUAL ||
           type == TOKEN_LESS || type == TOKEN_LESS_EQUAL;
}

static bool generate_comparison(AstNode* node, IRBlock* block,
                                IROperand *result) {
    if (node->child_node_count != 2 || node->child_node[0] == NULL ||
        node->child_node[1] == NULL || !is_comparison(node->token.type))
        return false;

    IROperand lhs;
    IROperand rhs;
    if (!generate_expression(node->child_node[0], block, &lhs) ||
        !generate_expression(node->child_node[1], block, &rhs))
        return false;

    IRInstruction compare = {
        .opcode = IR_OP_CMP,
        .dst = ir_operand_none(),
        .lhs = lhs,
        .rhs = rhs
    };
    if (!append_instruction(node, block, &compare) ||
        !next_value(node, result))
        return false;

    IROpcode true_opcode;
    switch (node->token.type) {
        case TOKEN_EQUAL: true_opcode = IR_OP_JZ; break;
        case TOKEN_NOT_EQUAL: true_opcode = IR_OP_JNE; break;
        case TOKEN_GREATER: true_opcode = IR_OP_JG; break;
        case TOKEN_GREATER_EQUAL: true_opcode = IR_OP_JG; break;
        case TOKEN_LESS: true_opcode = IR_OP_JL; break;
        case TOKEN_LESS_EQUAL: true_opcode = IR_OP_JL; break;
        default: return false;
    }

    ConditionBranches true_branches = {0};
    if (!append_condition_branch(node, block, true_opcode,
                                 ir_operand_none(), &true_branches))
        return false;
    if (node->token.type == TOKEN_GREATER_EQUAL ||
        node->token.type == TOKEN_LESS_EQUAL) {
        if (!append_condition_branch(node, block, IR_OP_JZ,
                                     ir_operand_none(), &true_branches))
            return false;
    }

    IRInstruction false_value = {
        .opcode = IR_OP_MOV,
        .dst = *result,
        .lhs = ir_operand_immediate(0),
        .rhs = ir_operand_none()
    };
    if (!append_instruction(node, block, &false_value))
        return false;

    size_t skip_true_index = block->instruction_count;
    IRInstruction skip_true = {
        .opcode = IR_OP_JMP,
        .dst = ir_operand_block(0),
        .lhs = ir_operand_none(),
        .rhs = ir_operand_none()
    };
    if (!append_instruction(node, block, &skip_true))
        return false;

    patch_condition(&true_branches, block, instruction_target(node, block));
    IRInstruction true_value = {
        .opcode = IR_OP_MOV,
        .dst = *result,
        .lhs = ir_operand_immediate(1),
        .rhs = ir_operand_none()
    };
    if (!append_instruction(node, block, &true_value))
        return false;

    block->instructions[skip_true_index].dst =
        ir_operand_block(instruction_target(node, block));
    return true;
}

static bool generate_expression(AstNode* node, IRBlock* block,
                                IROperand *result) {
    if (node == NULL || result == NULL)
        return false;
    if (get_ir_operand(node, result))
        return true;

    if ((node->kind == AST_EXPRESSION_STATEMENT ||
         node->kind == AST_PARAMETER) &&
        node->child_node_count == 1) {
        return generate_expression(node->child_node[0], block, result);
    }

    if (node->kind == AST_CALL)
        return generate_call(node, block, result);
    if (node->kind == AST_QUALIFIED_NAME) {
        if (find_call_node(node) != NULL)
            return generate_call(node, block, result);
        if (node->token.start == NULL || node->token.length == 0)
            return false;
        *result = ir_operand_symbol(node->token.start, node->token.length);
        return true;
    }

    if (node->kind == AST_BINARY) {
        if (node->child_node_count != 2 || node->child_node[0] == NULL ||
            node->child_node[1] == NULL)
            return false;

        if (is_comparison(node->token.type))
            return generate_comparison(node, block, result);

        IROperand lhs;
        IROperand rhs;
        if (!generate_expression(node->child_node[0], block, &lhs) ||
            !generate_expression(node->child_node[1], block, &rhs))
            return false;

        IROpcode opcode;
        switch (node->token.type) {
            case TOKEN_PLUS: opcode = IR_OP_ADD; break;
            case TOKEN_MINUS: opcode = IR_OP_SUB; break;
            case TOKEN_STAR: opcode = IR_OP_MUL; break;
            case TOKEN_SLASH: opcode = IR_OP_DIV; break;
            default: return false;
        }

        IROperand value;
        if (!next_value(node, &value))
            return false;
        IRInstruction instruction = {
            .opcode = opcode,
            .dst = value,
            .lhs = lhs,
            .rhs = rhs
        };
        if (!append_instruction(node, block, &instruction))
            return false;
        *result = value;
        return true;
    }

    if (node->kind == AST_ASSIGNMENT) {
        if (node->child_node_count != 2)
            return false;

        IROperand destination;
        IROperand value;
        if (!get_symbol_operand(node->child_node[0], &destination) ||
            !generate_expression(node->child_node[1], block, &value))
            return false;

        IRInstruction instruction = {
            .opcode = IR_OP_MOV,
            .dst = destination,
            .lhs = value,
            .rhs = ir_operand_none()
        };
        if (!append_instruction(node, block, &instruction))
            return false;
        *result = destination;
        return true;
    }

    if (node->kind == AST_UNARY && node->child_node_count == 1 &&
        node->child_node[0] != NULL) {
        AstNode *value_node = node->child_node[0];
        if (node->token.type == TOKEN_PLUS_PLUS ||
            node->token.type == TOKEN_MINUS_MINUS) {
            IROperand destination;
            IROperand old_value;
            if (!get_symbol_operand(value_node, &destination))
                return false;

            if (!next_value(node, &old_value))
                return false;
            IRInstruction save = {
                .opcode = IR_OP_MOV,
                .dst = old_value,
                .lhs = destination,
                .rhs = ir_operand_none()
            };
            if (!append_instruction(node, block, &save))
                return false;

            IRInstruction update = {
                .opcode = node->token.type == TOKEN_PLUS_PLUS
                    ? IR_OP_ADD : IR_OP_SUB,
                .dst = destination,
                .lhs = destination,
                .rhs = ir_operand_immediate(1)
            };
            if (!append_instruction(node, block, &update))
                return false;
            *result = old_value;
            return true;
        }

        if (node->token.type == TOKEN_PLUS ||
            node->token.type == TOKEN_MINUS) {
            IROperand value;
            if (!generate_expression(value_node, block, &value))
                return false;
            if (node->token.type == TOKEN_PLUS) {
                *result = value;
                return true;
            }
            IROperand negated;
            if (!next_value(node, &negated))
                return false;
            IRInstruction negate = {
                .opcode = IR_OP_SUB,
                .dst = negated,
                .lhs = ir_operand_immediate(0),
                .rhs = value
            };
            if (!append_instruction(node, block, &negate))
                return false;
            *result = negated;
            return true;
        }
    }

    return false;
}

// Renamed children to branches so it makes more sense

static bool generate_import(AstNode* node, IRBlock* block) {
    AstNode** imports = NULL;
    size_t count = 0;

    get_node_children(node, &imports, &count);

    if (count == 0) {
        warn(node, "no imports");
        return true;
    }

    for (size_t i = 0; i < count; i++) {
        if (imports[i] == NULL || imports[i]->token.start == NULL) {
            fail(node, "invalid import");
            return false;
        }
        IRInstruction import = {
            .opcode = IR_OP_LOAD_IMPORT,
            .lhs = ir_operand_string(imports[i]->token.start,
                                     imports[i]->token.length),
            .rhs = ir_operand_none(),
            .dst = ir_operand_none(),
        };
        if (!append_instruction(imports[i], block, &import))
            return false;
    }
    return true;
}

static bool generate_variable(AstNode* node, IRBlock* block) {
    AstNode** values = NULL;
    size_t count = 0;
    get_node_children(node, &values, &count);

    if (count != 3 || values[0] == NULL || values[1] == NULL ||
        values[2] == NULL || values[0]->kind != AST_TYPE ||
        values[1]->kind != AST_IDENTIFIER) {
        fail(node, "invalid variable declaration");
        return false;
    }

    IROperand destination = ir_operand_symbol(values[1]->token.start,
                                               values[1]->token.length);
    IROperand value;
    if (!generate_expression(values[2], block, &value)) {
        fail(values[2], "variable initializer is not supported yet");
        return false;
    }

    IRInstruction instruction = {
        .opcode = IR_OP_MOV,
        .dst = destination,
        .lhs = value,
        .rhs = ir_operand_none()
    };
    return append_instruction(node, block, &instruction);
}

static bool append_condition_branch(AstNode* node, IRBlock* block,
                                    IROpcode opcode, IROperand condition,
                                    ConditionBranches *branches) {
    if (branches->count >= sizeof(branches->indices) /
                           sizeof(branches->indices[0])) {
        fail(node, "too many branches in condition");
        return false;
    }

    size_t index = block->instruction_count;
    IRInstruction branch = {
        .opcode = opcode,
        .dst = ir_operand_block(0),
        .lhs = condition,
        .rhs = ir_operand_none()
    };
    if (!append_instruction(node, block, &branch))
        return false;
    branches->indices[branches->count++] = index;
    return true;
}

static bool generate_condition(AstNode* node, IRBlock* block,
                               ConditionBranches *branches) {
    if (node == NULL || branches == NULL)
        return false;

    bool is_comparison = false;
    if (node->kind == AST_BINARY) {
        switch (node->token.type) {
            case TOKEN_EQUAL:
            case TOKEN_NOT_EQUAL:
            case TOKEN_GREATER:
            case TOKEN_GREATER_EQUAL:
            case TOKEN_LESS:
            case TOKEN_LESS_EQUAL:
                is_comparison = true;
                break;
            default:
                break;
        }
    }

    if (!is_comparison) {
        IROperand condition;
        if (!generate_expression(node, block, &condition))
            return false;
        IRInstruction test = {
            .opcode = IR_OP_TEST,
            .dst = ir_operand_none(),
            .lhs = condition,
            .rhs = ir_operand_none()
        };
        if (!append_instruction(node, block, &test))
            return false;
        return append_condition_branch(node, block, IR_OP_JZ,
                                       ir_operand_none(), branches);
    }

    if (node->child_node_count != 2 || node->child_node[0] == NULL ||
        node->child_node[1] == NULL)
        return false;

    IROpcode false_opcode;
    switch (node->token.type) {
        case TOKEN_EQUAL: false_opcode = IR_OP_JNE; break;
        case TOKEN_NOT_EQUAL: false_opcode = IR_OP_JZ; break;
        case TOKEN_GREATER: false_opcode = IR_OP_JL; break;
        case TOKEN_GREATER_EQUAL: false_opcode = IR_OP_JL; break;
        case TOKEN_LESS: false_opcode = IR_OP_JG; break;
        case TOKEN_LESS_EQUAL: false_opcode = IR_OP_JG; break;
        default: return false;
    }

    IROperand lhs;
    IROperand rhs;
    if (!generate_expression(node->child_node[0], block, &lhs) ||
        !generate_expression(node->child_node[1], block, &rhs))
        return false;

    IRInstruction compare = {
        .opcode = IR_OP_CMP,
        .dst = ir_operand_none(),
        .lhs = lhs,
        .rhs = rhs
    };
    if (!append_instruction(node, block, &compare))
        return false;

    if (!append_condition_branch(node, block, false_opcode,
                                 ir_operand_none(), branches))
        return false;

    if (node->token.type == TOKEN_GREATER_EQUAL ||
        node->token.type == TOKEN_LESS_EQUAL) {
        if (!append_condition_branch(node, block, IR_OP_JZ,
                                     ir_operand_none(), branches))
            return false;
    }
    return true;
}

static void patch_condition(ConditionBranches *branches, IRBlock* block,
                            IRBlockId target) {
    for (size_t i = 0; i < branches->count; i++)
        block->instructions[branches->indices[i]].dst =
            ir_operand_block(target);
}

static bool generate_return(AstNode* node, IRBlock* block) {
    AstNode** children = NULL;
    size_t count = 0;
    get_node_children(node, &children, &count);
    IRInstruction ret = {
        .opcode = IR_OP_RETURN,
        .dst = ir_operand_none(),
        .lhs = ir_operand_none(),
        .rhs = ir_operand_none()
    };

    if (count > 1 || (count == 1 && children == NULL)) {
        fail(node, "invalid return value");
        return false;
    }

    if (count == 1) {
        if (children[0] == NULL ||
            !generate_expression(children[0], block, &ret.lhs)) {
            fail(node, "return expression is not supported yet");
            return false;
        }
    }

    return append_instruction(node, block, &ret);
}

static bool generate_break(AstNode* node, IRBlock* block) {
    if (current_loop == NULL) {
        fail(node, "break is only valid inside a loop");
        return false;
    }

    size_t index = block->instruction_count;
    IRInstruction jump = {
        .opcode = IR_OP_JMP,
        .dst = ir_operand_block(0),
        .lhs = ir_operand_none(),
        .rhs = ir_operand_none()
    };
    if (!append_instruction(node, block, &jump))
        return false;

    if (current_loop->break_count == current_loop->break_capacity) {
        size_t new_capacity = current_loop->break_capacity == 0
            ? 4 : current_loop->break_capacity * 2;
        if (new_capacity < current_loop->break_capacity ||
            new_capacity > (size_t)-1 / sizeof(*current_loop->break_jumps)) {
            fail(node, "too many break statements");
            return false;
        }
        size_t *new_jumps = (size_t *)realloc(current_loop->break_jumps,
                                               new_capacity * sizeof(*new_jumps));
        if (new_jumps == NULL) {
            fail(node, "not enough memory");
            return false;
        }
        current_loop->break_jumps = new_jumps;
        current_loop->break_capacity = new_capacity;
    }
    current_loop->break_jumps[current_loop->break_count++] = index;
    return true;
}

static AstNode *find_call_node(AstNode* node) {
    while (node != NULL && node->kind == AST_QUALIFIED_NAME) {
        if (node->child_node_count != 1)
            return NULL;
        node = node->child_node[0];
    }
    return node != NULL && node->kind == AST_CALL ? node : NULL;
}

static bool generate_call(AstNode* node, IRBlock* block, IROperand *result) {
    if (node == NULL || result == NULL || node->token.start == NULL ||
        node->token.length == 0 ||
        (node->kind != AST_CALL && node->kind != AST_QUALIFIED_NAME))
        return false;

    AstNode *call = find_call_node(node);
    if (call == NULL) {
        fail(node, "invalid call expression");
        return false;
    }

    AstNode *parameters = get_child(call, AST_PARAMENTERS);
    if (parameters == NULL) {
        fail(node, "invalid call parameters");
        return false;
    }

    AstNode** arguments = NULL;
    size_t count = 0;
    get_node_children(parameters, &arguments, &count);
    if (count > (size_t)INT64_MAX ||
        count > (size_t)-1 / sizeof(IROperand)) {
        fail(node, "too many call arguments");
        return false;
    }

    IROperand *values = NULL;
    if (count > 0) {
        values = (IROperand *)malloc(count * sizeof(*values));
        if (values == NULL) {
            fail(node, "not enough memory");
            return false;
        }
    }

    for (size_t i = 0; i < count; i++) {
        if (arguments[i] == NULL ||
            !generate_expression(arguments[i], block, &values[i])) {
            free(values);
            fail(node, "call is invalid");
            return false;
        }

        if (values[i].kind == IR_OPERAND_SYMBOL) {
            IROperand snapshot;
            if (!next_value(arguments[i], &snapshot)) {
                free(values);
                return false;
            }
            IRInstruction save = {
                .opcode = IR_OP_MOV,
                .dst = snapshot,
                .lhs = values[i],
                .rhs = ir_operand_none()
            };
            if (!append_instruction(arguments[i], block, &save)) {
                free(values);
                return false;
            }
            values[i] = snapshot;
        }
    }

    for (size_t i = count; i > 0; i--) {
        IRInstruction push = {
            .opcode = IR_OP_PUSH,
            .dst = ir_operand_none(),
            .lhs = values[i - 1],
            .rhs = ir_operand_none()
        };
        if (!append_instruction(node, block, &push)) {
            free(values);
            return false;
        }
    }
    free(values);

    if (!next_value(node, result))
        return false;
    IRInstruction instruction = {
        .opcode = IR_OP_CALL,
        .dst = *result,
        .lhs = ir_operand_symbol(node->token.start, node->token.length),
        .rhs = ir_operand_immediate((int64_t)count)
    };
    return append_instruction(node, block, &instruction);
}

static bool generate_expression_statement(AstNode* node, IRBlock* block) {
    if (node->child_node_count == 0)
        return true;
    if (node->child_node_count != 1 || node->child_node[0] == NULL) {
        fail(node, "invalid expression statement");
        return false;
    }

    AstNode *expression = node->child_node[0];
    IROperand result;
    if (!generate_expression(expression, block, &result)) {
        fail(expression, "expression is not supported yet");
        return false;
    }
    return true;
}

static bool generate_if(AstNode* node, IRProgram* prog, IRBlock* block) {
    AstNode** children = NULL;
    size_t count = 0;
    get_node_children(node, &children, &count);
    if (count < 2 || count > 3 || children[0] == NULL ||
        children[1] == NULL || children[1]->kind != AST_BLOCK) {
        fail(node, "invalid if statement");
        return false;
    }

    ConditionBranches exits = {0};
    if (!generate_condition(children[0], block, &exits)) {
        fail(children[0], "if condition is not supported yet");
        return false;
    }
    if (!climb_ast(children[1], prog, block))
        return false;

    if (count == 3) {
        if (children[2] == NULL ||
            (children[2]->kind != AST_BLOCK &&
             children[2]->kind != AST_IF)) {
            fail(node, "invalid else body");
            return false;
        }
        size_t skip_else_index = block->instruction_count;
        IRInstruction skip_else = {
            .opcode = IR_OP_JMP,
            .dst = ir_operand_block(0),
            .lhs = ir_operand_none(),
            .rhs = ir_operand_none()
        };
        if (!append_instruction(node, block, &skip_else))
            return false;

        IRBlockId else_target = instruction_target(node, block);
        patch_condition(&exits, block, else_target);
        if (children[2]->kind == AST_IF) {
            if (!generate_if(children[2], prog, block))
                return false;
        } else if (!climb_ast(children[2], prog, block)) {
            return false;
        }
        IRBlockId end_target = instruction_target(node, block);
        block->instructions[skip_else_index].dst = ir_operand_block(end_target);
        return true;
    }

    patch_condition(&exits, block, instruction_target(node, block));
    return true;
}

static bool generate_while(AstNode* node, IRProgram* prog, IRBlock* block) {
    AstNode** children = NULL;
    size_t count = 0;
    get_node_children(node, &children, &count);
    if (count != 2 || children[0] == NULL || children[1] == NULL ||
        children[1]->kind != AST_BLOCK) {
        fail(node, "invalid while statement");
        return false;
    }

    IRBlockId condition_target = instruction_target(node, block);
    ConditionBranches exits = {0};
    if (!generate_condition(children[0], block, &exits)) {
        fail(children[0], "while condition is not supported yet");
        return false;
    }

    LoopContext loop = {
        .break_jumps = NULL,
        .break_count = 0,
        .break_capacity = 0,
        .parent = current_loop
    };
    current_loop = &loop;
    bool body_generated = climb_ast(children[1], prog, block);
    current_loop = loop.parent;
    if (!body_generated) {
        free(loop.break_jumps);
        return false;
    }

    IRInstruction repeat = {
        .opcode = IR_OP_JMP,
        .dst = ir_operand_block(condition_target),
        .lhs = ir_operand_none(),
        .rhs = ir_operand_none()
    };
    if (!append_instruction(node, block, &repeat)) {
        free(loop.break_jumps);
        return false;
    }

    IRBlockId exit_target = instruction_target(node, block);
    patch_condition(&exits, block, exit_target);
    for (size_t i = 0; i < loop.break_count; i++)
        block->instructions[loop.break_jumps[i]].dst =
            ir_operand_block(exit_target);
    free(loop.break_jumps);
    return true;
}

static bool climb_ast(AstNode* root, IRProgram* prog, IRBlock* startup) {
    if (root == NULL || prog == NULL || startup == NULL) {
        if (root != NULL)
            fail(root, "invalid IR generation context");
        return false;
    }

    AstNode** branches = NULL;
    size_t branch_count = 0;
    get_node_children(root, &branches, &branch_count);

    for (size_t i = 0; i < branch_count; i++) {
        AstNode* cur_node = branches[i];
        if (cur_node == NULL) {
            fail(root, "invalid syntax tree child");
            return false;
        }

        switch (cur_node->kind) {
            /// TOP FUNCTIONS
            case AST_IMPORTS:
                if (!generate_import(cur_node, startup))
                    return false;
                break;
            case AST_ALIAS:
                break;
            case AST_FUNCTION: {
                if (current_id == UINT32_MAX) {
                    fail(cur_node, "too many functions");
                    return false;
                }
                IRBlock function_block = {0};
                init_block(&function_block);
                function_block.id = ++current_id;
                AstNode *name = get_child(cur_node, AST_IDENTIFIER);
                if (name == NULL || name->token.start == NULL ||
                    name->token.length == 0) {
                    fail(cur_node, "function has no name");
                    kill_block(&function_block);
                    return false;
                }
                function_block.name = (IRText){
                    .start = name->token.start,
                    .length = name->token.length
                };
                AstNode *body = get_child(cur_node, AST_BLOCK);
                if (body == NULL ||
                    !climb_ast(body, prog, &function_block)) {
                    kill_block(&function_block);
                    fail(cur_node, "failed to parse function body");
                    return false;
                }
                if (append_block(prog, function_block) != 0) {
                    kill_block(&function_block);
                    fail(cur_node, "failed to append function block");
                    return false;
                }
                break;
            }
            case AST_VARIABLE:
                if (!generate_variable(cur_node, startup))
                    return false;
                break;

            /// OTHERS
            case AST_RETURN:
                if (root->kind == AST_PROGRAM) {
                    fail(cur_node, "invalid, has to be inside of function");
                    return false;
                }
                if (!generate_return(cur_node, startup))
                    return false;
                break;
            case AST_BREAK:
                if (!generate_break(cur_node, startup))
                    return false;
                break;
            case AST_WHILE:
                if (!generate_while(cur_node, prog, startup))
                    return false;
                break;
            case AST_IF:
                if (!generate_if(cur_node, prog, startup))
                    return false;
                break;
            case AST_EXPRESSION_STATEMENT:
                if (!generate_expression_statement(cur_node, startup))
                    return false;
                break;
            default:
                warn(cur_node, "not fully supported yet");
                break;
        }
    }
    return true;
}
// G e t    f i s t e d    l i k e    E l m o
IRProgram* generate_ir(AstNode* AST) {
    if (AST == NULL)
        return NULL;

    IRProgram* prog = (IRProgram *)malloc(sizeof *prog);
    if (prog == NULL) {
        fail(AST, "not enough memory");
        return NULL;
    }
    init_program(prog);

    current_id = 0;
    next_value_id = 0;
    current_loop = NULL;

    IRBlock entry_block = {0};
    init_block(&entry_block);
    entry_block.id = current_id;

    if (!climb_ast(AST, prog, &entry_block)) {
        kill_block(&entry_block);
        kill_program(prog);
        free(prog);
        fail(AST, "failed to generate IR");
        return NULL;
    }

    IRBlock *main_function = NULL;
    for (size_t i = 0; i < prog->count; i++) {
        IRText name = prog->blocks[i].name;
        if (name.length == 4 && name.start != NULL &&
            memcmp(name.start, "main", 4) == 0) {
            main_function = &prog->blocks[i];
            break;
        }
    }
    if (main_function == NULL) {
        kill_block(&entry_block);
        kill_program(prog);
        free(prog);
        fail(AST, "main function not found");
        return NULL;
    }

    // Start the program by calling main.
    IRInstruction instr = {
        .opcode = IR_OP_CALL,
        .dst = ir_operand_none(),
        .lhs = ir_operand_symbol(main_function->name.start,
                                 main_function->name.length),
        .rhs = ir_operand_immediate(0)
    };
    if (append_instr(&entry_block, &instr) != 0) {
        kill_block(&entry_block);
        kill_program(prog);
        free(prog);
        fail(AST, "failed to append main call to entry block");
        return NULL;
    }

    entry_block.name = (IRText){.start = "entry", .length = 5};
    if (append_block(prog, entry_block) != 0) {
        kill_block(&entry_block);
        kill_program(prog);
        free(prog);
        fail(AST, "failed to append entry block");
        return NULL;
    }

    return prog;
}
