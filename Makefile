CC = gcc
CFLAGS = -std=c11 -Wall -Wextra -Wpedantic -O2
CFLAGS_FAST = -Ofast -march=native -flto -funroll-loops
LDLIBS =
NASM ?= nasm
WAS_LIBS ?= -ldl

SRC := main.c lexer/lexer.c syntax/syntax.c static/analyze.c ir/ir.c bytecode/generate.c
HEADERS := lexer/lexer.h syntax/syntax.h static/analyze.h ir/ir.h bytecode/generate.h
DST := was.bin

all: $(DST) backend

$(DST): $(SRC) $(HEADERS)
	$(CC) $(CFLAGS) $(SRC) -o $@ $(LDLIBS)

clean:
	rm -f $(DST)
	#rm -rf $(BUILD_DIR)
	#$(MAKE) -C std clean

backend:
	$(MAKE) -C backends all

backends/bcnasm.bin: backends/bytecode_to_nasm.c backends/convert.h ir/irbuild.h
	$(MAKE) -C backends all

SOURCE ?= test2.was
PROGRAM ?= $(basename $(SOURCE))
BYTECODE := $(PROGRAM).wasbc
ASM := $(PROGRAM).asm
OBJECT := $(PROGRAM).o

linux: $(PROGRAM)

$(PROGRAM): $(DST) backends/bcnasm.bin backends/runtime.c $(SOURCE)
	./$(DST) $(SOURCE) -o $(BYTECODE)
	./backends/bcnasm.bin $(BYTECODE) $(ASM)
	$(NASM) -f elf64 -o $(OBJECT) $(ASM)
	$(CC) -no-pie -o $@ $(OBJECT) backends/runtime.c -ldl

run: linux
	./$(PROGRAM)

.PHONY: all backend linux run
