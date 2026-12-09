#include "generate.h"

#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>
#include <limits.h>

#define VERSION 1

static unsigned char *return_escaped(const char *data, size_t len) {
    if (data == NULL && len != 0)
        return NULL;
    if (len > (SIZE_MAX - 1) / 4)
        return NULL;
    unsigned char *out = malloc(4 * len + 1);
    if (out == NULL)
        return NULL;
    size_t pos = 0;
    for (size_t i = 0; i < len; i++) {
        unsigned char byte = (unsigned char)data[i];
        if (byte == '\n' || byte == '\r' || byte == '\t') {
            out[pos++] = '\\';
            out[pos++] = byte == '\n' ? 'n' : byte == '\r' ? 'r' : 't';
        } else if (byte < 0x20 || byte == 0x7f) {
            snprintf((char *)out + pos, 5, "\\x%02x", (unsigned int)byte);
            pos += 4;
        } else {
            out[pos++] = byte;
        }
    }
    out[pos] = '\0';
    return out;
}

/*
prefixes:
immediate = #
block     = @
symbol    = $
string    = *
none      = -
*/
typedef struct {
    unsigned char *data;
    size_t length;
} EncodedOperand;

unsigned char *operand_dump(IROperand operand) {
    char temp[128];
    int written;
    switch (operand.kind) {
        case IR_OPERAND_NONE:
            written = snprintf(temp, sizeof temp, "-");
            break;
        case IR_OPERAND_VALUE:
            written = snprintf(temp, sizeof temp, "%%v%u", operand.as.value);
            break;
        case IR_OPERAND_IMMEDIATE:
            written = snprintf(temp, sizeof temp, "#%lld",(long long)operand.as.immediate);
            break;
        case IR_OPERAND_BLOCK:
            written = snprintf(temp, sizeof temp, "@%u", operand.as.block);
            break;
        case IR_OPERAND_FLOAT:
            written = snprintf(temp, sizeof temp, "%.17g", operand.as.floating);
            break;
        case IR_OPERAND_STRING: {
            unsigned char *escaped =
                return_escaped(operand.as.text.start, operand.as.text.length);
            if (escaped == NULL)
                return NULL;
            size_t len = strlen((char *)escaped);
            unsigned char *result = malloc(len + 2); /* '*' + escaped + '\0' */
            if (result != NULL) {
                result[0] = '*';
                memcpy(result + 1, escaped, len + 1);
            }
            free(escaped);
            return result;
        }

        case IR_OPERAND_SYMBOL: {
            const char *text = operand.as.text.start;
            size_t len = operand.as.text.length;
            if (text == NULL && len != 0)
                return NULL;
            if (len > SIZE_MAX - 2)
                return NULL;
            unsigned char *result = malloc(len + 2);
            if (result == NULL)
                return NULL;
            result[0] = '$';
            if (len != 0)
                memcpy(result + 1, text, len);
            result[len + 1] = '\0';
            return result;
        }

        default:
            return NULL;
    }

    if (written < 0 || (size_t)written >= sizeof temp)
        return NULL;
    unsigned char *result = malloc((size_t)written + 1);
    if (result != NULL)
        memcpy(result, temp, (size_t)written + 1);
    return result;
}
static void write_u32(unsigned char *p, uint32_t v) {
    p[0] = (unsigned char)v;
    p[1] = (unsigned char)(v >> 8);
    p[2] = (unsigned char)(v >> 16);
    p[3] = (unsigned char)(v >> 24);
}
static void write_u64(unsigned char *p, uint64_t v) {
    for (int i = 0; i < 8; i++)
        p[i] = (unsigned char)(v >> (i * 8));
}
EncodedOperand operand_enc(IROperand operand) {
    EncodedOperand result = {0};

    size_t size = 1;

    switch (operand.kind) {
        case IR_OPERAND_NONE:
            break;

        case IR_OPERAND_VALUE:
        case IR_OPERAND_BLOCK:
            size += 4;
            break;

        case IR_OPERAND_IMMEDIATE:
        case IR_OPERAND_FLOAT:
            size += 8;
            break;

        case IR_OPERAND_STRING:
        case IR_OPERAND_SYMBOL:
            if (operand.as.text.length > UINT32_MAX)
                return result;

            size += 4 + operand.as.text.length;
            break;

        default:
            return result;
    }

    result.data = malloc(size);

    if (!result.data)
        return result;

    result.length = size;
    result.data[0] = (unsigned char)operand.kind;

    switch (operand.kind) {
        case IR_OPERAND_NONE:
            break;

        case IR_OPERAND_VALUE:
            write_u32(result.data + 1, operand.as.value);
            break;

        case IR_OPERAND_BLOCK:
            write_u32(result.data + 1, operand.as.block);
            break;

        case IR_OPERAND_IMMEDIATE:
            write_u64(result.data + 1,
                      (uint64_t)operand.as.immediate);
            break;

        case IR_OPERAND_FLOAT: {
            uint64_t bits;
            memcpy(&bits, &operand.as.floating, sizeof bits);
            write_u64(result.data + 1, bits);
            break;
        }

        case IR_OPERAND_STRING:
        case IR_OPERAND_SYMBOL: {
            size_t len = operand.as.text.length;

            if (len && !operand.as.text.start) {
                free(result.data);
                return (EncodedOperand){0};
            }

            write_u32(result.data + 1, (uint32_t)len);

            if (len)
                memcpy(result.data + 5, operand.as.text.start, len);

            break;
        }

        default:
            free(result.data);
            return (EncodedOperand){0};
    }

    return result;
}
static int write_bytes(unsigned char *buffer, size_t buf_size, size_t *offset, const void *data, size_t len) {
    if (*offset > buf_size || len > buf_size - *offset)
        return 0;
    memcpy(buffer + *offset, data, len);
    *offset += len;
    return 1;
}
static int write_u32_le(unsigned char *buffer, size_t buf_size, size_t *offset, uint32_t value) {
    unsigned char bytes[4] = {
        (unsigned char)(value),
        (unsigned char)(value >> 8),
        (unsigned char)(value >> 16),
        (unsigned char)(value >> 24)
    };
    return write_bytes(buffer, buf_size, offset, bytes, 4);
}
static int write_encoded_operand(unsigned char *buffer, size_t buf_size, size_t *offset, EncodedOperand operand) {
    if (!operand.data)
        return 0;

    int ok = write_bytes(
        buffer,
        buf_size,
        offset,
        operand.data,
        operand.length
    );

    return ok;
}
int dump_instr(IRInstruction *instr,unsigned char *buffer,size_t buf_size,size_t *size) {
    if (!instr || !buffer || !size)
        return 0;
    *size = 0;

    EncodedOperand dst = operand_enc(instr->dst);
    EncodedOperand rhs = operand_enc(instr->rhs);
    EncodedOperand lhs = operand_enc(instr->lhs);
    size_t offset = 0;

    // Reserve instruction length.
    if (!write_u32_le(buffer, buf_size, &offset, 0))
        goto fail;
    // Opcode (1 byte).
    if (!write_bytes(buffer, buf_size, &offset, &instr->opcode, 1))
        goto fail;
    // Operands.
    if (!write_encoded_operand(buffer, buf_size, &offset, dst))
        goto fail;

    if (!write_encoded_operand(buffer, buf_size, &offset, rhs))
        goto fail;

    if (!write_encoded_operand(buffer, buf_size, &offset, lhs))
        goto fail;
    // Length excludes the 4-byte length field itself.
    uint32_t instruction_len = (uint32_t)(offset - 4);

    buffer[0] = (unsigned char)instruction_len;
    buffer[1] = (unsigned char)(instruction_len >> 8);
    buffer[2] = (unsigned char)(instruction_len >> 16);
    buffer[3] = (unsigned char)(instruction_len >> 24);

    *size = offset;

    free(dst.data);
    free(rhs.data);
    free(lhs.data);
    return 1;
fail:
    free(dst.data);
    free(rhs.data);
    free(lhs.data);
    return 0;
}
int copy_text(unsigned char *dst, size_t dst_size, IRText text) {
    if (dst == NULL || (text.start == NULL && text.length != 0) ||
        text.length == SIZE_MAX)
        return 1;
    if (dst_size < text.length + 1)
        return 1;
    memcpy(dst, text.start, text.length);
    dst[text.length] = '\0';
    return 0;
}

bool flush_ir(IRProgram *prog, char* ofile_name) {
    if (prog == NULL || ofile_name == NULL)
        return false;

    FILE* file = fopen(ofile_name, "wb");
    if (file == NULL) {
        fprintf(stderr, "Failed to open file: %s\n", ofile_name);
        return false;
    }

    // Write Magic stuff
    const unsigned char magic[] = { 0x75,'W','A','S',(unsigned char)VERSION};
    if (fwrite(magic, 1, sizeof magic, file) != sizeof magic)
        goto fail;

    //printf("parsing: blocks=%zu, prog=%p\n", prog->count, (void*)prog->blocks);

    for (size_t i = 0; i < prog->count; i++) {
        IRBlock block = prog->blocks[i];
        if (block.id > UINT8_MAX) {
            fprintf(stderr, "Block ID does not fit in bytecode format\n");
            goto fail;
        }
        const unsigned char block_magic[] = {'B', 'L', block.id};
        if (fwrite(block_magic, 1, sizeof block_magic, file) != sizeof block_magic)
            goto fail;

        unsigned char block_name_buf[256];
        if (copy_text(block_name_buf, 256, block.name)) {
            fprintf(stderr, "Block name is too long for bytecode format\n");
            goto fail;
        }
        for (unsigned char* c = block_name_buf;*c != '\0';c++) {
            if (fwrite(c, 1, sizeof(unsigned char), file) != sizeof(unsigned char))
                goto fail;
        }
        if (fwrite("\0", 1, sizeof(unsigned char), file) != sizeof(unsigned char))
            goto fail;
        for (size_t j = 0; j < block.instruction_count; j++) {
            IRInstruction instr = block.instructions[j];
            IROperand operands[] = {instr.dst, instr.rhs, instr.lhs};
            size_t capacity = 5; /* Four-byte length and one-byte opcode. */
            for (size_t k = 0; k < sizeof operands / sizeof operands[0]; ++k) {
                size_t operand_size;
                switch (operands[k].kind) {
                case IR_OPERAND_NONE: operand_size = 1; break;
                case IR_OPERAND_VALUE:
                case IR_OPERAND_BLOCK: operand_size = 5; break;
                case IR_OPERAND_IMMEDIATE:
                case IR_OPERAND_FLOAT: operand_size = 9; break;
                case IR_OPERAND_STRING:
                case IR_OPERAND_SYMBOL:
                    if (operands[k].as.text.length > UINT32_MAX ||
                        operands[k].as.text.length > SIZE_MAX - 5)
                        goto fail;
                    operand_size = 5 + operands[k].as.text.length;
                    break;
                default:
                    goto fail;
                }
                size_t limit = (size_t)UINT32_MAX + 4;
                if (capacity > limit || operand_size > limit - capacity)
                    goto fail;
                capacity += operand_size;
            }
            unsigned char* instr_buf = malloc(capacity);
            if (instr_buf == NULL)
                goto fail;
            size_t instr_size = 0;
            int dumped = dump_instr(&instr, instr_buf, capacity, &instr_size);
            if (!dumped || fwrite(instr_buf, 1, instr_size, file) != instr_size) {
                free(instr_buf);
                goto fail;
            }
            free(instr_buf);
        }
        if (fwrite("\0\0", 1, sizeof(unsigned char)*2, file) !=
            sizeof(unsigned char)*2)
            goto fail;
    }
    const unsigned char end[] = {0x75, 'E', 'N', 'D', 0x75};
    if (fwrite(end, 1, sizeof end, file) != sizeof end) {
        fclose(file);
        return false;
    }
    if (fclose(file) != 0)
        return false;
    return true;

fail:
    fclose(file);
    return false;
}
