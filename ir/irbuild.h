#ifndef IR_BUILD_H
#define IR_BUILD_H

#include <stdint.h>
#include <stddef.h>
#include <stdlib.h>

typedef uint32_t IRValueId;
typedef uint32_t IRBlockId;
typedef uint32_t IRFunctionId;

typedef enum {
    IR_OPERAND_NONE,
    IR_OPERAND_VALUE,
    IR_OPERAND_IMMEDIATE,
    // Jump targets are instruction indexes in the containing IRBlock.
    IR_OPERAND_BLOCK,
    IR_OPERAND_FLOAT,
    IR_OPERAND_STRING,
    IR_OPERAND_SYMBOL
} IROperandKind;

typedef struct {
    const char *start;
    size_t length;
} IRText;

typedef struct {
    IROperandKind kind;
    union {
        IRValueId value;
        int64_t immediate;
        IRBlockId block;
        double floating;
        IRText text;
    } as;
} IROperand;

/// Helpers
static inline IROperand ir_operand_none(void) {
    return (IROperand){.kind = IR_OPERAND_NONE};
}
static inline IROperand ir_operand_value(IRValueId value) {
    return (IROperand){.kind = IR_OPERAND_VALUE, .as.value = value};
}
static inline IROperand ir_operand_immediate(int64_t immediate) {
    return (IROperand){.kind = IR_OPERAND_IMMEDIATE, .as.immediate = immediate};
}
static inline IROperand ir_operand_block(IRBlockId block) {
    return (IROperand){.kind = IR_OPERAND_BLOCK, .as.block = block};
}
static inline IROperand ir_operand_float(double floating) {
    return (IROperand){.kind = IR_OPERAND_FLOAT, .as.floating = floating};
}
static inline IROperand ir_operand_string(const char *start, size_t length) {
    return (IROperand){
        .kind = IR_OPERAND_STRING,
        .as.text = {.start = start, .length = length}
    };
}
static inline IROperand ir_operand_symbol(const char *start, size_t length) {
    return (IROperand){
        .kind = IR_OPERAND_SYMBOL,
        .as.text = {.start = start, .length = length}
    };
}

typedef enum {
    IR_OP_MOV,

    IR_OP_JMP, // jump
    IR_OP_JZ, // jump if zero
    IR_OP_JNE, // jump if not equal
    IR_OP_JGZ, // jump if greater then zero
    IR_OP_JLZ, // jump if less then zero
    IR_OP_JL, // jump if less
    IR_OP_JG, // jump if greater

    IR_OP_POP, // pop register
    IR_OP_PUSH, // push operand from lhs
    
    IR_OP_TEST, // test regs, mem, etc.
    IR_OP_CMP, // compare regs with mem
    
    IR_OP_ADD, // addition
    IR_OP_SUB, // subdivision
    IR_OP_MUL, // multiplication
    IR_OP_DIV, // division
    
    // CALL uses lhs for the callee, rhs for argument count, and dst for result.
    // Arguments are pushed right to left before the call.
    IR_OP_CALL,
    IR_OP_RETURN, // return

    IR_OP_LOAD_IMPORT, // load import
} IROpcode;

typedef struct {
    IROpcode opcode;
    IROperand dst;
    IROperand lhs;
    IROperand rhs;
} IRInstruction;

typedef struct {
    IRValueId *params;
    size_t param_count;

    IRBlockId *blocks;
    size_t block_count;
} IRFunction;

typedef struct {
    IRFunctionId id;
    IRText name;

    IRInstruction *instructions;
    size_t instruction_count;
    size_t instruction_capacity;
} IRBlock;

typedef struct {
    IRBlock *blocks;
    size_t count;
    size_t capacity;
} IRProgram;

static inline int init_block(IRBlock *block) {
    if (block == NULL)
        return 1;

    block->id = 0;
    block->name = (IRText){0};
    block->instructions = NULL;
    block->instruction_count = 0;
    block->instruction_capacity = 0;
    return 0;
}

static inline int init_program(IRProgram *program) {
    if (program == NULL)
        return 1;

    program->blocks = NULL;
    program->count = 0;
    program->capacity = 0;
    return 0;
}

static inline int append_instr(IRBlock *block, const IRInstruction *inst) {
    if (block == NULL || inst == NULL ||
        block->instruction_count > block->instruction_capacity)
        return 1;

    if (block->instruction_count == block->instruction_capacity) {
        size_t new_capacity = 8;
        if (block->instruction_capacity != 0) {
            if (block->instruction_capacity >
                (size_t)-1 / sizeof(*block->instructions) / 2)
                return 1;
            new_capacity = block->instruction_capacity * 2;
        }

        IRInstruction *new_instructions = (IRInstruction *)realloc(
            block->instructions, new_capacity * sizeof(*block->instructions));
        if (new_instructions == NULL)
            return 1;

        block->instructions = new_instructions;
        block->instruction_capacity = new_capacity;
    }

    block->instructions[block->instruction_count++] = *inst;
    return 0;
}

static inline int append_block(IRProgram *program, IRBlock block) {
    if (program == NULL || program->count > program->capacity)
        return 1;

    if (program->count == program->capacity) {
        size_t new_capacity = 8;
        if (program->capacity != 0) {
            if (program->capacity > (size_t)-1 / sizeof(*program->blocks) / 2)
                return 1;
            new_capacity = program->capacity * 2;
        }

        IRBlock *new_blocks = (IRBlock *)realloc(
            program->blocks, new_capacity * sizeof(*program->blocks));
        if (new_blocks == NULL)
            return 1;

        program->blocks = new_blocks;
        program->capacity = new_capacity;
    }

    program->blocks[program->count++] = block;
    return 0;
}

static inline IRBlock *find_block(IRProgram *program, IRBlockId id) {
    if (program == NULL)
        return NULL;

    for (size_t i = 0; i < program->count; ++i) {
        if (program->blocks[i].id == id)
            return &program->blocks[i];
    }
    return NULL;
}

static inline void kill_block(IRBlock *block) {
    if (block == NULL)
        return;

    free(block->instructions);
    block->instructions = NULL;
    block->instruction_count = 0;
    block->instruction_capacity = 0;
    block->id = 0;
    block->name = (IRText){0};
}
static inline void kill_program(IRProgram *program) {
    if (program == NULL)
        return;
    for (size_t i = 0; i < program->count; ++i)
        kill_block(&program->blocks[i]);
    free(program->blocks);
    program->blocks = NULL;
    program->count = 0;
    program->capacity = 0;
}

#endif
