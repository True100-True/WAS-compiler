 

<div align="center">
    <h1>WAS compiler</h1>
    <img src="logo.bmp" width=250 height=250></img>
</div>

### About
The WAS public domain compiler. 
Very simple implementation of WAS language. 
It is intendted for my OS (Archangel OS) to be THE language that controls everything.
WAS language is C-like, dynamic library loading friendly. 
Useful fact: you can import libc library and use C functions.
Supports ONLY System V ABI's (Linux, UNIX-like) 

##### Notes

* Very early, in development and dumb compiler 
    It is mostly because I worked only 2 weeks.
* Examples are in tests/ well not very rich
* A lot of it is AI, I coded everything myself but there are some parts..
* Backends (backends/) are translation tools from was bytecode to other stuff
* Runtime, std, etc. are in seperate repo (sort of like libc stuff)

#### TODO path
- [X] a version
- [ ] Remove AI 
- [ ] Emulator for bytecode
- [ ] Cleaner bytecode to nasm translation 
- [ ] Better REPL 
- [ ] JIT 
- [ ] Documentation 

### Run Guide
Clone project and go to copied dir
```shell 
git clone https://github.com/True100-True/WAS-compiler
cd WAS-compiler
```
Build compiler
```shell
make
```
To use the compiler you can try REPL
```make
./was.bin
```
All your code gets compiled to out.bin

### Credit
**https://llvm.org/docs/** 
    - For amazing documentation about compilers

### Architecture
Code flows through 4 major 'milestones'
1. AST tree building 
    - parses features, checks for syntax, ...
2. static analysis 
    - removes duplicates, raises errors, mathematical foldable expressions
3. IR generation 
    - generate instructions for low level abstraction (should be translable to any architecture) 
4. Bytecode dump 
    - generates bytecode storable and recoverable from file 

After dumping into bytecode file we can use any backend we like to either translate the bytecode.
Inspired by java.class functions 
