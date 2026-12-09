CC = gcc
CFLAGS = -std=c11 -Wall -Wextra -Wpedantic -O2

SRC := bytecode_to_nasm.c
HEADERS := convert.h ../ir/irbuild.h

DST := bcnasm.bin

all: $(DST)
$(DST): $(SRC) $(HEADERS)
	$(CC) $(CFLAGS) $(SRC) -o $@ $(LDLIBS)
clean:
	rm -f $(DST)
	
.PHONY: all
