#ifndef BACKEND_CONVERT_H
#define BACKEND_CONVERT_H

#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "../ir/irbuild.h"

static inline bool contains_bytes(const unsigned char *text, size_t text_len,
                                 const unsigned char *pattern,
                                 size_t pattern_len) {
    if ((text == NULL && text_len != 0) ||
        (pattern == NULL && pattern_len != 0))
        return false;
    if (pattern_len == 0)
        return true;
    if (pattern_len > text_len)
        return false;

    for (size_t i = 0; i <= text_len - pattern_len; ++i) {
        size_t j = 0;
        while (j < pattern_len && text[i + j] == pattern[j])
            ++j;
        if (j == pattern_len)
            return true;
    }

    return false;
}
static inline size_t read_until_encounter(unsigned char *buffer,
                                          size_t buf_size,
                                          const unsigned char *pattern,
                                          size_t pattern_len,
                                          FILE *file) {
    if (buffer == NULL || pattern == NULL || file == NULL || pattern_len == 0)
        return 0;

    size_t count = 0;
    while (count < buf_size) {
        unsigned char byte;
        if (fread(&byte, 1, 1, file) != 1)
            break;
        buffer[count++] = byte;
        if (count >= pattern_len &&
            memcmp(buffer + count - pattern_len, pattern, pattern_len) == 0)
            break;
    }
    return count;
}
static inline bool read_u32_le(const unsigned char *data, size_t length,
                               size_t *offset, uint32_t *value) {
    if (data == NULL || offset == NULL || value == NULL ||
        *offset > length || length - *offset < 4)
        return false;

    const unsigned char *bytes = data + *offset;
    *value = (uint32_t)bytes[0] |
             ((uint32_t)bytes[1] << 8) |
             ((uint32_t)bytes[2] << 16) |
             ((uint32_t)bytes[3] << 24);
    *offset += 4;
    return true;
}
static inline bool read_u64_le(const unsigned char *data, size_t length,
                               size_t *offset, uint64_t *value) {
    if (data == NULL || offset == NULL || value == NULL ||
        *offset > length || length - *offset < 8)
        return false;

    uint64_t result = 0;
    for (size_t i = 0; i < 8; ++i)
        result |= (uint64_t)data[*offset + i] << (i * 8);
    *offset += 8;
    *value = result;
    return true;
}
static inline bool read_operand(const unsigned char *data, size_t length,
                                size_t *offset, IROperand *operand) {
    if (data == NULL || offset == NULL || operand == NULL ||
        *offset >= length)
        return false;

    IROperandKind kind = (IROperandKind)data[(*offset)++];
    uint32_t text_length;
    uint64_t bits;

    switch (kind) {
    case IR_OPERAND_NONE:
        *operand = ir_operand_none();
        return true;
    case IR_OPERAND_VALUE:
        if (!read_u32_le(data, length, offset, &text_length))
            return false;
        *operand = ir_operand_value(text_length);
        return true;
    case IR_OPERAND_BLOCK:
        if (!read_u32_le(data, length, offset, &text_length))
            return false;
        *operand = ir_operand_block(text_length);
        return true;
    case IR_OPERAND_IMMEDIATE:
        if (!read_u64_le(data, length, offset, &bits))
            return false;
        *operand = ir_operand_immediate((int64_t)bits);
        return true;
    case IR_OPERAND_FLOAT: {
        double value;
        if (!read_u64_le(data, length, offset, &bits))
            return false;
        memcpy(&value, &bits, sizeof value);
        *operand = ir_operand_float(value);
        return true;
    }
    case IR_OPERAND_STRING:
    case IR_OPERAND_SYMBOL:
        if (!read_u32_le(data, length, offset, &text_length) ||
            *offset > length || text_length > length - *offset)
            return false;
        *operand = kind == IR_OPERAND_STRING
            ? ir_operand_string((const char *)data + *offset, text_length)
            : ir_operand_symbol((const char *)data + *offset, text_length);
        *offset += text_length;
        return true;
    default:
        return false;
    }
}
static inline bool read_instruction(const unsigned char *data, size_t length,
                                    IRInstruction *instruction) {
    if (data == NULL || instruction == NULL || length < 4)
        return false;

    size_t offset = 0;
    unsigned char opcode = data[offset++];
    if (opcode > IR_OP_LOAD_IMPORT)
        return false;

    IROperand dst;
    IROperand rhs;
    IROperand lhs;
    if (!read_operand(data, length, &offset, &dst) ||
        !read_operand(data, length, &offset, &rhs) ||
        !read_operand(data, length, &offset, &lhs) || offset != length)
        return false;

    *instruction = (IRInstruction){
        .opcode = (IROpcode)opcode,
        .dst = dst,
        .lhs = lhs,
        .rhs = rhs
    };
    return true;
}
static inline IRProgram *convert_to_irprog(const char *file_name,
                                           unsigned char **source_data) {
    if (file_name == NULL || source_data == NULL)
        return NULL;
    *source_data = NULL;

    FILE *file = fopen(file_name, "rb");
    if (file == NULL)
        return NULL;
    if (fseek(file, 0, SEEK_END) != 0) {
        fclose(file);
        return NULL;
    }
    long file_size = ftell(file);
    if (file_size < 0 || fseek(file, 0, SEEK_SET) != 0) {
        fclose(file);
        return NULL;
    }
    if ((uintmax_t)file_size > SIZE_MAX) {
        fclose(file);
        return NULL;
    }

    size_t length = (size_t)file_size;
    unsigned char *data = (unsigned char *)malloc(length == 0 ? 1 : length);
    if (data == NULL) {
        fclose(file);
        return NULL;
    }
    size_t read = fread(data, 1, length, file);
    int close_status = fclose(file);
    if (read != length || close_status != 0) {
        free(data);
        return NULL;
    }

    IRProgram *program = (IRProgram *)malloc(sizeof *program);
    if (program == NULL) {
        free(data);
        return NULL;
    }
    init_program(program);

    const unsigned char magic[] = {0x75, 'W', 'A', 'S', 1};
    const unsigned char end[] = {0x75, 'E', 'N', 'D', 0x75};
    size_t offset = sizeof magic;
    bool ended = false;
    if (length < sizeof magic || memcmp(data, magic, sizeof magic) != 0)
        goto fail;

    while (offset < length) {
        if (length - offset >= sizeof end &&
            memcmp(data + offset, end, sizeof end) == 0) {
            offset += sizeof end;
            ended = true;
            break;
        }
        if (length - offset < 3 || data[offset] != 'B' ||
            data[offset + 1] != 'L')
            goto fail;

        IRBlock block = {0};
        init_block(&block);
        block.id = data[offset + 2];
        offset += 3;

        size_t name_start = offset;
        while (offset < length && data[offset] != '\0')
            ++offset;
        if (offset == length) {
            kill_block(&block);
            goto fail;
        }
        block.name.start = (const char *)data + name_start;
        block.name.length = offset - name_start;
        ++offset;

        bool block_ended = false;
        while (offset < length) {
            if (length - offset >= 2 && data[offset] == 0 &&
                data[offset + 1] == 0) {
                offset += 2;
                block_ended = true;
                break;
            }

            uint32_t instruction_length;
            if (!read_u32_le(data, length, &offset, &instruction_length) ||
                instruction_length < 4 || instruction_length > length - offset) {
                kill_block(&block);
                goto fail;
            }

            IRInstruction instruction;
            if (!read_instruction(data + offset, instruction_length,
                                  &instruction) ||
                append_instr(&block, &instruction) != 0) {
                kill_block(&block);
                goto fail;
            }
            offset += instruction_length;
        }

        if (!block_ended || append_block(program, block) != 0) {
            kill_block(&block);
            goto fail;
        }
    }

    if (!ended || offset != length)
        goto fail;

    *source_data = data;
    return program;

fail:
    kill_program(program);
    free(program);
    free(data);
    return NULL;
}




#endif
