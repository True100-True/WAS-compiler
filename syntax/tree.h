#ifndef TREE_H
#define TREE_H

/*
Tree building helpers
*/

#include "syntax.h"

#include <stdio.h>
#include <stdlib.h>

/* Remove this define to turn off live AST redraws. (made by AI for quick debug sesh)*/
//#define AST_LIVE_TREE_DEBUG

static const char *ast_type_name(AstType type)
{
    switch (type) {
    case AST_PROGRAM:              return "PROGRAM";
    case AST_IMPORTS:              return "IMPORTS";
    case AST_ALIAS:                return "ALIAS";
    case AST_FUNCTION:             return "FUNCTION";
    case AST_TYPE:                 return "TYPE";
    case AST_ARGUMENTS:            return "ARGUMENTS";
    case AST_ARGUMENT:             return "ARGUMENT";
    case AST_PARAMETER:            return "PARAMETER";
    case AST_PARAMENTERS:          return "PARAMENTERS";
    case AST_BLOCK:                return "BLOCK";
    case AST_VARIABLE:             return "VARIABLE";
    case AST_IF:                   return "IF";
    case AST_WHILE:                return "WHILE";
    case AST_BREAK:                return "BREAK";
    case AST_EXPRESSION_STATEMENT: return "EXPRESSION_STATEMENT";
    case AST_ASSIGNMENT:           return "ASSIGNMENT";
    case AST_BINARY:               return "BINARY";
    case AST_UNARY:                return "UNARY";
    case AST_CALL:                 return "CALL";
    case AST_QUALIFIED_NAME:       return "QUALIFIED_NAME";
    case AST_IDENTIFIER:           return "IDENTIFIER";
    case AST_LITERAL:              return "LITERAL";
    case AST_RETURN:               return "RETURN";
    case AST_DEBUG:                return "DEBUG";
    default:                       return "UNKNOWN";
    }
}
static void print_escaped_token_text(const Token *token)
{
    const unsigned char *text = (const unsigned char *)token->start;

    fputc('"', stdout);
    for (size_t i = 0; i < token->length; ++i) {
        switch (text[i]) {
        case '\\': fputs("\\\\", stdout); break;
        case '"':  fputs("\\\"", stdout); break;
        case '\n': fputs("\\n", stdout); break;
        case '\r': fputs("\\r", stdout); break;
        case '\t': fputs("\\t", stdout); break;
        default:
            if (text[i] < 0x20 || text[i] == 0x7f)
                printf("\\x%02X", (unsigned int)text[i]);
            else
                fputc(text[i], stdout);
            break;
        }
    }
    fputc('"', stdout);
}

static void print_ast_node_label(const AstNode *node)
{
    fputs(ast_type_name(node->kind), stdout);

    if (node->token.start != NULL) {
        printf("  [%s", token_name(node->token.type));
        if (node->token.length > 0) {
            fputc(' ', stdout);
            print_escaped_token_text(&node->token);
        }
        printf(" @%zu:%zu]", node->token.line, node->token.column);
    }

    if (node->child_node_count > 0)
        printf("  (%zu child%s)", node->child_node_count,
               node->child_node_count == 1 ? "" : "ren");
}

static void print_ast_tree(const AstNode *root)
{
    typedef struct {
        const AstNode *node;
        size_t next_child;
    } Frame;

    if (root == NULL) {
        fputs("(null)\n", stdout);
        fflush(stdout);
        return;
    }

#ifdef AST_LIVE_TREE_DEBUG
    /* Replace the previous snapshot in the terminal. */
    fputs("\033[2J\033[H", stdout);
#endif

    size_t capacity = 16;
    size_t depth = 0;
    Frame *stack = (Frame*)malloc(capacity * sizeof(*stack));

    if (stack == NULL) {
        fputs("(could not allocate tree-printing stack)\n", stderr);
        fflush(stderr);
        return;
    }

    stack[depth++] = (Frame){ root, 0 };

    /* Print the root. */
    print_ast_node_label(root);
    fputc('\n', stdout);

    while (depth > 0) {
        Frame *frame = &stack[depth - 1];

        if (frame->next_child >= frame->node->child_node_count) {
            --depth;
            continue;
        }

        const size_t child_index = frame->next_child++;
        const AstNode *child = frame->node->child_node[child_index];

        if (child == NULL) {
            for (size_t i = 1; i < depth; ++i)
                fputs(stack[i - 1].next_child <
                              stack[i - 1].node->child_node_count
                          ? "│   " : "    ", stdout);

            printf("%s(null child)\n",
                   child_index + 1 < frame->node->child_node_count
                       ? "├── " : "└── ");
            continue;
        }

        /* Print the branch prefix using the ancestor frames. */
        for (size_t i = 1; i < depth; ++i)
            fputs(stack[i - 1].next_child <
                          stack[i - 1].node->child_node_count
                      ? "│   " : "    ", stdout);

        const int is_last = child_index + 1 == frame->node->child_node_count;
        fputs(is_last ? "└── " : "├── ", stdout);
        print_ast_node_label(child);
        fputc('\n', stdout);

        if (depth == capacity) {
            size_t new_capacity = capacity * 2;
            Frame *new_stack = (Frame*)realloc(stack,
                                       new_capacity * sizeof(*new_stack));
            if (new_stack == NULL) {
                fputs("(tree printing stopped: out of memory)\n", stderr);
                fflush(stderr);
                break;
            }
            stack = new_stack;
            capacity = new_capacity;
        }

        stack[depth++] = (Frame){ child, 0 };
    }

    free(stack);
    fflush(stdout);
}

#ifdef AST_LIVE_TREE_DEBUG
static void redraw_tree_from(AstNode *node)
{
    while (node != NULL && node->parent_node != NULL)
        node = node->parent_node;
    print_ast_tree(node);
}
#endif

static AstNode* create_child_node (AstNode *node) {
    if (node == NULL)
        return NULL;

    AstNode *child = (AstNode *)calloc(1, sizeof(*child));
    if (child == NULL)
        return NULL;

    AstNode **children = (AstNode**)realloc(node->child_node,
        (node->child_node_count + 1) * sizeof(*children));
    if (children == NULL) {
        free(child);
        return NULL;
    }
    node->child_node = children;
    child->parent_node = node;
    node->child_node[node->child_node_count++] = child;
#ifdef AST_LIVE_TREE_DEBUG
    redraw_tree_from(node);
#endif
    return child;
}
static AstNode* add_child_node (AstNode *parent, AstNode *node) {
    if (parent == NULL || node == NULL || parent == node)
        return NULL;
    for (AstNode *ancestor = parent; ancestor != NULL;
         ancestor = ancestor->parent_node) {
        if (ancestor == node)
            return NULL;
    }

    AstNode *old_parent = node->parent_node;
    if (old_parent != NULL) {
        size_t i = 0;
        while (i < old_parent->child_node_count &&
               old_parent->child_node[i] != node)
            i++;
        if (i == old_parent->child_node_count)
            return NULL;
        for (; i + 1 < old_parent->child_node_count; i++)
            old_parent->child_node[i] = old_parent->child_node[i + 1];
        old_parent->child_node_count--;
    }

    AstNode **children = (AstNode**)realloc(parent->child_node,
        (parent->child_node_count + 1) * sizeof(*children));
    if (children == NULL) {
        if (old_parent != NULL) {
            AstNode **old_children = (AstNode**)realloc(old_parent->child_node,
                (old_parent->child_node_count + 1) * sizeof(*old_children));
            if (old_children != NULL) {
                old_parent->child_node = old_children;
                old_parent->child_node[old_parent->child_node_count++] = node;
            }
        }
        return NULL;
    }
    parent->child_node = children;
    parent->child_node[parent->child_node_count++] = node;
    node->parent_node = parent;
#ifdef AST_LIVE_TREE_DEBUG
    redraw_tree_from(parent);
#endif
    return node;
}
static void discard_ast_node(AstNode *node);
static AstNode *clone_ast_node(const AstNode *source, AstNode *parent)
{
    if (source == NULL)
        return NULL;

    AstNode *copy = (AstNode *)calloc(1, sizeof(*copy));
    if (copy == NULL)
        return NULL;

    copy->kind = source->kind;
    copy->token = source->token;
    copy->parent_node = parent;

    if (source->child_node_count > 0) {
        copy->child_node = (AstNode **)calloc(
            source->child_node_count, sizeof(*copy->child_node));

        if (copy->child_node == NULL) {
            free(copy);
            return NULL;
        }

        for (size_t i = 0; i < source->child_node_count; ++i) {
            AstNode *child_copy = clone_ast_node(source->child_node[i], copy);
            if (child_copy == NULL) {
                discard_ast_node(copy);
                return NULL;
            }

            copy->child_node[copy->child_node_count++] = child_copy;
        }
    }

    return copy;
}
static AstNode *copy_child_node(AstNode *parent, const AstNode *node)
{
    if (parent == NULL || node == NULL)
        return NULL;

    AstNode *copy = clone_ast_node(node, parent);
    if (copy == NULL)
        return NULL;

    AstNode **children = (AstNode **)realloc(
        parent->child_node,
        (parent->child_node_count + 1) * sizeof(*children));

    if (children == NULL) {
        discard_ast_node(copy);
        return NULL;
    }

    parent->child_node = children;
    parent->child_node[parent->child_node_count++] = copy;

#ifdef AST_LIVE_TREE_DEBUG
    redraw_tree_from(parent);
#endif

    return copy;
}


static void make_node(AstNode *node, Token tk, AstType kind) {
    node->kind = kind;
    node->token = tk;
#ifdef AST_LIVE_TREE_DEBUG
    redraw_tree_from(node);
#endif
}

static void discard_ast_node(AstNode *node)
{
    if (node == NULL)
        return;

    for (size_t i = 0; i < node->child_node_count; ++i)
        discard_ast_node(node->child_node[i]);

    free(node->child_node);
    free(node);
}
/* Returns 1 if child was removed and discarded; 0 if it wasn't a child. */
static int remove_child(AstNode *parent, AstNode *child) {
    if (parent == NULL || child == NULL)
        return 0;
    size_t i = 0;
    while (i < parent->child_node_count &&
           parent->child_node[i] != child)
        ++i;
    if (i == parent->child_node_count)
        return 0;
    for (; i + 1 < parent->child_node_count; ++i)
        parent->child_node[i] = parent->child_node[i + 1];
    --parent->child_node_count;
    child->parent_node = NULL;
    discard_ast_node(child);
#ifdef AST_LIVE_TREE_DEBUG
    redraw_tree_from(parent);
#endif
    return 1;
}


static void get_node_children(const AstNode *node, AstNode ***children_list, size_t *count) {
    *children_list = node->child_node;
    *count = node->child_node_count;
}
static void get_node_parent(AstNode* node, AstNode* parent) {
    parent = node->parent_node;
}
static AstNode* get_child(AstNode *from, AstType kind) {
    if (from == NULL)
        return NULL;
    AstNode** children = NULL;
    size_t count = 0;
    get_node_children(from, &children, &count);
    if (children == NULL)
        return NULL;
    /*printf("node=%p children=%p count=%zu\n", (void *)from, (void *)children, count);
    for (size_t i = 0; children != NULL && i < count; ++i) {
        printf("child[%zu]=%p kind=%d\n",
            i, (void *)children[i],
            children[i] ? children[i]->kind : -1);
    }*/
    for (int i=0;i<count;i++){
        if (children[i] != NULL && children[i]->kind == kind)
            return children[i];    
    }
    return NULL;
}


#endif
