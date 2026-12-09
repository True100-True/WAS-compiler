#ifndef ERRNO_H
#define ERRNO_H

#include <stddef.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>

typedef struct MSG {
    char* message;

    char* source_line;
    char* source_file;
    
    size_t column;
    size_t line;
} MSG;

//\u001b[31mRed\u001b[39m
static void raise_error(MSG err, int ret) {
    if (err.message == NULL)
        return;
    char buffer1[256];
    snprintf(buffer1, sizeof(buffer1), "%zu:%zu:%s: \u001b[31mERROR:\u001b[39m %s", 
                err.line, err.column, err.source_file, err.message);
    printf("%s\n'%s'\n", buffer1, err.source_line);
    printf("%*s^\n", (int)err.column, "");
    if (ret)
        exit(1);
}

//\u001b[32mgreen\u001b[39m
static void raise_warning(MSG wrn) {
    if (wrn.message == NULL)
        return;
    char buffer1[256];
    snprintf(buffer1, sizeof(buffer1), "%zu:%zu:%s: \033[33mWARNING:\u001b[39m %s", 
                wrn.line, wrn.column, wrn.source_file, wrn.message);
    printf("%s\n'%s'\n", buffer1, wrn.source_line);
    printf("%*s^\n", (int)wrn.column, "");
}

#endif