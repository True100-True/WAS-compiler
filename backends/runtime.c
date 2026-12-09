#define _GNU_SOURCE
#include <dlfcn.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    char *library;
    void *handle;
} Library;

static Library libraries[64];
static size_t library_count;

static void *load_library(const char *name) {
    for (size_t i = 0; i < library_count; ++i)
        if (strcmp(libraries[i].library, name) == 0)
            return libraries[i].handle;

    void *handle = NULL;
    size_t n = strlen(name);
    if (n > 3 && strcmp(name + n - 3, ".so") == 0) {
        char *versioned = malloc(n + 3);
        if (versioned != NULL) {
            memcpy(versioned, name, n);
            memcpy(versioned + n, ".6", 3);
            handle = dlopen(versioned, RTLD_LAZY | RTLD_LOCAL);
            free(versioned);
        }
    }
    if (handle == NULL && strcmp(name, "stdio.so") == 0)
        handle = dlopen("libc.so.6", RTLD_LAZY | RTLD_LOCAL);
    if (handle == NULL)
        handle = dlopen(name, RTLD_LAZY | RTLD_LOCAL);
    if (handle == NULL) {
        fprintf(stderr, "WAS: cannot load '%s': %s\n", name, dlerror());
        exit(127);
    }
    if (library_count == sizeof libraries / sizeof libraries[0]) {
        fprintf(stderr, "WAS: too many loaded libraries\n");
        exit(127);
    }
    libraries[library_count].library = strdup(name);
    if (libraries[library_count].library == NULL) {
        fprintf(stderr, "WAS: out of memory\n");
        exit(127);
    }
    libraries[library_count++].handle = handle;
    return handle;
}

static void was_print(const char *text) {
    if (text != NULL) {
        fputs(text, stdout);
        fputc('\n', stdout);
    }
}

static void was_end(int status) {
    exit(status);
}

void *was_resolve(const char *library, const char *symbol) {
    if (library == NULL || symbol == NULL) {
        fprintf(stderr, "WAS: invalid imported function\n");
        exit(127);
    }
    if (strcmp(symbol, "print") == 0) return (void *)was_print;
    if (strcmp(symbol, "end") == 0) return (void *)was_end;

    void *handle = load_library(library);
    dlerror();
    void *address = dlsym(handle, symbol);
    const char *error = dlerror();
    if (error != NULL || address == NULL) {
        fprintf(stderr, "WAS: cannot resolve '%s::%s': %s\n",
                library, symbol, error == NULL ? "symbol not found" : error);
        exit(127);
    }
    return address;
}
