#include <stdio.h>

// !!! Compile as a seperate program !!!

int main(int argc, char* argv[]) {
    if (argc >= 1)
        printf("No given name.");return 1;

    char* file_name = argv[1];
    printf("Bytecode name: %s\n", file_name);
    FILE* file = fopen(file_name, "r");
    if (file == NULL) {
        fprintf(stderr, "Failed to open file: %s\n", file_name);
        return 1;
    }


}