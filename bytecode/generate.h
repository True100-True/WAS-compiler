#ifndef BYTECODE_GENERATE_H
#define BYTECODE_GENERATE_H

#include <stdbool.h>
#include "../ir/irbuild.h"

bool flush_ir(IRProgram *prog, char* ofile_name);

#endif