#ifndef IR_H
#define IR_H

#include "../syntax/tree.h"
#include "irbuild.h"

IRProgram* generate_ir(AstNode* AST);


#endif