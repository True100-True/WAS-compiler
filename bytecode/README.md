# WAS bytecode

`bytecode/generate.c` writes version 1 of the WAS bytecode as a binary file. It
contains a file header, named IR blocks, length-prefixed instructions with
typed operands, and a closing marker. It is not the human-readable IR dump
described by the older text in this document's history.

`backends/convert.h` reads that format into an `IRProgram`. The NASM backend
consumes the resulting program and emits 64-bit Linux System V assembly.

Build the compiler and backend with `make`. To produce and run a Linux
executable from a source file:

```sh
make linux SOURCE=program.was
./program
```

The generated executable links `backends/runtime.c` for lazy `dlopen`/`dlsym`
resolution of qualified calls such as `library.so::symbol`. The compiler can
also write bytecode directly with `./was.bin program.was -o program.wasbc`.
