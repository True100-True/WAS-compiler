#include "syntax.h"
#include "../lexer/lexer.h"
#include "../global/file.h"
#include "../global/msg.h"
#include "tree.h"

#include <stdbool.h>
#include <stddef.h>
#include <string.h>
#include <stdlib.h>

// The reason I dont write comments much is tha t 
// i would get the filthyfrank shit

static bool is_type(TokenType type) {
    return type == TOKEN_TYPE_INT || type == TOKEN_TYPE_STR ||
           type == TOKEN_TYPE_FLOAT || type == TOKEN_TYPE_BOOL ||
           type == TOKEN_TYPE_VOID;
}

static bool is_value(TokenType type) {
    return type == TOKEN_INTEGER_LITERAL || type == TOKEN_STRING_LITERAL ||
           type == TOKEN_FLOAT_LITERAL   || type == TOKEN_TRUE || 
           type == TOKEN_FALSE           || type == TOKEN_TYPE_VOID;
}

static Token scan(Parser *p);
static void advance(Parser *p);

static int precedence(TokenType type) {
    switch (type) {
    case TOKEN_ASSIGN: return 1;
    case TOKEN_EQUAL:
    case TOKEN_NOT_EQUAL:
    case TOKEN_GREATER:
    case TOKEN_GREATER_EQUAL:
    case TOKEN_LESS:
    case TOKEN_LESS_EQUAL: return 2;
    case TOKEN_PLUS:
    case TOKEN_MINUS: return 3;
    case TOKEN_STAR:
    case TOKEN_SLASH: return 4;
    default: return 0;
    }
}

bool consume(Parser *p, TokenType expected, char* failmsg, Token *rettk) {
    //printf("%s == %s?\n", token_name(p->current.type), token_name(expected));
    if (p->current.type == expected) {
        if (rettk != NULL)
            *rettk = p->current;
        advance(p);
        return true;
    }
    char buf[32];
    snprintf(buf, sizeof buf, failmsg, token_name(p->current.type));
    MSG err = {
        .message = buf,
        .line = p->current.line,
        .column = p->current.column,
        .source_line = get_line(g_file->source_file, p->current.line),
        .source_file = g_file->source_file_name
    };
    raise_error(err, 1);
    return false;
}

void fail(Parser *p, char* failmsg) {
    MSG err = {
        .message = failmsg,
        .line = p->current.line,
        .column = p->current.column,
        .source_line = get_line(g_file->source_file, p->current.line),
        .source_file = g_file->source_file_name
    };
    raise_error(err, 1);
}

void faill(Parser *p, char* failmsg) {
    MSG err = {
        .message = failmsg,
        .line = p->current.line,
        .column = p->current.column,
        .source_line = get_line(g_file->source_file, p->current.line),
        .source_file = g_file->source_file_name
    };
    raise_error(err, 0);
}

static Token scan(Parser *p) {
    Token token;
    do {
        token = lexer_next(p->lex);
    } while (token.type == TOKEN_LINE_COMMENT || token.type == TOKEN_BLOCK_COMMENT);
    if (token.type == TOKEN_UNKNOWN)
        fail(p, "invalid token");
    return token;
}

static void advance(Parser *p) {
    p->current = scan(p);
    //printf("ADV: %s\n", token_name(p->current.type));
}


/// AST BUILDING functions (helpers?) ------------------------------

AstNode *parse_expression(Parser *p, AstNode* parent, int min_precedence);
bool parse_variable(Parser *p, AstNode *parent);

bool parse_type(Parser *p, Token tk, AstNode *node) {
    if (!is_type(tk.type))
        return false;
    make_node(node, tk, AST_TYPE);
    (void)p;
    return true;
}

// TODO: add all of grammar functions declarations here
bool parse_if(Parser *p, AstNode *parent);
bool parse_while(Parser *p, AstNode *parent);

bool parse_statement(Parser *p, AstNode *parent) {
    if (p->current.type == TOKEN_EOF) {
        fail (p, "no code in current function.");
        return NULL;
    }
    switch (p->current.type) {
        case TOKEN_IF:
            if (!parse_if(p, parent))
                return false;
            break;
        case TOKEN_ELSE:
            fail (p, "expected if statement before else");
            break;
        case TOKEN_WHILE:
            if (!parse_while(p, parent))
                return false;
            break;
        case TOKEN_BREAK:;
            Token open;
            consume(p, TOKEN_BREAK, "expected TOKEN_BREAK (compiler bug)", &open);
            consume(p, TOKEN_SEMICOLON, "expected ';' after break statement", NULL);
            AstNode* break_me = create_child_node(parent);
            if (break_me == NULL) {
                fail(p, "required break");
                return false;
            }
            make_node(break_me, open, AST_BREAK);
            break;
        case TOKEN_RETURN:;
            Token open2;
            consume(p, TOKEN_RETURN, "expected TOKEN_RETURN (compiler bug)", &open2);
            
            AstNode* return_me = create_child_node(parent);
            make_node(return_me, open2, AST_RETURN);

            if (return_me == NULL) {
                fail(p, "required return");
                return false;
            }

            if (p->current.type == TOKEN_SEMICOLON) {
                consume(p, TOKEN_SEMICOLON, "expected ; got \"\"", NULL);
                break;
            }
            AstNode* expression_node2 = parse_expression(p, return_me, 2);
            if (expression_node2 == NULL) {
                fail(p, "expected expression");
                return false;
            }
            consume(p, TOKEN_SEMICOLON, "expected ; got \"\"", NULL);
            break;
        case TOKEN_SEMICOLON:
            advance(p);
            return true;
        default:
            if (is_type(p->current.type))
                return parse_variable(p, parent);
            
            //printf("current token: %s | line: %zu |value: %s\n", token_name(p->current.type), p->current.line, );
            
            AstNode* expression_node = parent;
            //make_node(expression_node, p->current, AST_DEBUG);
            

            Token start = p->current;
            AstNode* expression = parse_expression(p, expression_node, 0);
            if (expression == NULL) {
                fail(p, "expected statement");
                return false;
            }

            AstNode *statement = create_child_node(parent);
            if (statement == NULL)
                return false;
            make_node(statement, start, AST_EXPRESSION_STATEMENT);
            if (add_child_node(statement, expression) == NULL)
                return false;
            return true;
    }
    return true;
}

// stdio::print("Parameters");
// parse from  ^     to     ^
//             | params are |
//             | in here    |
AstNode* parse_parameters(Parser *p, AstNode* parent) {
    Token open;
    consume(p, TOKEN_LPAREN, "expected '(' got \"%s\"", &open);
    
    AstNode* args = create_child_node(parent);
    make_node(args, open, AST_PARAMENTERS);

    while (p->current.type != TOKEN_RPAREN) {
        Token ident = p->current;
        if (is_value(ident.type)) {
            advance(p);
        } else {
            consume(p, TOKEN_IDENTIFIER, "expected identifier got \"%s\"", &ident);
        }
        AstNode* arg = create_child_node(args);
        make_node(arg, ident, AST_PARAMETER);
        if (p->current.type == TOKEN_COMMA) {
            consume(p, TOKEN_COMMA, "--", NULL);
            continue;
        }
        break;
    }
    consume(p, TOKEN_RPAREN, "expected ')' got \"%s\"", NULL);
    return args;
}

AstNode* parse_body(Parser *p, AstNode *parent) {
    Token open;
    consume(p, TOKEN_LBRACE, "expected '{' got \"%s\"", &open);
    AstNode* body_node = create_child_node(parent);
    make_node(body_node, open, AST_BLOCK);
    while (p->current.type != TOKEN_RBRACE) {
        parse_statement(p, body_node);
    }
    consume(p, TOKEN_RBRACE, "expected '}' got \"%s\"", NULL);
    return body_node;
}

AstNode* parse_arguments(Parser *p, AstNode *parent) {
    Token open;
    consume(p, TOKEN_LPAREN, "expected '(' got \"%s\"", &open);
    AstNode* arguments = create_child_node(parent);
    while (p->current.type != TOKEN_RPAREN) {
        Token arg_type = p->current;
        //printf("cur: %s\n", token_name(arg_type.type));
        if (!is_type(arg_type.type)) {
            fail(p, "expected type of argument");
            return NULL; 
        } advance(p);
        Token arg_identifier = p->current;
        if (arg_identifier.type != TOKEN_IDENTIFIER) {
            fail (p, "expected identifier of argument");
            return NULL;
        } advance(p);

        AstNode* arg = create_child_node(arguments);
        make_node(arg, arg_identifier, AST_ARGUMENT);
        AstNode* arg_type_node = create_child_node(arg);
        make_node(arg_type_node,arg_type,AST_TYPE);
        if (p->current.type == TOKEN_COMMA) {
            advance(p);
            continue;
        }
        break;
    }
    consume(p, TOKEN_RPAREN, "expected ')' got \"%s\"", NULL);
    make_node(arguments, open,AST_ARGUMENTS);
    return arguments;
}

AstNode* parse_call(Parser *p, AstNode* parent) {
    Token open;
    if (!consume(p, TOKEN_LPAREN, "expected '(' before call arguments", &open))
        return NULL;

    AstNode* call = create_child_node(parent);
    if (call == NULL)
        return NULL;
    make_node(call, open, AST_CALL);

    AstNode* params = create_child_node(call);
    make_node(params, open, AST_PARAMENTERS);

    if (p->current.type != TOKEN_RPAREN) {
        for (;;) {
            //if (p->current.type == TOKEN_RPAREN)
            //    continue;
            Token cur = p->current;
            AstNode* expression_ = parse_expression(p, params, 1);
            if (expression_ == NULL)
                return NULL;

            AstNode* parameter = create_child_node(params);
            if (parameter == NULL)
                return NULL;
            make_node(parameter, cur, AST_PARAMETER);
            if (add_child_node(parameter, expression_) == NULL)
                return NULL;

            if (p->current.type != TOKEN_COMMA)
                break;
            advance(p);
        }
    }
    consume(p, TOKEN_RPAREN, "expected ')' after call arguments", NULL);
    //if (!consume(p, TOKEN_RPAREN, "expected ')' after call arguments", NULL))
    //    return NULL;
    //printf("after call token: %s\n", token_name(p->current.type));
    return call;
}

/// GRAMMAR defining functions -------------------------------------

// fun (void) main () {}
// TOKEN_FUN TOKEN_LPARENTH TOKEN_TYPE_VOID TOKEN_RPARENTH TOKEN_IDENTIFIER () TOKEN_CURLY
bool parse_function(Parser *p, AstNode *parent) {
    AstNode *function_node = create_child_node(parent);
    make_node(function_node, p->current, AST_FUNCTION);
    consume(p, TOKEN_FUN, "expected FUN (compiler bug)", NULL);

    consume(p, TOKEN_LPAREN, "expected '(' got \"%s\"", NULL);
    
    Token ret_type = p->current;
    AstNode *return_type_node = create_child_node(function_node);
    if (return_type_node == NULL)
        return false;
    if (!is_type(ret_type.type)) {
        fail(p, "expected return type");
        return false;
    }
    make_node(return_type_node, ret_type, AST_TYPE);
    advance(p);

    consume(p, TOKEN_RPAREN, "expected ')' got \"%s\"", NULL);
    
    AstNode* name_node = create_child_node(function_node);
    Token name;
    consume(p, TOKEN_IDENTIFIER, "expected identifier got \"%s\"", &name);
    make_node(name_node, name, AST_IDENTIFIER);
    AstNode* args = parse_arguments(p, function_node);
    if (args == NULL)
        return false;

    AstNode* body = parse_body(p, function_node);
    if (body == NULL)
        return false;

    return true;
}

// int a = 4;
// float y = x*7;
bool parse_variable(Parser *p, AstNode *parent) {
    AstNode* variable = create_child_node(parent);
    
    AstNode* type_node = create_child_node(variable);
    Token type = p->current;
    if (!parse_type(p, type, type_node))
        return false;
    make_node(variable, type, AST_VARIABLE);
    advance(p);
    
    AstNode* ident_node = create_child_node(variable);
    if (ident_node == NULL)
        return false;
    Token ident;
    if (!consume(p, TOKEN_IDENTIFIER, "expected identifier", &ident))
        return false;
    make_node(ident_node, ident, AST_IDENTIFIER);
    if (!consume(p, TOKEN_ASSIGN, "expected '='", NULL))
        return false;
    
    if (parse_expression(p, variable, 1) == NULL)
        return false;

    return true;
}

bool parse_if(Parser *p, AstNode *parent) {
    AstNode* if_statement = create_child_node(parent);
    Token open;
    consume(p, TOKEN_IF, "expected if statement got \"%s\" (likely compiler bug)", &open);
    make_node(if_statement, open, AST_IF);

    consume(p, TOKEN_LPAREN, "expected '(' got \"%s\"", NULL);
    AstNode* condition = parse_expression(p, if_statement, 1);
    if (condition == NULL) {
        fail(p, "required if statment");
        return false;
    }
    consume(p, TOKEN_RPAREN, "expected ')' got \"%s\"", NULL);

    AstNode* block = parse_body(p, if_statement);
    if (block == NULL) {
        fail(p, "expected if block");
        return false;
    }
    if (p->current.type == TOKEN_ELSE) {
        advance(p);
        if (p->current.type == TOKEN_IF) {
            parse_if(p, if_statement);
        } else {
            AstNode *else_body = parse_body(p, if_statement);
            if (else_body == NULL)
                return false;
        }
    }
    return true;
}

bool parse_while(Parser *p, AstNode *parent) {
    Token open;
    consume(p, TOKEN_WHILE, "expected while got \"%s\" (likely compiler bug)", &open);
    AstNode* while_node = create_child_node(parent);
    make_node(while_node, open, AST_WHILE);

    consume(p, TOKEN_LPAREN, "expected '(' got \"%s\"", NULL);
    AstNode* condition = parse_expression(p, while_node, 1);
    if (condition == NULL) {
        fail(p, "required expression");
        return false;
    }
    consume(p, TOKEN_RPAREN, "expected ')' got \"%s\"", NULL);

    AstNode* body = parse_body(p, while_node);
    if (body == NULL) {
        fail(p, "required body block");
        return false;
    }
    return true;
}

AstNode *parse_primary(Parser *p, AstNode *parent);
AstNode *parse_expression(Parser *p, AstNode *parent, int min_precedence) {
    p->expression_terminator_consumed = false;
    
    AstNode *left = parse_primary(p, parent);
    
    if (left == NULL)
        return NULL;

    while (!p->expression_terminator_consumed) {
    
        TokenType op_type = p->current.type;
        int op_precedence = precedence(op_type);
    
        if (op_precedence == 0 || op_precedence < min_precedence)
            break;
    
        Token op = p->current;
        advance(p);
        
        int next_min = op_precedence + (op_type == TOKEN_ASSIGN ? 0 : 1);
        
        AstNode *right = parse_expression(p, parent, next_min);
        if (right == NULL)
            return NULL;
        
        AstNode *combined = create_child_node(parent);
        if (combined == NULL)
            return NULL;
        
        make_node(combined, op, op_type == TOKEN_ASSIGN ? AST_ASSIGNMENT : AST_BINARY);
        
        if (add_child_node(combined, left) == NULL ||
            add_child_node(combined, right) == NULL)
            return NULL;
        
        left = combined;
    }
    return left;
}

// detect difference between
// function();
// stdio::function();
// variable name...
AstNode *parse_name(Parser *p, AstNode* parent) {
    Token ident;
    if (!consume(p, TOKEN_IDENTIFIER, "expected identifier got \"%s\"", &ident))
        return NULL;

    //printf("parsing name: %s\n", token_name(ident.type));
    AstNode* call = NULL;

    if (p->current.type == TOKEN_LPAREN) { // (    
        call = parse_call(p, parent);
        if (call == NULL) {
            fail(p, "required call node (compiler bug)");
            return NULL;
        }
        make_node(call, ident, AST_CALL);
        return call;
    } else if (p->current.type == TOKEN_COLON_COLON) { // ::
        advance(p);
        AstNode *member = parse_name(p, parent);
        if (member == NULL) {
            fail(p, "required call node (compiler bug)");
            return NULL;
        }

        AstNode *qualified = create_child_node(parent);
        if (qualified == NULL)
            return NULL;
        make_node(qualified, ident, AST_QUALIFIED_NAME);

        const char *member_end = member->token.start + member->token.length;
        qualified->token.length = (size_t)(member_end - ident.start);
        if (add_child_node(qualified, member) == NULL)
            return NULL;
        return qualified;
    } else {
        call = create_child_node(parent);
        make_node(call, ident, AST_EXPRESSION_STATEMENT);
        return call;
    }
    //printf("End of function ; p->current.type: %s\n", token_name(p->current.type));
    fail(p, "unexpected handling");
    return call;
}
    
AstNode *parse_primary(Parser *p, AstNode *parent) {
    Token token = p->current;
    AstNode *expression = NULL;

    if (token.type == TOKEN_INTEGER_LITERAL ||
        token.type == TOKEN_FLOAT_LITERAL ||
        token.type == TOKEN_STRING_LITERAL ||
        token.type == TOKEN_TRUE ||
        token.type == TOKEN_FALSE) {
        advance(p);

        expression = create_child_node(parent);
        if (expression == NULL)
            return NULL;
        make_node(expression, token, AST_LITERAL);
    } else if (token.type == TOKEN_IDENTIFIER) {
        expression = parse_name(p, parent);
        if (expression == NULL)
            return NULL;
    } else if (token.type == TOKEN_LPAREN) {
        advance(p);

        ++p->parenthesized_expression_depth;
        expression = parse_expression(p, parent, 1);
        --p->parenthesized_expression_depth;
        if (expression == NULL ||
            !consume(p, TOKEN_RPAREN, "expected ')' after expression", NULL))
            return NULL;
    } else if (token.type == TOKEN_PLUS || token.type == TOKEN_MINUS) {
        advance(p);

        AstNode *operand = parse_expression(p, parent, 5);
        if (operand == NULL)
            return NULL;

        expression = create_child_node(parent);
        if (expression == NULL)
            return NULL;
        make_node(expression, token, AST_UNARY);

        if (add_child_node(expression, operand) == NULL)
            return NULL;
    } else {
        faill(p, "expected an expression"); // faill throws error, but no return
        return NULL;
    }

    while (p->current.type == TOKEN_PLUS_PLUS ||
           p->current.type == TOKEN_MINUS_MINUS) {
        
        Token op = p->current;
        advance(p);

        AstNode *unary = create_child_node(parent);
        if (unary == NULL)
            return NULL;
        make_node(unary, op, AST_UNARY);

        if (add_child_node(unary, expression) == NULL)
            return NULL;

        expression = unary;
    }

    if (!p->expression_terminator_consumed && parent != NULL &&
        p->parenthesized_expression_depth == 0 &&
        (parent->kind == AST_BLOCK || parent->kind == AST_VARIABLE)) {
        if (p->current.type == TOKEN_SEMICOLON) {
            advance(p);
            p->expression_terminator_consumed = true;
        } else if (precedence(p->current.type) == 0) {
            fail(p, "expected ';' after expression");
            return NULL;
        }
    }

    return expression;
}

bool parse_imports(Parser *p, AstNode* parent) {
    Token open;
    consume(p, TOKEN_IMPORTS, "compiler bug", &open);
    AstNode* imports_node = create_child_node(parent);
    make_node(imports_node, open, AST_IMPORTS);
    consume(p, TOKEN_LBRACKET, "expected '[' got \"%s\"", NULL);
    while (p->current.type != TOKEN_RBRACKET) {
        //printf("cur: %s\n", token_name(p->current.type));
        //consume(p, TOKEN_STRING_LITERAL, "expected string got \"%s\"", NULL);
        if (p->current.type != TOKEN_STRING_LITERAL) {
            fail(p, "expected string");
            return false;
        }
        
        AstNode* pp = create_child_node(imports_node);
        if (pp == NULL) {
            fail(p, "invalid child");
            return false;
        }
        make_node(pp, p->current, AST_LITERAL);
        advance(p);
    }
    advance(p);
    return true;
}

bool parse_alias(Parser *p, AstNode* parent) {
    Token open;
    consume(p, TOKEN_ALIAS, "compiler bug", &open);
    AstNode* alias = create_child_node(parent);
    make_node(alias, open, AST_ALIAS);
    //
    Token ident = p->current;
    if (p->current.type != TOKEN_IDENTIFIER) {
        fail(p, "expected identifier");
        return false;
    }advance(p);
    consume(p, TOKEN_ASSIGN, "expected '=' got \"%s\"", NULL);
    Token strlit = p->current;
    if (p->current.type != TOKEN_STRING_LITERAL) {
        fail(p, "expected string literal");
        return false;
    }advance(p);

    consume(p, TOKEN_SEMICOLON, "expected ';'", NULL);

    AstNode* ident_node = create_child_node(alias);
    AstNode* strlit_node = create_child_node(ident_node);
    make_node(ident_node, ident, AST_IDENTIFIER);
    make_node(strlit_node, strlit, AST_LITERAL);

    return true;
}

/* top functions - fun, imports, alias, variables, expressions */
bool parse_top(Parser *par, Token tk, AstNode* parent) {
    switch (tk.type) {
        case TOKEN_FUN:
            if (!parse_function(par, parent))
                return false;
            break;
        case TOKEN_IMPORTS:
            if (!parse_imports(par, parent))
                return false;
            break;
        case TOKEN_ALIAS:
            if (!parse_alias(par, parent))
                return false;
            break;
        default:;
            if (is_type(tk.type))
                return parse_variable(par, parent);
            if (parse_statement(par, parent))
                return true;
            fail(par, "expected top functions");
            return false;
    }
    return true;
}

AstNode* parse(Parser *par) {
    // Init
    Lexer Llex;
    lexer_init(&Llex, g_file->source_file, g_file->source_len);
    par->lex = &Llex;
    par->parenthesized_expression_depth = 0;
    par->expression_terminator_consumed = false;

    AstNode *root = (AstNode *)calloc(1, sizeof(*root));
    if (root == NULL)
        return NULL;
    root->kind = AST_PROGRAM;

    par->root = root;
    par->current = scan(par);

    while (par->current.type != TOKEN_EOF) {
        //printf("TOP: %s\n", token_name(par->current.type));
        if (!parse_top(par, par->current, root))
            return NULL;
        //par->current = scan(par);
    }

    //print_ast_tree(root);
    return root;
}
