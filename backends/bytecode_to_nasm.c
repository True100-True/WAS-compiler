#include <inttypes.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "convert.h"

/* Emits Linux x86-64 System V NASM. Qualified symbols use
   library-path::function and are resolved by runtime.c with dlopen/dlsym. */

static const IRBlock *find_function(const IRProgram *p, IRText name) {
    for (size_t i = 0; i < p->count; ++i)
        if (p->blocks[i].name.length == name.length &&
            memcmp(p->blocks[i].name.start, name.start, name.length) == 0)
            return &p->blocks[i];
    return NULL;
}

static bool is_function_symbol(const IRProgram *p, IROperand op) {
    return op.kind == IR_OPERAND_SYMBOL &&
           find_function(p, op.as.text) != NULL;
}

static size_t decode_string(IRText text, unsigned char *out, size_t capacity);

static bool map_library(const IRProgram *p, IRText qualified, IRText *mapped) {
    size_t alias_len = qualified.length;
    for (size_t i = 0; i + 1 < qualified.length; ++i)
        if (qualified.start[i] == ':' && qualified.start[i + 1] == ':') {
            alias_len = i;
            break;
        }
    if (alias_len == qualified.length) return false;
    for (size_t b = 0; b < p->count; ++b)
        for (size_t i = 0; i < p->blocks[b].instruction_count; ++i) {
            const IRInstruction *in = &p->blocks[b].instructions[i];
            if (in->opcode != IR_OP_LOAD_IMPORT ||
                in->lhs.kind != IR_OPERAND_STRING) continue;
            unsigned char path[4096];
            size_t n = decode_string(in->lhs.as.text, path, sizeof path);
            if (n == SIZE_MAX || n == 0) continue;
            size_t base = 0;
            for (size_t k = 0; k < n; ++k)
                if (path[k] == '/' || path[k] == '\\') base = k + 1;
            size_t end = n;
            if (end >= base + 3 && memcmp(path + end - 3, ".so", 3) == 0)
                end -= 3;
            else if (end >= base + 6 && memcmp(path + end - 6, ".dylib", 6) == 0)
                end -= 6;
            if (end - base == alias_len &&
                memcmp(path + base, qualified.start, alias_len) == 0) {
                static unsigned char mapped_path[4096];
                memcpy(mapped_path, path, n);
                *mapped = (IRText){(const char *)mapped_path, n};
                return true;
            }
        }
    *mapped = (IRText){qualified.start, alias_len};
    return true;
}

static bool emit_ident(FILE *out, const char *prefix, IRText name) {
    if (name.length == 0 || name.start == NULL) return false;
    if (fprintf(out, "%s", prefix) < 0) return false;
    for (size_t i = 0; i < name.length; ++i) {
        unsigned char c = (unsigned char)name.start[i];
        if ((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') ||
            (c >= '0' && c <= '9') || c == '_') {
            if (fputc(c, out) == EOF) return false;
        } else if (fprintf(out, "_%02x", c) < 0) {
            return false;
        }
    }
    return true;
}

static bool emit_data_bytes(FILE *out, const char *label,
                            const unsigned char *data, size_t length) {
    if (fprintf(out, "%s: db ", label) < 0) return false;
    for (size_t i = 0; i < length; ++i)
        if (fprintf(out, "%s0x%02x", i == 0 ? "" : ", ", data[i]) < 0)
            return false;
    return fprintf(out, "%s0\n", length == 0 ? "" : ", ") >= 0;
}

static size_t decode_string(IRText text, unsigned char *out, size_t capacity) {
    if (text.length < 2 || text.start[0] != '"' ||
        text.start[text.length - 1] != '"') return SIZE_MAX;
    size_t written = 0;
    for (size_t i = 1; i + 1 < text.length; ++i) {
        unsigned char c = (unsigned char)text.start[i];
        if (c == '\\' && i + 2 < text.length) {
            c = (unsigned char)text.start[++i];
            switch (c) {
            case 'n': c = '\n'; break;
            case 'r': c = '\r'; break;
            case 't': c = '\t'; break;
            case '0': c = 0; break;
            case '\\': case '"': break;
            default: break;
            }
        }
        if (written == capacity) return SIZE_MAX;
        out[written++] = c;
    }
    return written;
}

static bool emit_load(FILE *out, const IRProgram *program, size_t b,
                      size_t i, char role, IROperand op) {
    switch (op.kind) {
    case IR_OPERAND_VALUE:
        return fprintf(out, "    mov rax, qword [rbp - %" PRIu64 "]\n",
                       ((uint64_t)op.as.value + 1) * 8) >= 0;
    case IR_OPERAND_IMMEDIATE:
        return fprintf(out, "    mov rax, %" PRId64 "\n",
                       op.as.immediate) >= 0;
    case IR_OPERAND_FLOAT: {
        uint64_t bits;
        memcpy(&bits, &op.as.floating, sizeof bits);
        return fprintf(out, "    mov rax, 0x%016" PRIx64 "\n", bits) >= 0;
    }
    case IR_OPERAND_SYMBOL:
        if (is_function_symbol(program, op)) return false;
        return fputs("    mov rax, [rel ", out) != EOF &&
               emit_ident(out, "was_g_", op.as.text) &&
               fputs("]\n", out) != EOF;
    case IR_OPERAND_STRING: {
        char label[80];
        unsigned char bytes[65536];
        size_t n = decode_string(op.as.text, bytes, sizeof bytes);
        if (n == SIZE_MAX) return false;
        snprintf(label, sizeof label, "was_s_%zu_%zu_%c", b, i, role);
        return fprintf(out, "    lea rax, [rel %s]\n", label) >= 0;
    }
    default:
        return false;
    }
}

static bool emit_rhs(FILE *out, const IRProgram *program, IROperand op) {
    switch (op.kind) {
    case IR_OPERAND_VALUE:
        return fprintf(out, "qword [rbp - %" PRIu64 "]",
                       ((uint64_t)op.as.value + 1) * 8) >= 0;
    case IR_OPERAND_IMMEDIATE:
        return fprintf(out, "%" PRId64, op.as.immediate) >= 0;
    case IR_OPERAND_SYMBOL:
        return !is_function_symbol(program, op) &&
               fputs("[rel ", out) != EOF && emit_ident(out, "was_g_", op.as.text) &&
               fputc(']', out) != EOF;
    default:
        return false;
    }
}

static bool emit_store(FILE *out, IROperand dst) {
    if (dst.kind == IR_OPERAND_VALUE)
        return fprintf(out, "    mov qword [rbp - %" PRIu64 "], rax\n",
                       ((uint64_t)dst.as.value + 1) * 8) >= 0;
    if (dst.kind == IR_OPERAND_SYMBOL)
        return fputs("    mov [rel ", out) != EOF &&
               emit_ident(out, "was_g_", dst.as.text) &&
               fputs("], rax\n", out) != EOF;
    return dst.kind == IR_OPERAND_NONE;
}

static bool call_argument_is_float(const IRBlock *block, size_t call_index,
                                   size_t argument_index, size_t count) {
    if (argument_index >= count || call_index < count) return false;
    size_t push_index = call_index - 1 - argument_index;
    return block->instructions[push_index].opcode == IR_OP_PUSH &&
           block->instructions[push_index].lhs.kind == IR_OPERAND_FLOAT;
}

static bool emit_call(FILE *out, const IRProgram *p, size_t b, size_t i,
                      const IRInstruction *in, uint64_t scratch) {
    if (in->lhs.kind != IR_OPERAND_SYMBOL ||
        in->rhs.kind != IR_OPERAND_IMMEDIATE || in->rhs.as.immediate < 0 ||
        in->rhs.as.immediate > 8) return false;
    const IRBlock *function = find_function(p, in->lhs.as.text);
    if (function == NULL) {
        const char *sep = NULL;
        for (size_t k = 0; k + 1 < in->lhs.as.text.length; ++k)
            if (in->lhs.as.text.start[k] == ':' &&
                in->lhs.as.text.start[k + 1] == ':') sep = in->lhs.as.text.start + k;
        if (sep == NULL) return false;
        size_t lib_len = (size_t)(sep - in->lhs.as.text.start);
        size_t sym_len = in->lhs.as.text.length - lib_len - 2;
        if (lib_len == 0 || sym_len == 0) return false;
        char lib_label[80], sym_label[80];
        snprintf(lib_label, sizeof lib_label, "was_lib_%zu_%zu", b, i);
        snprintf(sym_label, sizeof sym_label, "was_sym_%zu_%zu", b, i);
        if (fprintf(out, "    mov qword [rbp - %" PRIu64 "], rsp\n",
                    scratch + 8) < 0 ||
            fprintf(out, "    lea rdi, [rel %s]\n    lea rsi, [rel %s]\n",
                    lib_label, sym_label) < 0) return false;
        if ((in->rhs.as.immediate & 1) != 0 &&
            fputs("    sub rsp, 8\n", out) == EOF) return false;
        if (fputs("    call was_resolve\n", out) == EOF) return false;
        if ((in->rhs.as.immediate & 1) != 0 &&
            fputs("    add rsp, 8\n", out) == EOF) return false;
        if (fprintf(out, "    mov qword [rbp - %" PRIu64 "], rax\n"
                         "    mov r10, qword [rbp - %" PRIu64 "]\n",
                    scratch + 16, scratch + 8) < 0) return false;
        static const char *iregs[] = {"rdi", "rsi", "rdx", "rcx", "r8", "r9"};
        static const char *xregs[] = {"xmm0", "xmm1", "xmm2", "xmm3",
                                      "xmm4", "xmm5", "xmm6", "xmm7"};
        size_t integer_count = 0, float_count = 0;
        for (size_t a = 0; a < (size_t)in->rhs.as.immediate; ++a) {
            if (call_argument_is_float(&p->blocks[b], i, a,
                                       (size_t)in->rhs.as.immediate)) {
                if (float_count == sizeof xregs / sizeof xregs[0]) return false;
                if (fprintf(out, "    movq %s, qword [r10 + %zu]\n",
                            xregs[float_count++], a * 8) < 0) return false;
            } else {
                if (integer_count == sizeof iregs / sizeof iregs[0]) return false;
                if (fprintf(out, "    mov %s, qword [r10 + %zu]\n",
                            iregs[integer_count++], a * 8) < 0) return false;
            }
        }
        if (float_count != 0 && fprintf(out, "    mov eax, %zu\n", float_count) < 0)
            return false;
        if (fprintf(out, "    lea rsp, [r10 + %" PRId64 "]\n"
                         "    call qword [rbp - %" PRIu64 "]\n",
                    in->rhs.as.immediate * 8, scratch + 16) < 0) return false;
        /* Each imported call has its own string records emitted in .rodata. */
        (void)lib_len;
        (void)sym_len;
    }
    if (function != NULL && (in->rhs.as.immediate & 1) != 0 &&
        fputs("    sub rsp, 8\n", out) == EOF) return false;
    if (function != NULL && fprintf(out, "    call was_fn_%u\n", function->id) < 0)
        return false;
    if (function != NULL && (in->rhs.as.immediate & 1) != 0 &&
        fputs("    add rsp, 8\n", out) == EOF) return false;
    if (in->rhs.as.immediate > 0 && function != NULL &&
        fprintf(out, "    add rsp, %" PRId64 "\n",
                in->rhs.as.immediate * 8) < 0) return false;
    return emit_store(out, in->dst);
}

static bool emit_instruction(FILE *out, const IRProgram *p, size_t b,
                             size_t i, uint64_t scratch) {
    const IRBlock *block = &p->blocks[b];
    const IRInstruction *in = &block->instructions[i];
    if (fprintf(out, "was_L_%u_%zu:\n", block->id, i) < 0) return false;
    switch (in->opcode) {
    case IR_OP_MOV:
        return emit_load(out, p, b, i, 'l', in->lhs) && emit_store(out, in->dst);
    case IR_OP_ADD: case IR_OP_SUB: case IR_OP_MUL: case IR_OP_DIV:
        if (!emit_load(out, p, b, i, 'l', in->lhs)) return false;
        if (in->opcode == IR_OP_DIV) {
            if (!emit_load(out, p, b, i, 'r', in->rhs) ||
                fputs("    mov r10, rax\n", out) == EOF ||
                !emit_load(out, p, b, i, 'l', in->lhs) ||
                fputs("    cqo\n    idiv r10\n", out) == EOF) return false;
        } else {
            if (in->opcode == IR_OP_ADD && fputs("    add rax, ", out) == EOF) return false;
            if (in->opcode == IR_OP_SUB && fputs("    sub rax, ", out) == EOF) return false;
            if (in->opcode == IR_OP_MUL && fputs("    imul rax, ", out) == EOF) return false;
            if (!emit_rhs(out, p, in->rhs) || fputc('\n', out) == EOF) return false;
        }
        return emit_store(out, in->dst);
    case IR_OP_CMP:
        return emit_load(out, p, b, i, 'l', in->lhs) &&
               fputs("    push rax\n", out) != EOF &&
               emit_load(out, p, b, i, 'r', in->rhs) &&
               fputs("    mov r10, rax\n    pop rax\n    cmp rax, r10\n", out) != EOF;
    case IR_OP_JMP:
        return in->dst.kind == IR_OPERAND_BLOCK &&
               fprintf(out, "    jmp was_L_%u_%u\n", block->id,
                       in->dst.as.block) >= 0;
    case IR_OP_JZ: case IR_OP_JNE: case IR_OP_JGZ: case IR_OP_JLZ:
    case IR_OP_JL: case IR_OP_JG: {
        const char *m = in->opcode == IR_OP_JZ ? "je" :
            in->opcode == IR_OP_JNE ? "jne" :
            (in->opcode == IR_OP_JGZ || in->opcode == IR_OP_JG) ? "jg" : "jl";
        return in->dst.kind == IR_OPERAND_BLOCK &&
               fprintf(out, "    %s was_L_%u_%u\n", m, block->id,
                       in->dst.as.block) >= 0;
    }
    case IR_OP_PUSH:
        return emit_load(out, p, b, i, 'l', in->lhs) &&
               fputs("    push rax\n", out) != EOF;
    case IR_OP_POP:
        return fputs("    pop rax\n", out) != EOF && emit_store(out, in->dst);
    case IR_OP_CALL:
        return emit_call(out, p, b, i, in, scratch);
    case IR_OP_RETURN:
        if (in->lhs.kind != IR_OPERAND_NONE &&
            !emit_load(out, p, b, i, 'l', in->lhs)) return false;
        return fputs("    mov rsp, rbp\n    pop rbp\n    ret\n", out) != EOF;
    case IR_OP_TEST:
        return emit_load(out, p, b, i, 'l', in->lhs) &&
               fputs("    test rax, rax\n", out) != EOF;
    case IR_OP_LOAD_IMPORT:
        /* Imports resolve lazily at the first qualified call. */
        return true;
    }
    return false;
}

static bool emit_rodata(FILE *out, const IRProgram *p) {
    if (fputs("section .rodata\n", out) == EOF) return false;
    for (size_t b = 0; b < p->count; ++b) {
        const IRBlock *block = &p->blocks[b];
        for (size_t i = 0; i < block->instruction_count; ++i) {
            const IRInstruction *in = &block->instructions[i];
            IROperand ops[] = {in->dst, in->lhs, in->rhs};
            for (size_t j = 0; j < 3; ++j) {
                if (ops[j].kind != IR_OPERAND_STRING) continue;
                unsigned char bytes[65536];
                size_t n = decode_string(ops[j].as.text, bytes, sizeof bytes);
                if (n == SIZE_MAX) return false;
                char label[80];
                snprintf(label, sizeof label, "was_s_%zu_%zu_%c", b, i,
                         "dlr"[j]);
                if (!emit_data_bytes(out, label, bytes, n)) return false;
            }
            if (in->opcode == IR_OP_CALL && in->lhs.kind == IR_OPERAND_SYMBOL &&
                !is_function_symbol(p, in->lhs)) {
                const char *sep = NULL;
                for (size_t k = 0; k + 1 < in->lhs.as.text.length; ++k)
                    if (in->lhs.as.text.start[k] == ':' &&
                        in->lhs.as.text.start[k + 1] == ':') sep = in->lhs.as.text.start + k;
                if (sep == NULL) return false;
                IRText lib = {in->lhs.as.text.start,
                              (size_t)(sep - in->lhs.as.text.start)};
                IRText sym = {sep + 2,
                              in->lhs.as.text.length - lib.length - 2};
                IRText mapped_lib;
                if (!map_library(p, in->lhs.as.text, &mapped_lib)) return false;
                lib = mapped_lib;
                char lib_label[80], sym_label[80];
                unsigned char libbuf[4096], symbuf[4096];
                if (lib.length > sizeof libbuf || sym.length > sizeof symbuf) return false;
                snprintf(lib_label, sizeof lib_label, "was_lib_%zu_%zu", b, i);
                snprintf(sym_label, sizeof sym_label, "was_sym_%zu_%zu", b, i);
                memcpy(libbuf, lib.start, lib.length);
                memcpy(symbuf, sym.start, sym.length);
                if (!emit_data_bytes(out, lib_label, libbuf, lib.length) ||
                    !emit_data_bytes(out, sym_label, symbuf, sym.length)) return false;
            }
        }
    }
    return !ferror(out);
}

static bool emit_bss(FILE *out, const IRProgram *p) {
    if (fputs("section .bss\n", out) == EOF) return false;
    for (size_t b = 0; b < p->count; ++b)
        for (size_t i = 0; i < p->blocks[b].instruction_count; ++i) {
            const IRInstruction *in = &p->blocks[b].instructions[i];
            IROperand ops[] = {in->dst, in->lhs, in->rhs};
            for (size_t j = 0; j < 3; ++j) {
                IROperand op = ops[j];
                if (op.kind != IR_OPERAND_SYMBOL ||
                    (in->opcode == IR_OP_CALL && j == 1) ||
                    is_function_symbol(p, op)) continue;
                bool seen = false;
                for (size_t pb = 0; pb <= b && !seen; ++pb) {
                    size_t end = pb == b ? i : p->blocks[pb].instruction_count;
                    for (size_t pi = 0; pi < end && !seen; ++pi) {
                        const IRInstruction *prior = &p->blocks[pb].instructions[pi];
                        IROperand prev[] = {prior->dst, prior->lhs, prior->rhs};
                        for (size_t pj = 0; pj < 3; ++pj)
                            if (prev[pj].kind == IR_OPERAND_SYMBOL &&
                                !(prior->opcode == IR_OP_CALL && pj == 1) &&
                                !is_function_symbol(p, prev[pj]) &&
                                prev[pj].as.text.length == op.as.text.length &&
                                memcmp(prev[pj].as.text.start, op.as.text.start,
                                       op.as.text.length) == 0) seen = true;
                    }
                }
                if (!seen) {
                    const IRInstruction *cur = &p->blocks[b].instructions[i];
                    IROperand cur_ops[] = {cur->dst, cur->lhs, cur->rhs};
                    for (size_t pj = 0; pj < j; ++pj)
                        if (cur_ops[pj].kind == IR_OPERAND_SYMBOL &&
                            !(cur->opcode == IR_OP_CALL && pj == 1) &&
                            !is_function_symbol(p, cur_ops[pj]) &&
                            cur_ops[pj].as.text.length == op.as.text.length &&
                            memcmp(cur_ops[pj].as.text.start, op.as.text.start,
                                   op.as.text.length) == 0) seen = true;
                }
                if (!seen && fputs("    ", out) != EOF &&
                    emit_ident(out, "was_g_", op.as.text) &&
                    fputs(": resq 1\n", out) == EOF) return false;
            }
        }
    return !ferror(out);
}

static bool emit_program(FILE *out, const IRProgram *p) {
    if (fputs("bits 64\ndefault rel\nextern was_resolve\n", out) == EOF ||
        !emit_rodata(out, p) || !emit_bss(out, p) ||
        fputs("section .text\n", out) == EOF) return false;
    bool has_entry = false;
    for (size_t b = 0; b < p->count; ++b)
        if (p->blocks[b].name.length == 5 &&
            memcmp(p->blocks[b].name.start, "entry", 5) == 0) has_entry = true;
    if (fputs("global main\nmain:\n    push rbp\n    mov rbp, rsp\n    xor eax, eax\n", out) == EOF) return false;
    if (has_entry && fputs("    call was_fn_0\n", out) == EOF) return false;
    if (fputs("    mov rsp, rbp\n    pop rbp\n    ret\n", out) == EOF) return false;

    for (size_t b = 0; b < p->count; ++b) {
        const IRBlock *block = &p->blocks[b];
        uint32_t max_value = 0;
        bool values = false;
        for (size_t i = 0; i < block->instruction_count; ++i) {
            IROperand ops[] = {block->instructions[i].dst,
                               block->instructions[i].lhs,
                               block->instructions[i].rhs};
            for (size_t j = 0; j < 3; ++j)
                if (ops[j].kind == IR_OPERAND_VALUE &&
                    (!values || ops[j].as.value > max_value)) {
                    values = true;
                    max_value = ops[j].as.value;
                }
        }
        uint64_t locals = values ? ((uint64_t)max_value + 1) * 8 : 0;
        locals = (locals + 15) & ~UINT64_C(15);
        uint64_t frame = locals + 16; /* Two scratch slots for imported calls. */
        if (fprintf(out, "\nwas_fn_%u:\n    push rbp\n    mov rbp, rsp\n    sub rsp, %" PRIu64 "\n",
                    block->id, frame) < 0) return false;
        for (size_t i = 0; i < block->instruction_count; ++i)
            if (!emit_instruction(out, p, b, i, locals)) return false;
        if (fprintf(out, "was_L_%u_%zu:\n    mov rsp, rbp\n    pop rbp\n    ret\n",
                    block->id, block->instruction_count) < 0) return false;
    }
    return !ferror(out);
}

int main(int argc, char **argv) {
    if (argc != 3) {
        fprintf(stderr, "Usage: %s <bytecode-file> <nasm-output>\n", argv[0]);
        return 2;
    }
    unsigned char *storage = NULL;
    IRProgram *program = convert_to_irprog(argv[1], &storage);
    if (program == NULL) {
        fprintf(stderr, "Invalid or unsupported bytecode file: %s\n", argv[1]);
        return 1;
    }
    FILE *out = fopen(argv[2], "w");
    if (out == NULL) {
        perror(argv[2]);
        kill_program(program);
        free(program);
        free(storage);
        return 1;
    }
    bool ok = emit_program(out, program);
    if (fclose(out) != 0) ok = false;
    if (!ok) fprintf(stderr, "Could not emit NASM for this bytecode.\n");
    kill_program(program);
    free(program);
    free(storage);
    return ok ? 0 : 1;
}
