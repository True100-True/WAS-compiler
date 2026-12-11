#include "lexer.h"

#include <ctype.h>
#include <stdbool.h>
#include <string.h>

typedef struct {
    const char *word;
    TokenType type;
} Keyword;

static const Keyword keywords[] = {
    {"IMPORTS", TOKEN_IMPORTS},
    {"ALIAS", TOKEN_ALIAS},
    {"fun", TOKEN_FUN},
    {"if", TOKEN_IF},
    {"else", TOKEN_ELSE},
    {"while", TOKEN_WHILE},
    {"break", TOKEN_BREAK},
    {"return", TOKEN_RETURN},
    {"int", TOKEN_TYPE_INT},
    {"str", TOKEN_TYPE_STR},
    {"float", TOKEN_TYPE_FLOAT},
    {"bool", TOKEN_TYPE_BOOL},
    {"void", TOKEN_TYPE_VOID},
    {"true", TOKEN_TRUE},
    {"false", TOKEN_FALSE},
};

void lexer_init(Lexer *lexer, const char *source, size_t length) {
    lexer->source = source;
    lexer->length = length;
    lexer->start = 0;
    lexer->current = 0;
    lexer->line = 1;
    lexer->column = 1;
    lexer->token_line = 1;
    lexer->token_column = 1;
}

static bool at_end(const Lexer *lexer) {
    return lexer->current >= lexer->length;
}

static char peek(const Lexer *lexer) {
    return at_end(lexer) ? '\0' : lexer->source[lexer->current];
}

static char peek_next(const Lexer *lexer) {
    return lexer->current + 1 >= lexer->length
        ? '\0'
        : lexer->source[lexer->current + 1];
}

static char advance(Lexer *lexer) {
    char c = lexer->source[lexer->current++];
    if (c == '\n') {
        lexer->line++;
        lexer->column = 1;
    } else {
        lexer->column++;
    }
    return c;
}

static bool match(Lexer *lexer, char expected) {
    if (at_end(lexer) || peek(lexer) != expected)
        return false;
    advance(lexer);
    return true;
}

static Token make_token(Lexer *lexer, TokenType type) {
    Token token;
    token.type = type;
    token.start = lexer->source + lexer->start;
    token.length = lexer->current - lexer->start;
    token.line = lexer->token_line;
    token.column = lexer->token_column;
    lexer->latest_token = token;
    return token;
}

static TokenType keyword_type(const char *start, size_t length) {
    size_t count = sizeof(keywords) / sizeof(keywords[0]);
    for (size_t i = 0; i < count; i++) {
        size_t word_length = strlen(keywords[i].word);
        if (word_length == length && memcmp(start, keywords[i].word, length) == 0)
            return keywords[i].type;
    }
    return TOKEN_IDENTIFIER;
}

static void skip_whitespace(Lexer *lexer) {
    while (!at_end(lexer)) {
        char c = peek(lexer);
        if (c == ' ' || c == '\r' || c == '\t' || c == '\n' || c == '\f' || c == '\v')
            advance(lexer);
        else
            break;
    }
}

Token lexer_next(Lexer *lexer) {
    skip_whitespace(lexer);
    lexer->start = lexer->current;
    lexer->token_line = lexer->line;
    lexer->token_column = lexer->column;

    if (at_end(lexer))
        return make_token(lexer, TOKEN_EOF);

    char c = advance(lexer);

    if (isalpha((unsigned char)c) || c == '_') {
        while (isalnum((unsigned char)peek(lexer)) || peek(lexer) == '_')
            advance(lexer);
        return make_token(lexer, keyword_type(lexer->source + lexer->start,
                                               lexer->current - lexer->start));
    }

    if (isdigit((unsigned char)c)) {
        while (isdigit((unsigned char)peek(lexer)))
            advance(lexer);
        if (peek(lexer) == '.' && isdigit((unsigned char)peek_next(lexer))) {
            advance(lexer);
            while (isdigit((unsigned char)peek(lexer)))
                advance(lexer);
            return make_token(lexer, TOKEN_FLOAT_LITERAL);
        }
        return make_token(lexer, TOKEN_INTEGER_LITERAL);
    }

    switch (c) {
    case '(': return make_token(lexer, TOKEN_LPAREN);
    case ')': return make_token(lexer, TOKEN_RPAREN);
    case '}': return make_token(lexer, TOKEN_RBRACE);
    case '{': return make_token(lexer, TOKEN_LBRACE);
    case '[': return make_token(lexer, TOKEN_LBRACKET);
    case ']': return make_token(lexer, TOKEN_RBRACKET);
    case ',': return make_token(lexer, TOKEN_COMMA);
    case ';': return make_token(lexer, TOKEN_SEMICOLON);
    case ':': return make_token(lexer, match(lexer, ':') ? TOKEN_COLON_COLON : TOKEN_UNKNOWN);
    case '+': return make_token(lexer, match(lexer, '+') ? TOKEN_PLUS_PLUS : TOKEN_PLUS);
    case '-': return make_token(lexer, match(lexer, '-') ? TOKEN_MINUS_MINUS : TOKEN_MINUS);
    case '*': return make_token(lexer, TOKEN_STAR);
    case '/': return make_token(lexer, TOKEN_SLASH);
    case '=': return make_token(lexer, match(lexer, '=') ? TOKEN_EQUAL : TOKEN_ASSIGN);
    case '!': return make_token(lexer, match(lexer, '=') ? TOKEN_NOT_EQUAL : TOKEN_UNKNOWN);
    case '>': return make_token(lexer, match(lexer, '=') ? TOKEN_GREATER_EQUAL : TOKEN_GREATER);
    case '<': return make_token(lexer, match(lexer, '=') ? TOKEN_LESS_EQUAL : TOKEN_LESS);
    case '#':
        if (match(lexer, '#')) {
            while (!at_end(lexer) && !(peek(lexer) == '#' && peek_next(lexer) == '#'))
                advance(lexer);
            if (at_end(lexer))
                return make_token(lexer, TOKEN_UNKNOWN);
            advance(lexer);
            advance(lexer);
            return make_token(lexer, TOKEN_BLOCK_COMMENT);
        }
        while (!at_end(lexer) && peek(lexer) != '\n')
            advance(lexer);
        return make_token(lexer, TOKEN_LINE_COMMENT);
    case '"':
        while (!at_end(lexer) && peek(lexer) != '"') {
            if (peek(lexer) == '\\') {
                advance(lexer);
                if (!at_end(lexer))
                    advance(lexer);
            } else {
                advance(lexer);
            }
        }
        if (at_end(lexer))
            return make_token(lexer, TOKEN_UNKNOWN);
        advance(lexer);
        return make_token(lexer, TOKEN_STRING_LITERAL);
    default:
        return make_token(lexer, TOKEN_UNKNOWN);
    }
}

const char *token_name(TokenType type) {
    switch (type) {
    case TOKEN_EOF: return "EOF";
    case TOKEN_UNKNOWN: return "UNKNOWN";
    case TOKEN_IDENTIFIER: return "IDENTIFIER";
    case TOKEN_IMPORTS: return "IMPORTS";
    case TOKEN_ALIAS: return "ALIAS";
    case TOKEN_FUN: return "FUN";
    case TOKEN_IF: return "IF";
    case TOKEN_ELSE: return "ELSE";
    case TOKEN_WHILE: return "WHILE";
    case TOKEN_BREAK: return "BREAK";
    case TOKEN_TYPE_INT: return "TYPE_INT";
    case TOKEN_TYPE_STR: return "TYPE_STR";
    case TOKEN_TYPE_FLOAT: return "TYPE_FLOAT";
    case TOKEN_TYPE_BOOL: return "TYPE_BOOL";
    case TOKEN_TYPE_VOID: return "TYPE_VOID";
    case TOKEN_INTEGER_LITERAL: return "INTEGER_LITERAL";
    case TOKEN_FLOAT_LITERAL: return "FLOAT_LITERAL";
    case TOKEN_STRING_LITERAL: return "STRING_LITERAL";
    case TOKEN_TRUE: return "TRUE";
    case TOKEN_FALSE: return "FALSE";
    case TOKEN_LPAREN: return "LPAREN";
    case TOKEN_RPAREN: return "RPAREN";
    case TOKEN_LBRACE: return "LBRACE";
    case TOKEN_RBRACE: return "RBRACE";
    case TOKEN_LBRACKET: return "LBRACKET";
    case TOKEN_RBRACKET: return "RBRACKET";
    case TOKEN_COMMA: return "COMMA";
    case TOKEN_SEMICOLON: return "SEMICOLON";
    case TOKEN_COLON_COLON: return "COLON_COLON";
    case TOKEN_ASSIGN: return "ASSIGN";
    case TOKEN_EQUAL: return "EQUAL";
    case TOKEN_NOT_EQUAL: return "NOT_EQUAL";
    case TOKEN_GREATER: return "GREATER";
    case TOKEN_GREATER_EQUAL: return "GREATER_EQUAL";
    case TOKEN_LESS: return "LESS";
    case TOKEN_LESS_EQUAL: return "LESS_EQUAL";
    case TOKEN_PLUS: return "PLUS";
    case TOKEN_MINUS: return "MINUS";
    case TOKEN_STAR: return "STAR";
    case TOKEN_SLASH: return "SLASH";
    case TOKEN_PLUS_PLUS: return "PLUS_PLUS";
    case TOKEN_MINUS_MINUS: return "MINUS_MINUS";
    case TOKEN_LINE_COMMENT: return "LINE_COMMENT";
    case TOKEN_BLOCK_COMMENT: return "BLOCK_COMMENT";
    case TOKEN_RETURN: return "RETURN";
    }
    return "UNKNOWN";
}
