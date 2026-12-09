/*
Created by TheDev

You may use, modify, copy, distribute, and sell this software.
This software is dedicated to the public domain under CC0 1.0.
Attribution is appreciated but not required.

WAS!? Compiler
*/

#define _POSIX_C_SOURCE 200809L
#include <stdbool.h>
#include <stdio.h>
#include <stddef.h>
#include <string.h>
#include <time.h>

#include "global/file.h"
#include "syntax/syntax.h"
#include "static/analyze.h"
#include "ir/ir.h"

#include "bytecode/generate.h"

#define DEBUG 0

static GlobalFile ledger;
GlobalFile *g_file = &ledger;

static int compile_line(const char *line) {
    int ret = updt_session(g_file, (char*)line);
    if (ret != 0) {
        fprintf(stderr, "Failed to update memfile.");
        return 1;
    }
    Parser parser;
    AstNode *ast = parse(&parser);
    if (ast == NULL) {
        fprintf(stderr, "failed to parse input\n");
        printf("Dump:\n%s\n", g_file->source_file);
        return 1;
    }

    if (!analyze(ast)) {
        fprintf(stderr, "failed to analyze input\n");
        printf("Dump:\n%s\n", g_file->source_file);
        return 1;
    }

    IRProgram *program = generate_ir(ast);
    if (program == NULL)
        return 1;

    bool written = flush_ir(program, "out.bin");
    kill_program(program);
    free(program);
    if (!written)
        return 1;
    return 0;
}

// REPL type command manager
static void input_line(void) {
    printf("WAS!? language v0.1\n");
    printf("Public domain software. Learn more \e]8;;https://unlicense.org/\e[4;37mhere\e[0m\e]8;;\a.\n");
    init_session(g_file);
    char buffer[4096];
    while (true) {
        printf("\e[%dm>>> \e[%dm", 34, 0);
        fflush(stdout);
        if (fgets(buffer, sizeof buffer, stdin) == NULL)
            break;
        if (strchr(buffer, '\n') == NULL && !feof(stdin)) {
            int c;
            while ((c = getchar()) != '\n' && c != EOF) {}
            fprintf(stderr, "input line is too long\n");
            continue;
        }
        size_t length = strcspn(buffer, "\r\n");
        buffer[length] = '\0';
        if (strcmp(buffer, "") == 0 ||
            strcmp(buffer, "exit") == 0)
            break;
        if (strcmp(buffer, "dump") == 0) {
            printf("%s\n", g_file->source_file);
            continue;
        }
        if (compile_line(buffer) != 0)
            fprintf(stderr, "could not compile input\n");
    }
}

static double elapsed_ms(struct timespec start,
                         struct timespec end) {
    return (end.tv_sec - start.tv_sec) * 1000.0 +
           (end.tv_nsec - start.tv_nsec) / 1e6;
}

int main(int argc, char *argv[]) {
    if (argc == 1) {
        input_line();
        free(g_file->source_file);
        return 0;
    }
    if (argc != 2 && argc != 4) {
        fprintf(stderr, "Syntax: was.bin <file.was> [-o <bytecode-file>]\n");
        return 1;
    }

    const char *bytecode_name = "out.bin";
    if (argc == 4) {
        if (strcmp(argv[2], "-o") != 0 || argv[3][0] == '\0') {
            fprintf(stderr, "Syntax: was.bin <file.was> [-o <bytecode-file>]\n");
            return 1;
        }
        bytecode_name = argv[3];
    }

    char* file_name = argv[1];
    if (file_name == NULL)
        return 1;
    
    init_file(g_file, &file_name, 1); // TODO: detect more .was files
    
    struct timespec start, start_file, end, ast_runtime, analyze_runtime, ir_runtime, bytecode_runtime;
    clock_gettime(CLOCK_MONOTONIC, &start);
    
    // nicht so stupid
    Parser p;
    int status;
    IRProgram* ret_bytecode = NULL; // it is like IR, but it is just enough to be converted to exe/emulated aswell
    while ((status = next_file(g_file)) == 0) {
        clock_gettime(CLOCK_MONOTONIC, &start_file);
        
        AstNode* ast_root = parse(&p);
        clock_gettime(CLOCK_MONOTONIC, &ast_runtime);
        
        if (ast_root == NULL || !analyze(ast_root)) {
            fprintf(stderr, "Compilation stopped during parsing or analysis.\n");
            free(g_file->source_file);
            return 1;
        }
        clock_gettime(CLOCK_MONOTONIC, &analyze_runtime);
        
        ret_bytecode = generate_ir(ast_root);
        if (ret_bytecode == NULL) {
            fprintf(stderr, "Compilation stopped during IR generation.\n");
            free(g_file->source_file);
            return 1;
        }
        clock_gettime(CLOCK_MONOTONIC, &ir_runtime);

        
        clock_gettime(CLOCK_MONOTONIC, &end);
        double rtt_ms =
            (end.tv_sec - start_file.tv_sec) * 1000.0 +
            (end.tv_nsec - start_file.tv_nsec) / 1e6;
        printf("compile time = %.5f ms, ", rtt_ms);
        
        #if DEBUG == 1 
        printf(
            "individual = AST: %.5f ms, analyze: %.5f ms, IR: %.5f ms, ",
            elapsed_ms(start_file, ast_runtime),
            elapsed_ms(ast_runtime, analyze_runtime),
            elapsed_ms(analyze_runtime, ir_runtime)
        );
        #endif
    }
    if (status == 1)
        return 1;

    clock_gettime(CLOCK_MONOTONIC, &bytecode_runtime);
    if (ret_bytecode != NULL) {
        if (!flush_ir(ret_bytecode, (char *)bytecode_name))
            return 1;
        kill_program(ret_bytecode);
        free(ret_bytecode);
    }
    
    clock_gettime(CLOCK_MONOTONIC, &end);

    double rtt_ms =
        (end.tv_sec - start.tv_sec) * 1000.0 +
        (end.tv_nsec - start.tv_nsec) / 1e6;
    printf("runtime = %.5f ms\n", rtt_ms);

    free(g_file->source_file);

    return 0;
}
