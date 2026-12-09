#ifndef FILE_H
#define FILE_H

#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>

typedef struct {
    char* source_file; // Content of the file
    char* source_file_name; // Content file name
    size_t source_len; // Lenght of the current source_file
    size_t line;  // Current line
    size_t column; // Current column
    size_t left; // files left to go (queried)
    char** query; // query for files
    bool file; // is file or session
} GlobalFile; // THE file + query

extern GlobalFile *g_file;

static char *read_file(const char *path, size_t *length) {
    FILE *file = fopen(path, "rb");
    if (file == NULL) {
        perror(path);
        return NULL;
    }

    size_t capacity = 4096;
    size_t used = 0;
    char *buffer = (char*)malloc(capacity + 1);
    if (buffer == NULL) {
        fprintf(stderr, "out of memory while reading %s\n", path);
        fclose(file);
        return NULL;
    }

    for (;;) {
        if (used == capacity) {
            if (capacity > (size_t)-1 / 2) {
                fprintf(stderr, "%s is too large to read\n", path);
                free(buffer);
                fclose(file);
                return NULL;
            }
            size_t new_capacity = capacity * 2;
            char *new_buffer = (char*)realloc(buffer, new_capacity + 1);
            if (new_buffer == NULL) {
                fprintf(stderr, "out of memory while reading %s\n", path);
                free(buffer);
                fclose(file);
                return NULL;
            }
            buffer = new_buffer;
            capacity = new_capacity;
        }

        size_t count = fread(buffer + used, 1, capacity - used, file);
        used += count;
        if (count == 0) {
            if (ferror(file)) {
                perror(path);
                free(buffer);
                fclose(file);
                return NULL;
            }
            break;
        }
    }

    fclose(file);
    buffer[used] = '\0';
    if (length != NULL)
        *length = used;
    return buffer;

}
static char *get_line(const char *source, size_t line) {
    if (source == NULL || line == 0) {
        return NULL;
    }
    const char *start = source;
    for (size_t current = 1; current < line; current++) {
        const char *newline = strchr(start, '\n');
        if (newline == NULL) {
            return NULL;
        }
        start = newline + 1;
    }
    const char *end = strchr(start, '\n');
    if (end == NULL) {
        end = start + strlen(start);
    }
    if (end > start && end[-1] == '\r') {
        end--;
    }

    size_t length = (size_t)(end - start);
    char *result = (char*)malloc(length + 1);
    if (result == NULL) {
        return NULL;
    }

    memcpy(result, start, length);
    result[length] = '\0';
    return result;
}

/* next files takes form GlobalFile 'queries' next file (1 - err, 0 - success, 2 - query empty) */
static int next_file(GlobalFile *to_file) {
    if (to_file->file == false)
        return 0;
    if (to_file == NULL || to_file->query == NULL)
        return 1;
    if (to_file->left == 0)
        return 2;
    --to_file->left;
    char *file = to_file->query[to_file->left];
    if (file == NULL)
        return 1;
    char *contents = read_file(file, &to_file->source_len);
    if (contents == NULL)
        return 1;
    free(to_file->source_file);
    to_file->source_file = contents;
    to_file->source_file_name = file;
    to_file->line = 0;
    to_file->column = 0;

    return 0;
}
/* initializes globalfile variables */
static void init_file(GlobalFile *to_file, char *files[], size_t count_files) {
    if (to_file == NULL)
        return;

    to_file->source_file = NULL;
    to_file->source_file_name = NULL;
    to_file->source_len = 0;
    to_file->line = 0;
    to_file->column = 0;
    to_file->query = files;
    to_file->left = count_files;
    to_file->file = true;
}

/* allows to insert new parts of current program into the REPL / JIT system */
static int updt_session(GlobalFile *to_file, char* to_insert) {
    if (to_file == NULL || to_insert == NULL)
        return 1;
    if (to_file->file == true)
        return 1;
    
    const char *src = to_file->source_file ? to_file->source_file : "";
    size_t size_of_file = to_file->source_file ? to_file->source_len : 0;
    size_t size_of_insert = strlen(to_insert);
    /* REPL input strips its trailing newline. Keep entries separated. */
    size_t separator = size_of_file > 0 && src[size_of_file - 1] != '\n';
    if (size_of_file > SIZE_MAX - size_of_insert ||
        size_of_file + size_of_insert > SIZE_MAX - separator - 1)
        return 1;
    size_t new_size = size_of_file + separator + size_of_insert;
    char* temp_src = (char*)realloc(to_file->source_file, new_size + 1);
    if (temp_src == NULL)
        return 1;
    if (separator)
        temp_src[size_of_file++] = '\n';
    memcpy(temp_src + size_of_file, to_insert, size_of_insert);
    temp_src[new_size] = '\0';
    to_file->source_file = temp_src;
    to_file->source_len = new_size;
    return 0;
}

/* Initializes globalfile to act as a file (for JIT compilation, RELP, etc. (the non C stuff)) */
static void init_session(GlobalFile *to_file) {
    if (to_file == NULL)
        return;
    to_file->source_file = NULL;
    to_file->source_file_name = NULL;
    to_file->source_len = 0;
    to_file->line = 0;
    to_file->column = 0;
    to_file->query = NULL;
    to_file->left = 0;
    to_file->file = false;
}


#endif
