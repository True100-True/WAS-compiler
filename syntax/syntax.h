#ifndef SYNTAX_H
#define SYNTAX_H

#include <stdbool.h>

#include "../lexer/lexer.h"

/*
representing function

AST_PROGRAM
AST_EXPRESSION_STATEMENT

AST_IF
AST_WHILE
AST_FUN

AST_CALL
AST_IDENTIFIER
AST_

AST_BREAK
AST_RETURN
*/

typedef enum AstType {
    AST_PROGRAM,
    AST_IMPORTS,
    AST_ALIAS,
    AST_FUNCTION,
    AST_TYPE,
    AST_ARGUMENTS,
    AST_ARGUMENT,
    AST_PARAMETER,
    AST_PARAMENTERS,
    AST_BLOCK,
    AST_VARIABLE,
    AST_IF,
    AST_WHILE,
    AST_BREAK,
    AST_RETURN,
    AST_EXPRESSION_STATEMENT,
    AST_ASSIGNMENT,
    AST_BINARY,
    AST_UNARY,
    AST_CALL,
    AST_QUALIFIED_NAME,
    AST_IDENTIFIER,
    AST_LITERAL,
    AST_DEBUG
} AstType;

typedef struct AstNode {
    AstType kind;
    Token token;

    struct AstNode *parent_node; // Parent node

    struct AstNode **child_node; // First child
    size_t child_node_count;
} AstNode;

typedef struct Parser {
    Lexer* lex;
    struct AstNode *root;
    Token current;
    unsigned int parenthesized_expression_depth;
    bool expression_terminator_consumed;
} Parser;

AstNode* parse(Parser *par);

#endif
