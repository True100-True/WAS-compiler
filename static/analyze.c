#include "analyze.h"

#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <string.h>

#include "../syntax/tree.h"
#include "../syntax/syntax.h"

#include "../global/msg.h"
#include "../global/file.h"

// "Your the dynamic array dude" fuck
#include "dynamic_array.h"
#include "dynamic_scope.h"

/*
LIST:
[ ] static variable pulling (see docs)
[ ] loop unroling
[ ] advanced optimization 
[ ] detect redefinitions and raise warning (shadowing)
*/

// enjoy the 1000 line mathematics function\
// nasa says ur supposted to write max 60 line 
// who the fuck is commanding the art of programing
// a picture has to be precise
// but abstract art has to be banana
// same with ai, I used ai  here because I lack the braincells for multiple sutff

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
    MSG warn =  {
        .message = message,
        .source_file = g_file->source_file_name,
        .column = at->token.column,
        .line = at->token.line,
        .source_line = get_line(g_file->source_file, at->token.line)
    };
    raise_error(warn, 1);
}

static void expect(AstNode* node, AstType expected_kind, char* failmsg) {
    if (get_child(node, expected_kind) == NULL)
        fail(node, failmsg);
}

// Why? appending this funtion, for self documenting reasons
static const char* get_value(AstNode* node) {
    if (node == NULL)
        return NULL;
    const char* start = node->token.start;
    size_t len = node->token.length;
    char* copy = malloc(len+1);
    if (copy == NULL)
        fail(node, "not enough memory");
    memcpy(copy, start, len);
    copy[len] = '\0';
    return copy;
}

static char *decode_import_path(const char *literal) {
    if (literal == NULL)
        return NULL;

    size_t literal_length = strlen(literal);
    if (literal_length < 2 || literal[0] != '"' ||
        literal[literal_length - 1] != '"')
        return NULL;

    char *path = (char *)malloc(literal_length - 1);
    if (path == NULL)
        return NULL;

    size_t path_length = 0;
    for (size_t i = 1; i + 1 < literal_length; ++i) {
        if (literal[i] == '\\' && i + 2 < literal_length)
            ++i;
        path[path_length++] = literal[i];
    }
    path[path_length] = '\0';
    return path;
}

static bool import_matches_namespace(const char *import_literal,
                                     const char *namespace,
                                     size_t namespace_length,
                                     const char *alias_path) {
    char *path = decode_import_path(import_literal);
    if (path == NULL)
        return false;

    bool matches = alias_path != NULL && strcmp(path, alias_path) == 0;
    if (!matches) {
        char *base = strrchr(path, '/');
        char *windows_base = strrchr(path, '\\');
        if (windows_base != NULL && (base == NULL || windows_base > base))
            base = windows_base;
        base = base == NULL ? path : base + 1;

        size_t base_length = strlen(base);
        char *shared_object_suffix = strstr(base, ".so");
        if (shared_object_suffix != NULL &&
            (shared_object_suffix[3] == '\0' ||
             shared_object_suffix[3] == '.')) {
            base_length = (size_t)(shared_object_suffix - base);
        } else if (base_length >= 6 &&
                   strcmp(base + base_length - 6, ".dylib") == 0) {
            base_length -= 6;
        } else if (base_length >= 4 &&
                   strcmp(base + base_length - 4, ".dll") == 0) {
            base_length -= 4;
        }

        matches = base_length == namespace_length &&
                  memcmp(base, namespace, namespace_length) == 0;
    }

    free(path);
    return matches;
}

static size_t qualified_namespace_length(const AstNode *node) {
    if (node == NULL || node->token.start == NULL)
        return 0;

    size_t length = 0;
    while (length < node->token.length) {
        char character = node->token.start[length];
        if (!((character >= 'a' && character <= 'z') ||
              (character >= 'A' && character <= 'Z') ||
              character == '_' ||
              (length > 0 && character >= '0' && character <= '9')))
            break;
        ++length;
    }
    return length;
}

// proceede_X

static Scope global_scope_storage;
Scope *global_scope = &global_scope_storage;
static w_array all_imports = {0};
static size_t analysis_loop_depth = 0;

static w_array aliases = {0};
bool proceed_alias(AstNode* node) {
    if (node == NULL || node->kind != AST_ALIAS)
        return false;
    if (aliases.capacity == 0)
        init_arr(&aliases);

    AstNode *identifier = get_child(node, AST_IDENTIFIER);
    AstNode *literal = get_child(identifier, AST_LITERAL);
    if (identifier == NULL || literal == NULL ||
        identifier->token.start == NULL || literal->token.start == NULL ||
        identifier->token.length == 0 || literal->token.length < 2 ||
        literal->token.type != TOKEN_STRING_LITERAL ||
        literal->token.start[0] != '"' ||
        literal->token.start[literal->token.length - 1] != '"') {
        fail(node, "invalid alias declaration");
        return false;
    }

    const char *alias_start = identifier->token.start;
    size_t alias_length = identifier->token.length;
    const char *path_start = literal->token.start + 1;
    size_t raw_path_length = literal->token.length - 2;
    char *path = (char *)malloc(raw_path_length + 1);
    char *key = (char *)malloc(alias_length + 1);
    if (path == NULL || key == NULL) {
        free(path);
        free(key);
        fail(node, "not enough memory");
        return false;
    }

    size_t path_length = 0;
    for (size_t i = 0; i < raw_path_length; ++i) {
        if (path_start[i] == '\\' && i + 1 < raw_path_length)
            ++i;
        path[path_length++] = path_start[i];
    }
    path[path_length] = '\0';
    memcpy(key, alias_start, alias_length);
    key[alias_length] = '\0';

    for (size_t i = 0; i < aliases.count; ++i) {
        if (strcmp(aliases.words[i].key, key) == 0) {
            free(path);
            free(key);
            fail(node, "alias already defined");
            return false;
        }
    }

    if (aliases.count == aliases.capacity) {
        if (aliases.capacity > (size_t)-1 / sizeof(*aliases.words) / 2) {
            free(path);
            free(key);
            fail(node, "too many aliases");
            return false;
        }
        size_t new_capacity = aliases.capacity == 0 ? 8 : aliases.capacity * 2;
        word *new_words = (word *)realloc(
            aliases.words, new_capacity * sizeof(*aliases.words));
        if (new_words == NULL) {
            free(path);
            free(key);
            fail(node, "not enough memory");
            return false;
        }
        aliases.words = new_words;
        aliases.capacity = new_capacity;
    }
    aliases.words[aliases.count++] = (word){.key = key, .string = path};
    return true;
}

static bool rewrite_aliases(AstNode *root) {
    if (root == NULL)
        return false;

    size_t stack_capacity = 16;
    size_t stack_count = 1;
    AstNode **stack = (AstNode **)malloc(stack_capacity * sizeof(*stack));
    if (stack == NULL) {
        fail(root, "not enough memory");
        return false;
    }
    stack[0] = root;

    while (stack_count > 0) {
        AstNode *current = stack[--stack_count];
        if (current == NULL)
            continue;

        bool is_outer_qualified_name = current->kind == AST_QUALIFIED_NAME &&
            (current->parent_node == NULL ||
             current->parent_node->kind != AST_QUALIFIED_NAME);
        if (is_outer_qualified_name && current->token.start != NULL &&
            g_file != NULL && g_file->source_file != NULL) {
            size_t namespace_length = qualified_namespace_length(current);
            size_t separator = namespace_length;
            while (separator < current->token.length &&
                   (current->token.start[separator] == ' ' ||
                    current->token.start[separator] == '\t' ||
                    current->token.start[separator] == '\r' ||
                    current->token.start[separator] == '\n'))
                ++separator;
            if (namespace_length == 0 || separator + 1 >= current->token.length ||
                current->token.start[separator] != ':' ||
                current->token.start[separator + 1] != ':') {
                fail(current, "invalid qualified name");
                free(stack);
                return false;
            }

            const char *alias_path = NULL;
            for (size_t i = 0; i < aliases.count; ++i) {
                if (strlen(aliases.words[i].key) == namespace_length &&
                    memcmp(aliases.words[i].key, current->token.start,
                           namespace_length) == 0) {
                    alias_path = aliases.words[i].string;
                    break;
                }
            }

            bool imported = false;
            for (size_t i = 0; i < all_imports.count; ++i) {
                if (import_matches_namespace(all_imports.words[i].string,
                                             current->token.start,
                                             namespace_length, alias_path)) {
                    imported = true;
                    break;
                }
            }
            if (!imported) {
                fail(current, "qualified name uses an unimported library");
                free(stack);
                return false;
            }

            if (alias_path != NULL) {
                size_t replacement_length = strlen(alias_path);
                uintptr_t source_address =
                    (uintptr_t)(void *)g_file->source_file;
                uintptr_t token_address =
                    (uintptr_t)(const void *)current->token.start;
                if (token_address >= source_address &&
                    token_address - source_address <= g_file->source_len) {
                    size_t source_offset =
                        (size_t)(token_address - source_address);
                    if (namespace_length <= g_file->source_len - source_offset) {
                        size_t source_cursor = source_offset + namespace_length;
                        size_t expanded_capacity = replacement_length +
                            (g_file->source_len - source_cursor) + 1;
                        if (expanded_capacity < replacement_length) {
                            fail(current, "qualified name is too large");
                            free(stack);
                            return false;
                        }

                        char *expanded = (char *)malloc(expanded_capacity);
                        if (expanded == NULL) {
                            fail(current, "not enough memory");
                            free(stack);
                            return false;
                        }
                        memcpy(expanded, alias_path, replacement_length);
                        size_t expanded_length = replacement_length;
                        size_t member_count = 0;
                        bool malformed = false;

                        for (;;) {
                            while (source_cursor < g_file->source_len &&
                                   (g_file->source_file[source_cursor] == ' ' ||
                                    g_file->source_file[source_cursor] == '\t' ||
                                    g_file->source_file[source_cursor] == '\r' ||
                                    g_file->source_file[source_cursor] == '\n'))
                                ++source_cursor;
                            if (source_cursor >= g_file->source_len ||
                                g_file->source_len - source_cursor < 2 ||
                                g_file->source_file[source_cursor] != ':' ||
                                g_file->source_file[source_cursor + 1] != ':')
                                break;

                            source_cursor += 2;
                            while (source_cursor < g_file->source_len &&
                                   (g_file->source_file[source_cursor] == ' ' ||
                                    g_file->source_file[source_cursor] == '\t' ||
                                    g_file->source_file[source_cursor] == '\r' ||
                                    g_file->source_file[source_cursor] == '\n'))
                                ++source_cursor;

                            size_t member_start = source_cursor;
                            if (source_cursor >= g_file->source_len ||
                                !((g_file->source_file[source_cursor] >= 'a' &&
                                   g_file->source_file[source_cursor] <= 'z') ||
                                  (g_file->source_file[source_cursor] >= 'A' &&
                                   g_file->source_file[source_cursor] <= 'Z') ||
                                  g_file->source_file[source_cursor] == '_')) {
                                malformed = true;
                                break;
                            }
                            ++source_cursor;
                            while (source_cursor < g_file->source_len &&
                                   ((g_file->source_file[source_cursor] >= 'a' &&
                                     g_file->source_file[source_cursor] <= 'z') ||
                                    (g_file->source_file[source_cursor] >= 'A' &&
                                     g_file->source_file[source_cursor] <= 'Z') ||
                                    (g_file->source_file[source_cursor] >= '0' &&
                                     g_file->source_file[source_cursor] <= '9') ||
                                    g_file->source_file[source_cursor] == '_'))
                                ++source_cursor;

                            expanded[expanded_length++] = ':';
                            expanded[expanded_length++] = ':';
                            size_t member_length = source_cursor - member_start;
                            memcpy(expanded + expanded_length,
                                   g_file->source_file + member_start,
                                   member_length);
                            expanded_length += member_length;
                            ++member_count;
                        }

                        if (malformed || member_count == 0) {
                            free(expanded);
                            fail(current, "invalid qualified name");
                            free(stack);
                            return false;
                        }
                        expanded[expanded_length] = '\0';
                        current->token.start = expanded;
                        current->token.length = expanded_length;
                    }
                }
            }
        }

        for (size_t i = current->child_node_count; i > 0; --i) {
            if (stack_count == stack_capacity) {
                if (stack_capacity > (size_t)-1 / sizeof(*stack) / 2) {
                    fail(current, "syntax tree is too large");
                    free(stack);
                    return false;
                }
                size_t new_capacity = stack_capacity * 2;
                AstNode **new_stack = (AstNode **)realloc(
                    stack, new_capacity * sizeof(*stack));
                if (new_stack == NULL) {
                    fail(current, "not enough memory");
                    free(stack);
                    return false;
                }
                stack = new_stack;
                stack_capacity = new_capacity;
            }
            stack[stack_count++] = current->child_node[i - 1];
        }
    }

    free(stack);
    return true;
}
// A GOOD % of this is AI, because I am lazy
bool proceed_math(AstNode* node, Scope* scope) {
    typedef struct {
        AstNode *node;
        size_t next_child;
        TokenType child_types[2];
    } MathFrame;

#define FOLD_TO_LITERAL(target, literal_type, literal_text, literal_length)       \
    do {                                                                          \
        size_t text_length = (literal_length);                                    \
        if (text_length == SIZE_MAX) {                                             \
            fail((target), "folded value is too large");                          \
            free(frames);                                                         \
            return false;                                                         \
        }                                                                         \
        char *stored_text = (char *)malloc(text_length + 1);                      \
        if (stored_text == NULL) {                                                 \
            fail((target), "not enough memory");                                  \
            free(frames);                                                         \
            return false;                                                         \
        }                                                                         \
        memcpy(stored_text, (literal_text), text_length);                         \
        stored_text[text_length] = '\0';                                          \
        Token stored_token = (target)->token;                                      \
        stored_token.type = (literal_type);                                        \
        stored_token.start = stored_text;                                          \
        stored_token.length = text_length;                                         \
        while ((target)->child_node_count > 0) {                                   \
            if (!remove_child((target), (target)->child_node[0])) {                \
                fail((target), "failed simplifying expression");                  \
                free(frames);                                                     \
                return false;                                                     \
            }                                                                     \
        }                                                                         \
        (target)->kind = AST_LITERAL;                                              \
        (target)->token = stored_token;                                            \
    } while (0)

    if (node == NULL) {
        return false;
    }

    size_t frame_capacity = 16;
    size_t frame_count = 1;
    MathFrame *frames = (MathFrame *)malloc(frame_capacity * sizeof(*frames));
    if (frames == NULL) {
        fail(node, "not enough memory");
        return false;
    }
    frames[0] = (MathFrame){
        .node = node,
        .next_child = 0,
        .child_types = {TOKEN_UNKNOWN, TOKEN_UNKNOWN}
    };

    while (frame_count > 0) {
        MathFrame *frame = &frames[frame_count - 1];
        AstNode *current = frame->node;
        if (current == NULL) {
            free(frames);
            return false;
        }

        if (current->kind == AST_VARIABLE) {
            while (frame->next_child < current->child_node_count) {
                AstNode *child = current->child_node[frame->next_child];
                if (child == NULL) {
                    fail(current, "invalid expression tree");
                    free(frames);
                    return false;
                }
                if (child->kind != AST_TYPE && child->kind != AST_IDENTIFIER)
                    break;
                ++frame->next_child;
            }
        }

        if (frame->next_child < current->child_node_count) {
            size_t child_index = frame->next_child++;
            AstNode *child = current->child_node[child_index];
            if (child == NULL) {
                fail(current, "invalid expression tree");
                free(frames);
                return false;
            }

            if (frame_count == frame_capacity) {
                if (frame_capacity > (size_t)-1 / sizeof(*frames) / 2) {
                    fail(current, "expression is too large");
                    free(frames);
                    return false;
                }
                size_t new_capacity = frame_capacity * 2;
                MathFrame *new_frames = (MathFrame *)realloc(
                    frames, new_capacity * sizeof(*frames));
                if (new_frames == NULL) {
                    fail(current, "not enough memory");
                    free(frames);
                    return false;
                }
                frames = new_frames;
                frame_capacity = new_capacity;
            }
            frames[frame_count++] = (MathFrame){
                .node = child,
                .next_child = 0,
                .child_types = {TOKEN_UNKNOWN, TOKEN_UNKNOWN}
            };
            continue;
        }

        TokenType result_type = TOKEN_UNKNOWN;
        bool valid = true;
        switch (current->kind) {
        case AST_VARIABLE: {
            size_t expression_count = 0;
            for (size_t i = 0; i < current->child_node_count; ++i) {
                AstNode *child = current->child_node[i];
                if (child != NULL && child->kind != AST_TYPE &&
                    child->kind != AST_IDENTIFIER)
                    ++expression_count;
            }
            if (expression_count != 1) {
                valid = false;
                break;
            }
            TokenType initializer_type = frame->child_types[0];
            if (initializer_type != TOKEN_UNKNOWN &&
                initializer_type != current->token.type) {
                valid = false;
            } else {
                result_type = current->token.type;
            }
            break;
        }

        case AST_LITERAL:
            if (current->child_node_count != 0) {
                valid = false;
            } else if (current->token.type == TOKEN_INTEGER_LITERAL) {
                result_type = TOKEN_TYPE_INT;
            } else if (current->token.type == TOKEN_FLOAT_LITERAL) {
                result_type = TOKEN_TYPE_FLOAT;
            } else if (current->token.type == TOKEN_STRING_LITERAL) {
                result_type = TOKEN_TYPE_STR;
            } else if (current->token.type == TOKEN_TRUE ||
                       current->token.type == TOKEN_FALSE) {
                result_type = TOKEN_TYPE_BOOL;
            } else {
                valid = false;
            }
            break;

        case AST_RETURN:
            if (current->child_node_count == 0) {
                result_type = TOKEN_TYPE_VOID;
            } else if (current->child_node_count == 1) {
                result_type = frame->child_types[0];
            } else {
                valid = false;
            }
            break;

        case AST_EXPRESSION_STATEMENT:
        case AST_PARAMETER:
            if (current->child_node_count == 1) {
                result_type = frame->child_types[0];
            } else if (current->child_node_count == 0 &&
                       current->token.type == TOKEN_IDENTIFIER) {
                bool found = false;
                if (scope != NULL) {
                    for (size_t i = 0; i < scope->count; ++i) {
                        AstNode *binding = scope->nodes[i];
                        AstNode *identifier = NULL;
                        AstNode *type = NULL;
                        const char *name_start = NULL;
                        size_t name_length = 0;

                        if (binding == NULL)
                            continue;
                        if (binding->kind == AST_VARIABLE) {
                            identifier = get_child(binding, AST_IDENTIFIER);
                            if (identifier != NULL) {
                                name_start = identifier->token.start;
                                name_length = identifier->token.length;
                            }
                            type = get_child(binding, AST_TYPE);
                            if (type == NULL)
                                result_type = binding->token.type;
                        } else if (binding->kind == AST_ARGUMENT) {
                            name_start = binding->token.start;
                            name_length = binding->token.length;
                            type = get_child(binding, AST_TYPE);
                        }

                        if (name_start == NULL || current->token.start == NULL ||
                            name_length != current->token.length ||
                            memcmp(name_start, current->token.start, name_length) != 0)
                            continue;

                        if (type != NULL)
                            result_type = type->token.type;
                        found = true;
                        break;
                    }
                }
                if (!found) {
                    fail(current, "undefined variable");
                    free(frames);
                    return false;
                }
            } else if (current->kind == AST_PARAMETER &&
                       current->child_node_count == 0 &&
                       current->token.type == TOKEN_INTEGER_LITERAL) {
                result_type = TOKEN_TYPE_INT;
            } else if (current->kind == AST_PARAMETER &&
                       current->child_node_count == 0 &&
                       current->token.type == TOKEN_FLOAT_LITERAL) {
                result_type = TOKEN_TYPE_FLOAT;
            } else if (current->kind == AST_PARAMETER &&
                       current->child_node_count == 0 &&
                       current->token.type == TOKEN_STRING_LITERAL) {
                result_type = TOKEN_TYPE_STR;
            } else if (current->kind == AST_PARAMETER &&
                       current->child_node_count == 0 &&
                       (current->token.type == TOKEN_TRUE ||
                        current->token.type == TOKEN_FALSE)) {
                result_type = TOKEN_TYPE_BOOL;
            } else {
                valid = false;
            }
            break;

        case AST_QUALIFIED_NAME:
            if (current->child_node_count == 1) {
                result_type = frame->child_types[0];
            } else {
                valid = false;
            }
            break;

        case AST_BINARY: {
            if (current->child_node_count != 2) {
                valid = false;
                break;
            }
            TokenType left_type = frame->child_types[0];
            TokenType right_type = frame->child_types[1];
            bool left_numeric = left_type == TOKEN_TYPE_INT ||
                                left_type == TOKEN_TYPE_FLOAT;
            bool right_numeric = right_type == TOKEN_TYPE_INT ||
                                 right_type == TOKEN_TYPE_FLOAT;
            bool has_unknown_type = left_type == TOKEN_UNKNOWN ||
                                    right_type == TOKEN_UNKNOWN;

            switch (current->token.type) {
            case TOKEN_PLUS:
            case TOKEN_MINUS:
            case TOKEN_STAR:
            case TOKEN_SLASH:
                if (has_unknown_type) {
                    result_type = TOKEN_UNKNOWN;
                } else if (left_numeric && right_numeric) {
                    result_type = left_type == TOKEN_TYPE_FLOAT ||
                                  right_type == TOKEN_TYPE_FLOAT
                        ? TOKEN_TYPE_FLOAT
                        : TOKEN_TYPE_INT;
                } else {
                    valid = false;
                }
                break;
            case TOKEN_EQUAL:
            case TOKEN_NOT_EQUAL:
                if (!has_unknown_type && left_type != right_type &&
                    !(left_numeric && right_numeric)) {
                    valid = false;
                } else {
                    result_type = TOKEN_TYPE_BOOL;
                }
                break;
            case TOKEN_GREATER:
            case TOKEN_GREATER_EQUAL:
            case TOKEN_LESS:
            case TOKEN_LESS_EQUAL:
                if (!has_unknown_type && !(left_numeric && right_numeric)) {
                    valid = false;
                } else {
                    result_type = TOKEN_TYPE_BOOL;
                }
                break;
            default:
                valid = false;
                break;
            }

            if (valid && left_numeric && right_numeric &&
                (current->token.type == TOKEN_PLUS ||
                 current->token.type == TOKEN_MINUS ||
                 current->token.type == TOKEN_STAR ||
                 current->token.type == TOKEN_SLASH) &&
                current->child_node[0]->kind == AST_LITERAL &&
                current->child_node[1]->kind == AST_LITERAL &&
                current->child_node[0]->token.start != NULL &&
                current->child_node[1]->token.start != NULL) {
                AstNode *left_node = current->child_node[0];
                AstNode *right_node = current->child_node[1];
                char *left_text = (char *)malloc(left_node->token.length + 1);
                char *right_text = (char *)malloc(right_node->token.length + 1);
                if (left_text == NULL || right_text == NULL) {
                    free(left_text);
                    free(right_text);
                    fail(current, "not enough memory");
                    free(frames);
                    return false;
                }
                memcpy(left_text, left_node->token.start, left_node->token.length);
                left_text[left_node->token.length] = '\0';
                memcpy(right_text, right_node->token.start, right_node->token.length);
                right_text[right_node->token.length] = '\0';

                char *left_end = NULL;
                char *right_end = NULL;
                long double left_number = strtold(left_text, &left_end);
                long double right_number = strtold(right_text, &right_end);
                bool parsed = left_end == left_text + left_node->token.length &&
                              right_end == right_text + right_node->token.length;
                free(left_text);
                free(right_text);

                if (parsed && (current->token.type != TOKEN_SLASH ||
                               right_number != 0.0L)) {
                    long double folded_number = 0.0L;
                    switch (current->token.type) {
                    case TOKEN_PLUS: folded_number = left_number + right_number; break;
                    case TOKEN_MINUS: folded_number = left_number - right_number; break;
                    case TOKEN_STAR: folded_number = left_number * right_number; break;
                    case TOKEN_SLASH: folded_number = left_number / right_number; break;
                    default: break;
                    }

                    if (folded_number - folded_number == 0.0L) {
                        char folded_text[128];
                        int folded_length;
                        TokenType literal_type;
                        if (result_type == TOKEN_TYPE_INT) {
                            const long double exact_integer_limit = 9007199254740991.0L;
                            if (folded_number <= -exact_integer_limit ||
                                folded_number >= exact_integer_limit)
                                break;
                            long long folded_integer = (long long)folded_number;
                            folded_length = snprintf(folded_text, sizeof(folded_text),
                                                     "%lld", folded_integer);
                            literal_type = TOKEN_INTEGER_LITERAL;
                        } else {
                            folded_length = snprintf(folded_text, sizeof(folded_text),
                                                     "%.21Lg", folded_number);
                            literal_type = TOKEN_FLOAT_LITERAL;
                            if (folded_length > 0 &&
                                folded_length < (int)sizeof(folded_text) &&
                                strchr(folded_text, '.') == NULL &&
                                strchr(folded_text, 'e') == NULL &&
                                strchr(folded_text, 'E') == NULL) {
                                folded_text[folded_length++] = '.';
                                folded_text[folded_length++] = '0';
                                folded_text[folded_length] = '\0';
                            }
                        }
                        if (folded_length > 0 &&
                            folded_length < (int)sizeof(folded_text)) {
                            FOLD_TO_LITERAL(current, literal_type, folded_text,
                                            (size_t)folded_length);
                        }
                    }
                }
            }
            break;
        }

        case AST_ASSIGNMENT: {
            if (current->child_node_count != 2) {
                valid = false;
                break;
            }
            AstNode *left = current->child_node[0];
            if (left->kind != AST_EXPRESSION_STATEMENT ||
                left->child_node_count != 0 ||
                left->token.type != TOKEN_IDENTIFIER) {
                valid = false;
            } else if (frame->child_types[0] != TOKEN_UNKNOWN &&
                       frame->child_types[1] != TOKEN_UNKNOWN &&
                       frame->child_types[0] != frame->child_types[1]) {
                valid = false;
            } else {
                result_type = frame->child_types[0];
            }
            break;
        }

        case AST_UNARY: {
            if (current->child_node_count != 1) {
                valid = false;
                break;
            }
            TokenType operand_type = frame->child_types[0];
            bool operand_numeric = operand_type == TOKEN_TYPE_INT ||
                                   operand_type == TOKEN_TYPE_FLOAT;
            AstNode *operand = current->child_node[0];
            if (current->token.type == TOKEN_PLUS ||
                current->token.type == TOKEN_MINUS) {
                if (operand_type != TOKEN_UNKNOWN && !operand_numeric)
                    valid = false;
                result_type = operand_type;
            } else if (current->token.type == TOKEN_PLUS_PLUS ||
                       current->token.type == TOKEN_MINUS_MINUS) {
                if (operand->kind != AST_EXPRESSION_STATEMENT ||
                    operand->child_node_count != 0 ||
                    operand->token.type != TOKEN_IDENTIFIER ||
                    !operand_numeric)
                    valid = false;
                result_type = operand_type;
            } else {
                valid = false;
            }

            if (valid &&
                (current->token.type == TOKEN_PLUS ||
                 current->token.type == TOKEN_MINUS) &&
                operand->kind == AST_LITERAL &&
                (operand->token.type == TOKEN_INTEGER_LITERAL ||
                 operand->token.type == TOKEN_FLOAT_LITERAL) &&
                operand->token.start != NULL) {
                char *operand_text = (char *)malloc(operand->token.length + 1);
                if (operand_text == NULL) {
                    fail(current, "not enough memory");
                    free(frames);
                    return false;
                }
                memcpy(operand_text, operand->token.start, operand->token.length);
                operand_text[operand->token.length] = '\0';
                char *operand_end = NULL;
                long double folded_number = strtold(operand_text, &operand_end);
                bool parsed = operand_end == operand_text + operand->token.length;
                free(operand_text);

                if (parsed) {
                    if (current->token.type == TOKEN_MINUS)
                        folded_number = -folded_number;
                    if (folded_number - folded_number == 0.0L) {
                        char folded_text[128];
                        int folded_length;
                        TokenType literal_type;
                        if (operand_type == TOKEN_TYPE_INT) {
                            const long double exact_integer_limit = 9007199254740991.0L;
                            if (folded_number <= -exact_integer_limit ||
                                folded_number >= exact_integer_limit)
                                break;
                            long long folded_integer = (long long)folded_number;
                            folded_length = snprintf(folded_text, sizeof(folded_text),
                                                     "%lld", folded_integer);
                            literal_type = TOKEN_INTEGER_LITERAL;
                        } else {
                            folded_length = snprintf(folded_text, sizeof(folded_text),
                                                     "%.21Lg", folded_number);
                            literal_type = TOKEN_FLOAT_LITERAL;
                            if (folded_length > 0 &&
                                folded_length < (int)sizeof(folded_text) &&
                                strchr(folded_text, '.') == NULL &&
                                strchr(folded_text, 'e') == NULL &&
                                strchr(folded_text, 'E') == NULL) {
                                folded_text[folded_length++] = '.';
                                folded_text[folded_length++] = '0';
                                folded_text[folded_length] = '\0';
                            }
                        }
                        if (folded_length > 0 &&
                            folded_length < (int)sizeof(folded_text)) {
                            FOLD_TO_LITERAL(current, literal_type, folded_text,
                                            (size_t)folded_length);
                        }
                    }
                }
            }
            break;
        }

        case AST_PARAMENTERS:
            result_type = TOKEN_UNKNOWN;
            break;

        case AST_CALL: {
            if (current->child_node_count != 1 ||
                current->child_node[0]->kind != AST_PARAMENTERS) {
                valid = false;
                break;
            }
            AstNode *callee = NULL;
            if (scope != NULL && current->token.start != NULL) {
                for (size_t i = 0; i < scope->count; ++i) {
                    AstNode *binding = scope->nodes[i];
                    if (binding == NULL || binding->kind != AST_FUNCTION)
                        continue;
                    AstNode *identifier = get_child(binding, AST_IDENTIFIER);
                    if (identifier == NULL || identifier->token.start == NULL ||
                        identifier->token.length != current->token.length ||
                        memcmp(identifier->token.start, current->token.start,
                               current->token.length) != 0)
                        continue;
                    callee = binding;
                    AstNode *type = get_child(binding, AST_TYPE);
                    if (type != NULL)
                        result_type = type->token.type;
                    break;
                }
            }

            if (callee != NULL &&
                current->child_node[0]->child_node_count == 0) {
                AstNode *arguments = get_child(callee, AST_ARGUMENTS);
                AstNode *body = get_child(callee, AST_BLOCK);
                if (arguments != NULL && arguments->child_node_count == 0 &&
                    body != NULL && body->child_node_count == 1 &&
                    body->child_node[0]->kind == AST_RETURN &&
                    body->child_node[0]->child_node_count == 1) {
                    AstNode *return_expression = body->child_node[0]->child_node[0];
                    size_t scan_capacity = 16;
                    size_t scan_count = 1;
                    AstNode **scan_nodes = (AstNode **)malloc(
                        scan_capacity * sizeof(*scan_nodes));
                    if (scan_nodes == NULL) {
                        fail(current, "not enough memory");
                        free(frames);
                        return false;
                    }
                    scan_nodes[0] = return_expression;
                    bool constant_expression = true;

                    while (scan_count > 0 && constant_expression) {
                        AstNode *part = scan_nodes[--scan_count];
                        if (part == NULL) {
                            constant_expression = false;
                            break;
                        }
                        switch (part->kind) {
                        case AST_LITERAL:
                            if (part->child_node_count != 0 ||
                                (part->token.type != TOKEN_INTEGER_LITERAL &&
                                 part->token.type != TOKEN_FLOAT_LITERAL &&
                                 part->token.type != TOKEN_STRING_LITERAL &&
                                 part->token.type != TOKEN_TRUE &&
                                 part->token.type != TOKEN_FALSE))
                                constant_expression = false;
                            break;
                        case AST_BINARY:
                            if (part->child_node_count != 2 ||
                                (part->token.type != TOKEN_PLUS &&
                                 part->token.type != TOKEN_MINUS &&
                                 part->token.type != TOKEN_STAR &&
                                 part->token.type != TOKEN_SLASH &&
                                 part->token.type != TOKEN_EQUAL &&
                                 part->token.type != TOKEN_NOT_EQUAL &&
                                 part->token.type != TOKEN_GREATER &&
                                 part->token.type != TOKEN_GREATER_EQUAL &&
                                 part->token.type != TOKEN_LESS &&
                                 part->token.type != TOKEN_LESS_EQUAL))
                                constant_expression = false;
                            break;
                        case AST_UNARY:
                            if (part->child_node_count != 1 ||
                                (part->token.type != TOKEN_PLUS &&
                                 part->token.type != TOKEN_MINUS))
                                constant_expression = false;
                            break;
                        case AST_EXPRESSION_STATEMENT:
                            if (part->child_node_count != 1)
                                constant_expression = false;
                            break;
                        default:
                            constant_expression = false;
                            break;
                        }

                        if (!constant_expression)
                            break;
                        for (size_t i = part->child_node_count; i > 0; --i) {
                            if (scan_count == scan_capacity) {
                                if (scan_capacity > (size_t)-1 /
                                    sizeof(*scan_nodes) / 2) {
                                    constant_expression = false;
                                    break;
                                }
                                size_t new_capacity = scan_capacity * 2;
                                AstNode **new_nodes = (AstNode **)realloc(
                                    scan_nodes, new_capacity * sizeof(*scan_nodes));
                                if (new_nodes == NULL) {
                                    free(scan_nodes);
                                    fail(current, "not enough memory");
                                    free(frames);
                                    return false;
                                }
                                scan_nodes = new_nodes;
                                scan_capacity = new_capacity;
                            }
                            scan_nodes[scan_count++] = part->child_node[i - 1];
                        }
                    }
                    free(scan_nodes);

                    if (constant_expression &&
                        proceed_math(return_expression, NULL) &&
                        return_expression->kind == AST_LITERAL) {
                        TokenType return_type = TOKEN_UNKNOWN;
                        switch (return_expression->token.type) {
                        case TOKEN_INTEGER_LITERAL: return_type = TOKEN_TYPE_INT; break;
                        case TOKEN_FLOAT_LITERAL: return_type = TOKEN_TYPE_FLOAT; break;
                        case TOKEN_STRING_LITERAL: return_type = TOKEN_TYPE_STR; break;
                        case TOKEN_TRUE:
                        case TOKEN_FALSE: return_type = TOKEN_TYPE_BOOL; break;
                        default: break;
                        }
                        AstNode *declared_type = get_child(callee, AST_TYPE);
                        if (declared_type != NULL &&
                            declared_type->token.type == return_type) {
                            FOLD_TO_LITERAL(current, return_expression->token.type,
                                            return_expression->token.start,
                                            return_expression->token.length);
                            result_type = return_type;
                        }
                    }
                }
            }
            break;
        }

        default:
            valid = false;
            break;
        }

        if (!valid) {
            fail(current, "invalid expression");
            free(frames);
            return false;
        }

        --frame_count;
        if (frame_count == 0)
            break;

        MathFrame *parent = &frames[frame_count - 1];
        size_t child_index = parent->next_child - 1;
        if (parent->node->kind == AST_VARIABLE) {
            parent->child_types[0] = result_type;
        } else if (child_index < 2) {
            parent->child_types[child_index] = result_type;
        }
    }

    free(frames);
#undef FOLD_TO_LITERAL
    return true;
}
// HOORRIBBLEE speed but gets the job done
bool proceed_imports(AstNode* node) {
    if (node == NULL || node->kind != AST_IMPORTS)
        return false;
    if (all_imports.capacity == 0)
        init_arr(&all_imports);

    AstNode** imports = NULL;
    size_t imports_count = 0;
    get_node_children(node, &imports, &imports_count);
    
    for (size_t i = 0; i < imports_count;) {
        AstNode *current_node = imports[i];
        const char *current = get_value(current_node);
        if (current == NULL) {
            fail(current_node, "invalid import");
            return false;
        }

        bool duplicate = false;
        for (size_t j = 0; j < i; ++j) {
            char *previous = (char *)get_value(imports[j]);
            if (previous != NULL && strcmp(current, previous) == 0)
                duplicate = true;
            free(previous);
            if (duplicate)
                break;
        }
        for (size_t j = 0; !duplicate && j < all_imports.count; ++j) {
            if (strcmp(current, all_imports.words[j].string) == 0)
                duplicate = true;
        }

        if (duplicate) {
            warn(current_node, "duplicated import (removing)");
            remove_child(node, current_node);
            --imports_count;
            free((void *)current);
            continue;
        }

        if (append_word(&all_imports, "", current) != 0) {
            free((void *)current);
            fail(current_node, "failed adding import");
            return false;
        }
        free((void *)current);
        ++i;
    }

    return true;
}

bool climb_tree(AstNode* root, Scope* scope);
static AstNode* cur_function = NULL;
static bool ret_function = false;
bool proceed_function(AstNode* node, Scope* l_scope) {
    if (node == NULL || node->kind != AST_FUNCTION)
        return false;

    AstNode* type  = get_child(node, AST_TYPE);
    AstNode* ident = get_child(node, AST_IDENTIFIER);
    AstNode* args  = get_child(node, AST_ARGUMENTS);
    AstNode* block = get_child(node, AST_BLOCK);

    if (type == NULL ||
        ident == NULL ||
        args == NULL ||
        block == NULL ) {
        fail(node,  "important parts not found");
    }

    const char* current = get_value(ident);
    for (size_t j = 0; j < l_scope->count; j++) {
        const char* previous = get_value(get_child(l_scope->nodes[j], AST_IDENTIFIER));
        if (previous == NULL)
            fail(l_scope->nodes[j], "not viable children");

        if (strcmp(current, previous) == 0)
            fail(node, "duplicated function");
    }

    if (append_scope(l_scope, node) != 0) {
        fail(node, "failed adding function to scope");
        return false;
    }
    size_t function_scope_count = l_scope->count;

    AstNode** children;
    size_t count_child;

    get_node_children(args, &children, &count_child);

    for (size_t i = 0; i < count_child; i++) {
        if (children[i]->kind != AST_ARGUMENT) {
            fail(children[i], "Invalid argument");
            return false;
        }
        if (append_scope(l_scope, children[i]) != 0) {
            fail(children[i], "failed adding function argument to scope");
            return false;
        }
    }

    cur_function = node;
    //printf("climbing tree: %s\n", ast_type_name(block->kind));
    climb_tree(block, l_scope);
    cur_function = NULL;
    l_scope->count = function_scope_count;
    return true;
}

bool proceed_variable(AstNode* node, Scope* scope) {
    if (node == NULL || node->kind != AST_VARIABLE)
        return false;
    
    AstNode *identifier = get_child(node, AST_IDENTIFIER);
    if (identifier == NULL)
        fail(node, "variable has no identifier");
    char *name = (char *)get_value(identifier);
    if (name == NULL)
        fail(node, "not enough memory");

    for (size_t i = 0; i < scope->count; ++i) {
        AstNode *binding = scope->nodes[i];
        AstNode *existing = NULL;
        if (binding->kind == AST_VARIABLE)
            existing = get_child(binding, AST_IDENTIFIER);
        else if (binding->kind == AST_ARGUMENT)
            existing = binding;
        char *existing_name = (char *)get_value(existing);
        bool matches = existing_name != NULL && strcmp(name, existing_name) == 0;
        free(existing_name);
        if (matches) {
            free(name);
            fail(identifier, "variable already defined");
            return false;
        }
    }

    for (size_t i = 0; i < global_scope->count; ++i) {
        AstNode *binding = global_scope->nodes[i];
        AstNode *existing = binding->kind == AST_VARIABLE
            ? get_child(binding, AST_IDENTIFIER) : NULL;
        char *existing_name = (char *)get_value(existing);
        bool matches = existing_name != NULL && strcmp(name, existing_name) == 0;
        free(existing_name);
        if (matches) {
            free(name);
            fail(identifier, "variable already defined");
            return false;
        }
    }
    free(name);

    append_scope(scope, node);

    if (!proceed_math(node, scope))
        fail(node, "not valid.");
    
    return true;
}

// matches stuff such as TYPE_INT to INTEGRAL_LITERAL
bool is_type_equal(AstNode* at, TokenType type, TokenType literal) {
    //printf("a: %s, b: %s\n", token_name(type), token_name(literal));
    switch (type) {
        case TOKEN_TYPE_INT:
            return literal == TOKEN_INTEGER_LITERAL;
        case TOKEN_TYPE_BOOL:
            return literal == TOKEN_TRUE || literal == TOKEN_FALSE;
        case TOKEN_TYPE_STR:
            return literal == TOKEN_STRING_LITERAL;
        case TOKEN_TYPE_FLOAT:
            return literal == TOKEN_FLOAT_LITERAL;
        case TOKEN_TYPE_VOID:
            warn(at, "can not compare void");
            return false;
        default:
            fail(at, "unknown return literal");
            return false;
    }

    return false;
}

bool proceed_return(AstNode* node, Scope* scope) {
    AstNode* return_stuff = get_child(node, AST_LITERAL); // get return stuff
    if (return_stuff == NULL) {
        // either failed or func. ist void
        if (get_child(cur_function, AST_TYPE)->token.type != TOKEN_TYPE_VOID) {
            fail(node, "invalid return type");
        } else if (get_child(cur_function, AST_EXPRESSION_STATEMENT) != NULL){
            warn(node, "not fully supported.");
            // TODO: expresion simplification and checking (float, int, ..)
            return false;
        }
        return false;
    }
    if (cur_function == NULL)
        fail(return_stuff, "failed getting current function");

    AstNode* cur_funct_exp = get_child(cur_function, AST_TYPE);
    if (cur_funct_exp == NULL) {
        fail(node, "no return children.");
        return false;
    }

    if (!is_type_equal(return_stuff, 
        cur_funct_exp->token.type,
        return_stuff->token.type)
    ) {
        fail(return_stuff, "invalid return type");
        return false;
    }

    if (!proceed_math(node, scope))
        fail(node, "math failed.");
    
    return true;
}

// don't know why is it empty 
// don't know why it works
// but I guess it works
bool proceed_call(AstNode* node) {
    
    return false;
}

bool climb_tree(AstNode* root, Scope* g_scope) {
    //printf("%s %s -- ", ast_type_name(root->kind), get_value(root));
    AstNode** children;
    size_t children_count;

    Scope l_scope;
    init_scope(&l_scope);
    if (g_scope != NULL && merge_scope(&l_scope, g_scope) != 0)
        fail(root, "failed copying parent scope");
    get_node_children(root, &children, &children_count);

    //printf("%zu\n", children_count);

    //printf("%s -- %zu\n", ast_type_name(root->kind), children_count);

    for (int cur_child = 0; cur_child < children_count; cur_child++) {
        AstNode* child = children[cur_child];
        switch (child->kind) {
            // If the case is that the first child is a program child, then climb as itself. 
            // This also let's as 'combine' multiple programs into one
            
            // TOP FUNCTIONS
            case AST_PROGRAM:;
                climb_tree(child, g_scope); // pass to it global scope
                break;
            case AST_ALIAS:
                if (root->kind != AST_PROGRAM)
                    fail(child, "cannot define alias here");
                if (!proceed_alias(child)) {
                    fail(child, "alias failed.");
                }
                break;
            case AST_IMPORTS:
                if (root->kind != AST_PROGRAM)
                    fail(child, "cannot define imports here");
                if (!proceed_imports(child))
                    fail(child, "alias failed.");
                break;
            case AST_FUNCTION:
                if (root->kind != AST_PROGRAM)
                    fail(child, "cannot define function here");
                if (!proceed_function(child, &l_scope))
                    fail(child, "function failed.");
                break;
            
            // OTHER
            case AST_VARIABLE:
                if (!proceed_variable(child, &l_scope))
                    fail(child, "variable failed.");
                break;
            case AST_RETURN:
                if (root->kind != AST_BLOCK) {
                    warn(child, "only allowed inside function.");
                    remove_child(root, child);
                }
                if (!proceed_return(child, &l_scope))
                    fail(child, "invalid return.");
                break;
            case AST_BREAK:
                if (analysis_loop_depth == 0) {
                    warn(child, "break is only allowed inside loops (removing)");
                    remove_child(root, child);
                }
                break;
            case AST_EXPRESSION_STATEMENT:
                if (!proceed_math(child, &l_scope))
                    fail(child, "not capable of parsing expression");
                break;
            case AST_WHILE:
                ++analysis_loop_depth;
                climb_tree(child, &l_scope);
                --analysis_loop_depth;
                break;
            case AST_IF:
                climb_tree(child, &l_scope);
                break;
            case AST_BLOCK:
                climb_tree(child, &l_scope);
                break;

            case AST_IDENTIFIER:
            case AST_LITERAL:
            case AST_BINARY:
            case AST_ASSIGNMENT:
            case AST_UNARY:
            case AST_CALL:
            case AST_QUALIFIED_NAME:
                if (!proceed_math(child, &l_scope))
                    fail(child, "not capable of parsing expression");
                break;
            
            default:
                warn(child, "Not supported or invalid.");
                break;
        }
    }
    
    /*
    if (root->kind == AST_PROGRAM)
        printf("Global Scope dump: \n");
    else
        printf("Local Scope Dump: \n");
    for (int i = 0; i < l_scope.count; i++) {
        const char* name = NULL;
        if (l_scope.nodes[i]->kind == AST_VARIABLE) {
            name = get_value(get_child(l_scope.nodes[i], AST_IDENTIFIER));
            if (name == NULL)
                name = "(not found)";
        } else if (l_scope.nodes[i]->kind == AST_FUNCTION) {
            name = get_value(get_child(l_scope.nodes[i], AST_IDENTIFIER));
            if (name == NULL)
                name = "(not found)";
        } else {
            name = "(unidentified)";
        }
        printf("\t%s %s : %s\n", ast_type_name(l_scope.nodes[i]->kind), name, get_value(get_child(l_scope.nodes[i], AST_LITERAL)));
    }*/
    return true; // all okay? 
}

bool analyze(AstNode* AST) {
    kill_arr(&all_imports);
    kill_arr(&aliases);
    init_arr(&all_imports);
    init_arr(&aliases);
    init_scope(global_scope);
    analysis_loop_depth = 0;
    if (!climb_tree(AST, global_scope))
        return false;
    return rewrite_aliases(AST);
}
