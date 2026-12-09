#ifndef DYNAMIC_ARRAY_H
#define DYNAMIC_ARRAY_H

#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    char* key;
    char *string;
} word;

typedef struct {
    word *words;
    size_t count;
    size_t capacity;
} w_array;

static int init_arr(w_array *arr) {
    if (arr == NULL) {
        return 1;
    }

    arr->words = NULL;
    arr->count = 0;
    arr->capacity = 0;
    return 0;
}

static int append_word(w_array *arr, const char* key, const char *string) {
    if (arr == NULL || key == NULL || string == NULL) {
        return 1;
    }

    if (arr->count == arr->capacity) {
        size_t new_capacity = arr->capacity == 0 ? 8 : arr->capacity * 2;

        word *new_words = (word*)realloc(arr->words, new_capacity * sizeof *new_words);
        if (new_words == NULL) {
            fprintf(stderr, "Failed to grow word array\n");
            return 1;
        }

        arr->words = new_words;
        arr->capacity = new_capacity;
    }

    size_t length = strlen(string);
    size_t key_length = strlen(key);
    char *copy = (char*)malloc(length + 1);
    char *key_copy = (char*)malloc(key_length + 1);
    if (copy == NULL || key_copy == NULL) {
        fprintf(stderr, "Failed to allocate word string\n");
        free(copy);
        free(key_copy);
        return 1;
    }

    memcpy(copy, string, length + 1);
    memcpy(key_copy, key, key_length + 1);
    arr->words[arr->count].string = copy;
    arr->words[arr->count].key = key_copy;
    arr->count++;

    return 0;
}

static ptrdiff_t lookup(const w_array *arr, const char *key) {
    if (arr == NULL || key == NULL) {
        return -1;
    }
    for (size_t i = 0; i < arr->count; i++) {
        if (arr->words[i].key != NULL &&
            strcmp(arr->words[i].key, key) == 0) {
            return (ptrdiff_t)i;
        }
    }
    return -1;
}


static void kill_arr(w_array *arr) {
    if (arr == NULL) {
        return;
    }

    for (size_t i = 0; i < arr->count; i++) {
        free(arr->words[i].string);
        free(arr->words[i].key);
    }

    free(arr->words);
    arr->words = NULL;
    arr->count = 0;
    arr->capacity = 0;
}

#endif
