#define _POSIX_C_SOURCE 200809L
#include <stdbool.h>
#include <stdio.h>
#include <stddef.h>
#include <time.h>

#include "global/file.h"
#include "syntax/syntax.h"
#include "static/analyze.h"
#include "ir/ir.h"

#include "bytecode/generate.h"

#define DEBUG 0

static GlobalFile ledger;
GlobalFile *g_file = &ledger;

// shout out to https://gist.github.com/JBlond/2fea43a3049b38287e5e9cefc87b2124 for ansii
void input_line() {
    char buffer[256];
    while (true) {
        printf("%c[%dm>>> %c[%dm", 0x1B, 34, 0x1B, 0);
        fgets(buffer, 256, stdin);
        Parser p;

        buffer[0] = '\0';
    }
    exit(0);
}

static double elapsed_ms(struct timespec start,
                         struct timespec end) {
    return (end.tv_sec - start.tv_sec) * 1000.0 +
           (end.tv_nsec - start.tv_nsec) / 1e6;
}

int main(int argc, char *argv[]) {
    if (argc == 1) {input_line();}
    if (argc < 2) {
        printf("Syntax: was.bin [file.was]\n");
        return 1;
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
        
        analyze(ast_root);
        clock_gettime(CLOCK_MONOTONIC, &analyze_runtime);
        
        ret_bytecode = generate_ir(ast_root);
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

    clock_gettime(CLOCK_MONOTONIC, &bytecode_runtime);
    if (ret_bytecode != NULL)
        flush_ir(ret_bytecode, "out.bin");
    
    clock_gettime(CLOCK_MONOTONIC, &end);

    double rtt_ms =
        (end.tv_sec - start.tv_sec) * 1000.0 +
        (end.tv_nsec - start.tv_nsec) / 1e6;
    printf("runtime = %.5f ms\n", rtt_ms);

    return 0;
}
