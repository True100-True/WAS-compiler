CC = gcc
CFLAGS = -std=c11 -Wall -Wextra -Wpedantic -O2
CFLAGS_FAST = -Ofast -march=native -flto -funroll-loops
LDLIBS =
NASM ?= nasm
WAS_LIBS ?= -ldl

SRC := main.c lexer/lexer.c syntax/syntax.c static/analyze.c ir/ir.c bytecode/generate.c
HEADERS := lexer/lexer.h syntax/syntax.h static/analyze.h ir/ir.h bytecode/generate.h
DST := was.bin

all: $(DST)

$(DST): $(SRC) $(HEADERS)
	$(CC) $(CFLAGS) $(SRC) -o $@ $(LDLIBS)

clean:
	rm -f $(DST)
	rm -rf $(BUILD_DIR)
	$(MAKE) -C std clean

.PHONY: all
