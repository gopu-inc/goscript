#ifndef GOSCRIPT_NATIVE_CODEGEN_H
#define GOSCRIPT_NATIVE_CODEGEN_H

#include "../ast/ast.h"
#include <stddef.h>

/* Compile the supported integer/boolean Goscript subset into a host executable. */
int native_codegen_compile(ASTNode *program, const char *output,
                           char *diagnostic, size_t diagnostic_capacity);

#endif
