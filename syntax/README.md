FILES:

syntax.c -- main implementation
syntax.h -- header file for syntax.c
tree.h -- tree manipulation (ASTNode)

ABOUT:

syntax.c and all other files generate abstract syntax tree from WAS language.

example (log of syntax abstract tree debugging file: syntax.was):
(go to tree.h and uncomment AST_LIVE_TREE_BUILDING definition)

PROGRAM  (5 children)
├── IMPORTS  [IMPORTS "IMPORTS" @1:1]  (1 child)
│   └── LITERAL  [STRING_LITERAL "\"stdio.so\"" @2:5]
├── FUNCTION  [FUN "fun" @5:1]  (4 children)
│   ├── TYPE  [TYPE_VOID "void" @5:6]
│   ├── IDENTIFIER  [IDENTIFIER "test" @5:12]
│   ├── ARGUMENTS  [LPAREN "(" @5:17]  (1 child)
│   │   └── ARGUMENT  [IDENTIFIER "string" @5:22]  (1 child)
│   │       └── TYPE  [TYPE_STR "str" @5:18]
│   └── BLOCK  [LBRACE "{" @5:30]  (1 child)
│       └── EXPRESSION_STATEMENT  [IDENTIFIER "stdio" @6:5]  (1 child)
│           └── CALL  [IDENTIFIER "stdio" @6:5]  (1 child)
│               └── PARAMENTERS  [LPAREN "(" @6:17]  (1 child)
│                   └── PARAMETER  [IDENTIFIER "string" @6:18]
├── FUNCTION  [FUN "fun" @9:1]  (4 children)
│   ├── TYPE  [TYPE_VOID "void" @9:6]
│   ├── IDENTIFIER  [IDENTIFIER "test2" @9:12]
│   ├── ARGUMENTS  [LPAREN "(" @9:18]  (2 children)
│   │   ├── ARGUMENT  [IDENTIFIER "string" @9:23]  (1 child)
│   │   │   └── TYPE  [TYPE_STR "str" @9:19]
│   │   └── ARGUMENT  [IDENTIFIER "num" @9:35]  (1 child)
│   │       └── TYPE  [TYPE_INT "int" @9:31]
│   └── BLOCK  [LBRACE "{" @9:40]
├── ALIAS  [ALIAS "ALIAS" @13:1]  (1 child)
│   └── IDENTIFIER  [IDENTIFIER "stdio" @13:7]  (1 child)
│       └── LITERAL  [STRING_LITERAL "\"libc.so\"" @13:15]
└── FUNCTION  [FUN "fun" @15:1]  (4 children)
    ├── TYPE  [TYPE_INT "int" @15:6]
    ├── IDENTIFIER  [IDENTIFIER "main" @15:11]
    ├── ARGUMENTS  [LPAREN "(" @15:16]
    └── BLOCK  [LBRACE "{" @15:19]  (14 children)
        ├── EXPRESSION_STATEMENT  [IDENTIFIER "stdio" @16:5]  (1 child)
        │   └── CALL  [IDENTIFIER "stdio" @16:5]  (1 child)
        │       └── PARAMENTERS  [LPAREN "(" @16:17]  (1 child)
        │           └── PARAMETER  [STRING_LITERAL "\"Hello, World!\"" @16:18]
        ├── VARIABLE  [TYPE_VOID "void" @18:5]  (3 children)
        │   ├── TYPE  [TYPE_VOID "void" @18:5]
        │   ├── IDENTIFIER  [IDENTIFIER "z" @18:10]
        │   └── LITERAL  [INTEGER_LITERAL "0" @18:14]
        ├── VARIABLE  [TYPE_VOID "void" @19:5]  (3 children)
        │   ├── TYPE  [TYPE_VOID "void" @19:5]
        │   ├── IDENTIFIER  [IDENTIFIER "z" @19:10]
        │   └── LITERAL  [INTEGER_LITERAL "1" @19:14]
        ├── VARIABLE  [TYPE_INT "int" @20:5]  (3 children)
        │   ├── TYPE  [TYPE_INT "int" @20:5]
        │   ├── IDENTIFIER  [IDENTIFIER "a" @20:9]
        │   └── LITERAL  [INTEGER_LITERAL "2" @20:13]
        ├── VARIABLE  [TYPE_INT "int" @20:16]  (3 children)
        │   ├── TYPE  [TYPE_INT "int" @20:16]
        │   ├── IDENTIFIER  [IDENTIFIER "g" @20:20]
        │   └── LITERAL  [INTEGER_LITERAL "5" @20:24]
        ├── VARIABLE  [TYPE_STR "str" @21:5]  (3 children)
        │   ├── TYPE  [TYPE_STR "str" @21:5]
        │   ├── IDENTIFIER  [IDENTIFIER "b" @21:9]
        │   └── LITERAL  [STRING_LITERAL "\"b\"" @21:13]
        ├── VARIABLE  [TYPE_FLOAT "float" @22:5]  (3 children)
        │   ├── TYPE  [TYPE_FLOAT "float" @22:5]
        │   ├── IDENTIFIER  [IDENTIFIER "pi" @22:11]
        │   └── LITERAL  [FLOAT_LITERAL "3.141" @22:16]
        ├── VARIABLE  [TYPE_BOOL "bool" @23:5]  (3 children)
        │   ├── TYPE  [TYPE_BOOL "bool" @23:5]
        │   ├── IDENTIFIER  [IDENTIFIER "g" @23:10]
        │   └── LITERAL  [TRUE "true" @23:14]
        ├── IF  [IF "if" @25:5]  (3 children)
        │   ├── EXPRESSION_STATEMENT  [IDENTIFIER "g" @25:9]
        │   ├── BLOCK  [LBRACE "{" @25:12]  (1 child)
        │   │   └── EXPRESSION_STATEMENT  [IDENTIFIER "stdio" @26:9]  (1 child)
        │   │       └── CALL  [IDENTIFIER "stdio" @26:9]  (1 child)
        │   │           └── PARAMENTERS  [LPAREN "(" @26:21]  (1 child)
        │   │               └── PARAMETER  [STRING_LITERAL "\"G is equal to true\"" @26:22]
        │   └── BLOCK  [LBRACE "{" @27:12]  (1 child)
        │       └── EXPRESSION_STATEMENT  [IDENTIFIER "stdio" @28:9]  (1 child)
        │           └── CALL  [IDENTIFIER "stdio" @28:9]  (1 child)
        │               └── PARAMENTERS  [LPAREN "(" @28:21]  (1 child)
        │                   └── PARAMETER  [STRING_LITERAL "\"G is equal to false\"" @28:22]
        ├── WHILE  [WHILE "while" @31:5]  (2 children)
        │   ├── EXPRESSION_STATEMENT  [IDENTIFIER "g" @31:12]
        │   └── BLOCK  [LBRACE "{" @31:15]  (3 children)
        │       ├── EXPRESSION_STATEMENT  [IDENTIFIER "stdio" @39:9]  (1 child)
        │       │   └── CALL  [IDENTIFIER "stdio" @39:9]  (1 child)
        │       │       └── PARAMENTERS  [LPAREN "(" @39:21]  (1 child)
        │       │           └── PARAMETER  [STRING_LITERAL "\"Loop.\"" @39:22]
        │       ├── IF  [IF "if" @41:9]  (2 children)
        │       │   ├── BINARY  [EQUAL "==" @41:15]  (2 children)
        │       │   │   ├── EXPRESSION_STATEMENT  [IDENTIFIER "a" @41:13]
        │       │   │   └── LITERAL  [INTEGER_LITERAL "15" @41:18]
        │       │   └── BLOCK  [LBRACE "{" @41:22]  (2 children)
        │       │       ├── EXPRESSION_STATEMENT  [IDENTIFIER "stdio" @42:13]  (1 child)
        │       │       │   └── CALL  [IDENTIFIER "stdio" @42:13]  (1 child)
        │       │       │       └── PARAMENTERS  [LPAREN "(" @42:25]  (1 child)
        │       │       │           └── PARAMETER  [STRING_LITERAL "\"Breaking\"" @42:26]
        │       │       └── BREAK  [BREAK "break" @43:13]
        │       └── EXPRESSION_STATEMENT  [IDENTIFIER "a" @45:9]  (1 child)
        │           └── ASSIGNMENT  [ASSIGN "=" @45:11]  (2 children)
        │               ├── EXPRESSION_STATEMENT  [IDENTIFIER "a" @45:9]
        │               └── BINARY  [PLUS "+" @45:15]  (2 children)
        │                   ├── EXPRESSION_STATEMENT  [IDENTIFIER "a" @45:13]
        │                   └── LITERAL  [INTEGER_LITERAL "1" @45:17]
        ├── WHILE  [WHILE "while" @48:5]  (2 children)
        │   ├── BINARY  [GREATER ">" @48:14]  (2 children)
        │   │   ├── EXPRESSION_STATEMENT  [IDENTIFIER "a" @48:12]
        │   │   └── LITERAL  [INTEGER_LITERAL "5" @48:16]
        │   └── BLOCK  [LBRACE "{" @48:19]  (1 child)
        │       └── EXPRESSION_STATEMENT  [IDENTIFIER "a" @49:9]  (1 child)
        │           └── UNARY  [PLUS_PLUS "++" @49:10]  (1 child)
        │               └── EXPRESSION_STATEMENT  [IDENTIFIER "a" @49:9]
        ├── EXPRESSION_STATEMENT  [IDENTIFIER "test" @60:5]  (1 child)
        │   └── CALL  [IDENTIFIER "test" @60:5]  (1 child)
        │       └── PARAMENTERS  [LPAREN "(" @60:9]  (1 child)
        │           └── PARAMETER  [STRING_LITERAL "\"2. Hello, World!\"" @60:10]
        ├── VARIABLE  [TYPE_FLOAT "float" @62:5]  (3 children)
        │   ├── TYPE  [TYPE_FLOAT "float" @62:5]
        │   ├── IDENTIFIER  [IDENTIFIER "a" @62:11]
        │   └── LITERAL  [FLOAT_LITERAL "6.969" @62:15]
        └── EXPRESSION_STATEMENT  [IDENTIFIER "stdio" @64:5]  (1 child)
            └── CALL  [IDENTIFIER "stdio" @64:5]  (1 child)
                └── PARAMENTERS  [LPAREN "(" @64:15]  (1 child)
                    └── PARAMETER  [INTEGER_LITERAL "0" @64:16]
