#ifndef DYNAMIC_SCOPE_H
#define DYNAMIC_SCOPE_H

#include <stddef.h>
#include <stdlib.h>

#include "../syntax/tree.h"

typedef struct Scope {
    AstNode **nodes;
    size_t count;
    size_t capacity;
} Scope;

static int init_scope(Scope *scope) {
    if (scope == NULL) return 1;

    scope->nodes = NULL;
    scope->count = 0;
    scope->capacity = 0;
    return 0;
}

static int append_scope(Scope *scope, AstNode *node) {
    if (scope == NULL || node == NULL) return 1;

    if (scope->count == scope->capacity) {
        size_t new_capacity = scope->capacity == 0
            ? 8
            : scope->capacity * 2;

        AstNode **new_nodes =
            (AstNode**)realloc(scope->nodes, new_capacity * sizeof *new_nodes);

        if (new_nodes == NULL) return 1;

        scope->nodes = new_nodes;
        scope->capacity = new_capacity;
    }

    scope->nodes[scope->count++] = node;
    return 0;
}

// scope1 <- scope2
static int merge_scope(Scope *scope1, const Scope *scope2) {
    if (scope1 == NULL || scope2 == NULL) return 1;
    size_t source_count = scope2->count;

    for (size_t i = 0; i < source_count; i++) {
        if (append_scope(scope1, scope2->nodes[i]) != 0)
            return 1;
    }

    return 0;
}


static void kill_scope(Scope *scope) {
    if (scope == NULL) return;
    free(scope->nodes);
    scope->nodes = NULL;
    scope->count = 0;
    scope->capacity = 0;
}

#endif
