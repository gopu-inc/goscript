#define _GNU_SOURCE
#include "native_codegen.h"

#include <ctype.h>
#include <errno.h>
#include <fcntl.h>
#include <limits.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>

typedef struct {
    FILE *out;
    ASTNodeList *functions;
    char *diagnostic;
    size_t diagnostic_capacity;
    int failed;
    int indent;
} NativeCompiler;

static void nc_fail(NativeCompiler *compiler, int line, const char *format, ...) {
    (void)line;
    if (compiler->failed) return;
    compiler->failed = 1;
    if (!compiler->diagnostic || !compiler->diagnostic_capacity) return;
    int offset = snprintf(compiler->diagnostic, compiler->diagnostic_capacity,
                          "Native compiler: ");
    if (offset < 0 || (size_t)offset >= compiler->diagnostic_capacity) return;
    va_list args;
    va_start(args, format);
    vsnprintf(compiler->diagnostic + offset,
              compiler->diagnostic_capacity - (size_t)offset, format, args);
    va_end(args);
}

static void nc_indent(NativeCompiler *compiler) {
    for (int i = 0; i < compiler->indent; i++) fputs("    ", compiler->out);
}

static int nc_valid_name(const char *name) {
    if (!name || !(isalpha((unsigned char)name[0]) || name[0] == '_')) return 0;
    for (const unsigned char *p = (const unsigned char *)name + 1; *p; p++)
        if (!(isalnum(*p) || *p == '_')) return 0;
    return 1;
}

static ASTNode *nc_find_function(NativeCompiler *compiler, const char *name) {
    if (!compiler->functions || !name) return NULL;
    for (int i = 0; i < compiler->functions->count; i++) {
        ASTNode *node = compiler->functions->nodes[i];
        if (node && node->function.name && strcmp(node->function.name, name) == 0)
            return node;
    }
    return NULL;
}

static void nc_c_string(FILE *out, const char *value) {
    fputc('"', out);
    for (const unsigned char *p = (const unsigned char *)(value ? value : ""); *p; p++) {
        switch (*p) {
            case '\\': fputs("\\\\", out); break;
            case '"': fputs("\\\"", out); break;
            case '\n': fputs("\\n", out); break;
            case '\r': fputs("\\r", out); break;
            case '\t': fputs("\\t", out); break;
            default:
                if (*p < 32 || *p >= 127) fprintf(out, "\\%03o", *p);
                else fputc(*p, out);
        }
    }
    fputc('"', out);
}

static const char *nc_binary_operator(Operator op) {
    switch (op) {
        case OP_ADD: return "+";
        case OP_SUB: return "-";
        case OP_MUL: return "*";
        case OP_DIV: return "/";
        case OP_MOD: return "%";
        case OP_EQ: return "==";
        case OP_NEQ: return "!=";
        case OP_LT: return "<";
        case OP_GT: return ">";
        case OP_LTE: return "<=";
        case OP_GTE: return ">=";
        case OP_AND: return "&&";
        case OP_OR: return "||";
        default: return NULL;
    }
}

static const char *nc_assign_operator(Operator op) {
    switch (op) {
        case OP_ASSIGN: return "=";
        case OP_ADD_ASSIGN: return "+=";
        case OP_SUB_ASSIGN: return "-=";
        case OP_MUL_ASSIGN: return "*=";
        case OP_DIV_ASSIGN: return "/=";
        case OP_MOD_ASSIGN: return "%=";
        default: return NULL;
    }
}

static const char *nc_decl_name(ASTNode *node) {
    return node && node->type == NODE_MUTS ? node->muts_decl.name : node ? node->var_decl.name : NULL;
}

static ASTNode *nc_decl_value(ASTNode *node) {
    return node && node->type == NODE_MUTS ? node->muts_decl.value : node ? node->var_decl.value : NULL;
}

static int nc_expr(NativeCompiler *compiler, ASTNode *node);

static int nc_call(NativeCompiler *compiler, ASTNode *node) {
    if (!node || node->type != NODE_CALL || !node->call.callee ||
        node->call.callee->type != NODE_IDENTIFIER) {
        nc_fail(compiler, 0,
                "only direct calls to compiled functions are supported");
        return 0;
    }
    const char *name = node->call.callee->identifier.name;
    ASTNode *function = nc_find_function(compiler, name);
    if (!function) {
        nc_fail(compiler, 0, "function '%s' is not available in native code", name);
        return 0;
    }
    int actual = node->call.args ? node->call.args->count : 0;
    int expected = function->function.params ? function->function.params->count : 0;
    if (actual != expected) {
        nc_fail(compiler, 0,
                "function '%s' expects %d argument(s), received %d", name, expected, actual);
        return 0;
    }
    fprintf(compiler->out, "gs_fn_%s(", name);
    for (int i = 0; i < actual; i++) {
        if (i) fputs(", ", compiler->out);
        if (!nc_expr(compiler, node->call.args->nodes[i])) return 0;
    }
    fputc(')', compiler->out);
    return !compiler->failed;
}

static int nc_expr(NativeCompiler *compiler, ASTNode *node) {
    if (!node || compiler->failed) return 0;
    switch (node->type) {
        case NODE_NUMBER:
            fprintf(compiler->out, "INT64_C(%lld)", node->number.value);
            return 1;
        case NODE_BOOL:
            fputs(node->bool_val.value ? "INT64_C(1)" : "INT64_C(0)", compiler->out);
            return 1;
        case NODE_IDENTIFIER:
            if (!nc_valid_name(node->identifier.name)) {
                nc_fail(compiler, 0, "invalid native identifier");
                return 0;
            }
            fprintf(compiler->out, "gs_v_%s", node->identifier.name);
            return 1;
        case NODE_BINARY_OP: {
            if (node->binary.op == OP_ASSIGN) {
                if (!node->binary.left || node->binary.left->type != NODE_IDENTIFIER) {
                    nc_fail(compiler, 0, "assignment target must be a variable name");
                    return 0;
                }
                fprintf(compiler->out, "(gs_v_%s = ", node->binary.left->identifier.name);
                if (!nc_expr(compiler, node->binary.right)) return 0;
                fputc(')', compiler->out);
                return 1;
            }
            const char *op = nc_binary_operator(node->binary.op);
            if (!op) {
                nc_fail(compiler, 0, "this binary operator is not supported yet");
                return 0;
            }
            fputc('(', compiler->out);
            if (!nc_expr(compiler, node->binary.left)) return 0;
            fprintf(compiler->out, " %s ", op);
            if (!nc_expr(compiler, node->binary.right)) return 0;
            fputc(')', compiler->out);
            return 1;
        }
        case NODE_ASSIGN_OP: {
            if (!node->assign_op.left || node->assign_op.left->type != NODE_IDENTIFIER) {
                nc_fail(compiler, 0, "assignment target must be a variable name");
                return 0;
            }
            const char *op = nc_assign_operator(node->assign_op.op);
            if (!op || node->assign_op.op == OP_ASSIGN) {
                nc_fail(compiler, 0, "unsupported compound assignment");
                return 0;
            }
            fprintf(compiler->out, "(gs_v_%s %s ", node->assign_op.left->identifier.name, op);
            if (!nc_expr(compiler, node->assign_op.right)) return 0;
            fputc(')', compiler->out);
            return 1;
        }
        case NODE_UNARY_OP: {
            const char *op = node->unary.op == OP_NEG ? "-" :
                             node->unary.op == OP_NOT ? "!" : NULL;
            if (!op) {
                nc_fail(compiler, 0, "this unary operator is not supported yet");
                return 0;
            }
            fprintf(compiler->out, "(%s", op);
            if (!nc_expr(compiler, node->unary.operand)) return 0;
            fputc(')', compiler->out);
            return 1;
        }
        case NODE_TERNARY:
            fputc('(', compiler->out);
            if (!nc_expr(compiler, node->ternary.condition)) return 0;
            fputs(" ? ", compiler->out);
            if (!nc_expr(compiler, node->ternary.true_expr)) return 0;
            fputs(" : ", compiler->out);
            if (!nc_expr(compiler, node->ternary.false_expr)) return 0;
            fputc(')', compiler->out);
            return 1;
        case NODE_CALL:
            return nc_call(compiler, node);
        default:
            nc_fail(compiler, 0,
                    "expression type %d is outside the current native subset", (int)node->type);
            return 0;
    }
}

static int nc_print_call(NativeCompiler *compiler, ASTNode *call) {
    const char *name = call->call.callee->identifier.name;
    int newline = strcmp(name, "println") == 0;
    int count = call->call.args ? call->call.args->count : 0;
    if (count > 1) {
        nc_fail(compiler, 0, "%s currently accepts at most one argument", name);
        return 0;
    }
    if (count == 0) {
        fputs(newline ? "puts(\"\");" : "fflush(stdout);", compiler->out);
        return 1;
    }
    ASTNode *arg = call->call.args->nodes[0];
    if (arg && arg->type == NODE_STRING) {
        fputs("fputs(", compiler->out);
        nc_c_string(compiler->out, arg->string_val.value);
        fputs(", stdout);", compiler->out);
        if (newline) fputs(" fputc('\\n', stdout);", compiler->out);
        return 1;
    }
    fputs("printf(\"%lld", compiler->out);
    if (newline) fputc('\\', compiler->out), fputc('n', compiler->out);
    fputs("\", (long long)(", compiler->out);
    if (!nc_expr(compiler, arg)) return 0;
    fputs("));", compiler->out);
    return 1;
}

static int nc_statement(NativeCompiler *compiler, ASTNode *node, int top_level);

static int nc_statement_list(NativeCompiler *compiler, ASTNodeList *list, int top_level) {
    if (!list) return 1;
    for (int i = 0; i < list->count && !compiler->failed; i++)
        if (!nc_statement(compiler, list->nodes[i], top_level)) return 0;
    return !compiler->failed;
}

static int nc_statement(NativeCompiler *compiler, ASTNode *node, int top_level) {
    if (!node || compiler->failed) return 0;
    nc_indent(compiler);
    switch (node->type) {
        case NODE_LET:
        case NODE_MUTS:
        case NODE_CONST:
            if (!nc_valid_name(nc_decl_name(node))) {
                nc_fail(compiler, 0, "invalid variable name");
                return 0;
            }
            {
            const char *name = nc_decl_name(node);
            ASTNode *value = nc_decl_value(node);
            if (top_level) {
                if (!value || (value->type != NODE_NUMBER && value->type != NODE_BOOL)) {
                    nc_fail(compiler, 0,
                            "top-level native values currently need an integer or boolean literal");
                    return 0;
                }
                fprintf(compiler->out, "static int64_t gs_v_%s = ", name);
                if (!nc_expr(compiler, value)) return 0;
            } else {
                fprintf(compiler->out, "int64_t gs_v_%s = ", name);
                if (value) {
                    if (!nc_expr(compiler, value)) return 0;
                } else fputs("INT64_C(0)", compiler->out);
            }
            fputs(";\n", compiler->out);
            return 1;
            }
        case NODE_EXPR_STMT:
            if (node->expr_stmt.expr && node->expr_stmt.expr->type == NODE_CALL &&
                node->expr_stmt.expr->call.callee &&
                node->expr_stmt.expr->call.callee->type == NODE_IDENTIFIER) {
                const char *name = node->expr_stmt.expr->call.callee->identifier.name;
                if (strcmp(name, "print") == 0 || strcmp(name, "println") == 0) {
                    if (!nc_print_call(compiler, node->expr_stmt.expr)) return 0;
                    fputc('\n', compiler->out);
                    return 1;
                }
            }
            if (!nc_expr(compiler, node->expr_stmt.expr)) return 0;
            fputs(";\n", compiler->out);
            return 1;
        case NODE_RETURN:
            fputs("return ", compiler->out);
            if (node->return_stmt.value) {
                if (!nc_expr(compiler, node->return_stmt.value)) return 0;
            } else fputs("INT64_C(0)", compiler->out);
            fputs(";\n", compiler->out);
            return 1;
        case NODE_IF:
            fputs("if (", compiler->out);
            if (!nc_expr(compiler, node->if_stmt.condition)) return 0;
            fputs(") {\n", compiler->out);
            compiler->indent++;
            if (!nc_statement_list(compiler, node->if_stmt.then_branch, 0)) return 0;
            compiler->indent--;
            nc_indent(compiler);
            if (node->if_stmt.else_branch) {
                fputs("} else {\n", compiler->out);
                compiler->indent++;
                if (!nc_statement_list(compiler, node->if_stmt.else_branch, 0)) return 0;
                compiler->indent--;
                nc_indent(compiler);
            }
            fputs("}\n", compiler->out);
            return 1;
        case NODE_WHILE:
            fputs("while (", compiler->out);
            if (!nc_expr(compiler, node->while_stmt.condition)) return 0;
            fputs(") {\n", compiler->out);
            compiler->indent++;
            if (!nc_statement_list(compiler, node->while_stmt.body, 0)) return 0;
            compiler->indent--;
            nc_indent(compiler);
            fputs("}\n", compiler->out);
            return 1;
        case NODE_BREAK: fputs("break;\n", compiler->out); return 1;
        case NODE_CONTINUE: fputs("continue;\n", compiler->out); return 1;
        case NODE_PROGRAM:
            return nc_statement_list(compiler, node->program.statements, top_level);
        default:
            nc_fail(compiler, 0,
                    "statement type %d is outside the current native subset", (int)node->type);
            return 0;
    }
}

static int nc_supported_type(ASTNode *type) {
    if (!type) return 1;
    if (type->type != NODE_TYPE_DEF) return 0;
    const char *name = type->type_def.name;
    return name && (!strcmp(name, "int") || !strcmp(name, "i8") ||
                    !strcmp(name, "i16") || !strcmp(name, "i32") ||
                    !strcmp(name, "i64") || !strcmp(name, "u8") ||
                    !strcmp(name, "u16") || !strcmp(name, "u32") ||
                    !strcmp(name, "u64") || !strcmp(name, "bool") ||
                    !strcmp(name, "boolean") || !strcmp(name, "void"));
}

static int nc_write_program(FILE *out, ASTNode *program, char *diagnostic, size_t capacity) {
    if (!program || program->type != NODE_PROGRAM || !program->program.statements) {
        if (diagnostic && capacity) snprintf(diagnostic, capacity, "Native compiler: no program AST");
        return 0;
    }
    ASTNodeList *statements = program->program.statements;
    ASTNodeList *functions = calloc(1, sizeof(*functions));
    if (!functions) return 0;
    for (int i = 0; i < statements->count; i++) {
        ASTNode *node = statements->nodes[i];
        if (node && node->type == NODE_IMPORT) {
            if (diagnostic && capacity) snprintf(diagnostic, capacity,
                "Native compiler: imports and runtime modules are not supported yet");
            free(functions->nodes); free(functions); return 0;
        }
        if (node && node->type == NODE_ASYNC_FUNCTION) {
            if (diagnostic && capacity) snprintf(diagnostic, capacity,
                "Native compiler: async functions are not supported yet");
            free(functions->nodes); free(functions); return 0;
        }
        if (node && (node->type == NODE_FUNCTION || node->type == NODE_PUBLIC_FUNCTION)) {
            if (!nc_valid_name(node->function.name) || !nc_supported_type(node->function.return_type)) {
                if (diagnostic && capacity) snprintf(diagnostic, capacity,
                    "Native compiler: unsupported function name or return type");
                free(functions); return 0;
            }
            for (int p = 0; node->function.params && p < node->function.params->count; p++) {
                ASTNode *param = node->function.params->nodes[p];
                if (!param || param->type != NODE_PARAM || !nc_valid_name(param->param.name) ||
                    !nc_supported_type(param->param.param_type) || param->param.default_value) {
                    if (diagnostic && capacity) snprintf(diagnostic, capacity,
                        "Native compiler: unsupported parameter in '%s'", node->function.name);
                    free(functions); return 0;
                }
            }
            ASTNode **items = realloc(functions->nodes, (size_t)(functions->count + 1) * sizeof(*items));
            if (!items) { free(functions->nodes); free(functions); return 0; }
            functions->nodes = items;
            functions->nodes[functions->count++] = node;
        }
    }
    NativeCompiler compiler = {out, functions, diagnostic, capacity, 0, 0};
    int has_main = nc_find_function(&compiler, "main") != NULL;
    if (has_main) {
        ASTNode *main_fn = nc_find_function(&compiler, "main");
        if (main_fn->function.params && main_fn->function.params->count) {
            nc_fail(&compiler, 0, "main() must not require parameters");
        }
    }

    fputs("#include <stdint.h>\n#include <stdio.h>\n\n", out);
    for (int i = 0; i < functions->count && !compiler.failed; i++) {
        ASTNode *fn = functions->nodes[i];
        fprintf(out, "static int64_t gs_fn_%s(", fn->function.name);
        int count = fn->function.params ? fn->function.params->count : 0;
        if (!count) fputs("void", out);
        for (int p = 0; p < count; p++) {
            if (p) fputs(", ", out);
            fprintf(out, "int64_t gs_v_%s", fn->function.params->nodes[p]->param.name);
        }
        fputs(");\n", out);
    }
    fputc('\n', out);
    for (int i = 0; i < statements->count && !compiler.failed; i++) {
        ASTNode *node = statements->nodes[i];
        if (node && (node->type == NODE_LET || node->type == NODE_CONST || node->type == NODE_MUTS))
            nc_statement(&compiler, node, 1);
    }
    fputc('\n', out);
    for (int i = 0; i < functions->count && !compiler.failed; i++) {
        ASTNode *fn = functions->nodes[i];
        fprintf(out, "static int64_t gs_fn_%s(", fn->function.name);
        int count = fn->function.params ? fn->function.params->count : 0;
        if (!count) fputs("void", out);
        for (int p = 0; p < count; p++) {
            if (p) fputs(", ", out);
            fprintf(out, "int64_t gs_v_%s", fn->function.params->nodes[p]->param.name);
        }
        fputs(") {\n", out);
        compiler.indent = 1;
        nc_statement_list(&compiler, fn->function.body, 0);
        if (!compiler.failed) {
            nc_indent(&compiler);
            fputs("return INT64_C(0);\n", out);
        }
        fputs("}\n\n", out);
    }
    if (!compiler.failed) {
        fputs("int main(void) {\n", out);
        if (has_main) fputs("    return (int)gs_fn_main();\n", out);
        else {
            compiler.indent = 1;
            for (int i = 0; i < statements->count && !compiler.failed; i++) {
                ASTNode *node = statements->nodes[i];
                if (node && (node->type == NODE_FUNCTION || node->type == NODE_PUBLIC_FUNCTION)) continue;
                if (node && (node->type == NODE_LET || node->type == NODE_CONST || node->type == NODE_MUTS)) continue;
                nc_statement(&compiler, node, 0);
            }
            if (!compiler.failed) fputs("    return 0;\n", out);
        }
        fputs("}\n", out);
    }
    int ok = !compiler.failed;
    free(functions->nodes);
    free(functions);
    return ok;
}

int native_codegen_compile(ASTNode *program, const char *output,
                           char *diagnostic, size_t diagnostic_capacity) {
    if (diagnostic && diagnostic_capacity) diagnostic[0] = 0;
    if (!output || !*output) {
        if (diagnostic && diagnostic_capacity) snprintf(diagnostic, diagnostic_capacity,
                                                        "Native compiler: output path is required");
        return 0;
    }
    char path[] = "/tmp/goscript-native-XXXXXX.c";
    int fd = mkstemps(path, 2);
    if (fd < 0) {
        if (diagnostic && diagnostic_capacity) snprintf(diagnostic, diagnostic_capacity,
            "Native compiler: cannot create temporary source: %s", strerror(errno));
        return 0;
    }
    FILE *out = fdopen(fd, "w");
    if (!out) { close(fd); unlink(path); return 0; }
    int generated = nc_write_program(out, program, diagnostic, diagnostic_capacity);
    if (fclose(out) != 0) generated = 0;
    if (!generated) { unlink(path); return 0; }

    size_t output_len = strlen(output);
    char *temporary_output = malloc(output_len + sizeof(".tmpXXXXXX"));
    if (!temporary_output) { unlink(path); return 0; }
    snprintf(temporary_output, output_len + sizeof(".tmpXXXXXX"), "%s.tmpXXXXXX", output);
    int output_fd = mkstemp(temporary_output);
    if (output_fd < 0) {
        if (diagnostic && diagnostic_capacity) snprintf(diagnostic, diagnostic_capacity,
            "Native compiler: cannot prepare output beside '%s': %s", output, strerror(errno));
        free(temporary_output); unlink(path); return 0;
    }
    close(output_fd);

    pid_t child = fork();
    if (child == 0) {
        execlp("cc", "cc", "-std=c11", "-O2", path, "-o", temporary_output, "-lm", (char *)NULL);
        _exit(127);
    }
    if (child < 0) {
        if (diagnostic && diagnostic_capacity) snprintf(diagnostic, diagnostic_capacity,
            "Native compiler: cannot start the C toolchain: %s", strerror(errno));
        unlink(path); unlink(temporary_output); free(temporary_output); return 0;
    }
    int status = 0;
    while (waitpid(child, &status, 0) < 0) {
        if (errno == EINTR) continue;
        status = -1; break;
    }
    unlink(path);
    if (status == -1 || !WIFEXITED(status) || WEXITSTATUS(status) != 0) {
        if (diagnostic && diagnostic_capacity && !diagnostic[0])
            snprintf(diagnostic, diagnostic_capacity,
                "Native compiler: host C compiler failed; this source may be outside the supported subset");
        unlink(temporary_output);
        free(temporary_output);
        return 0;
    }
    chmod(temporary_output, 0755);
    if (rename(temporary_output, output) != 0) {
        if (diagnostic && diagnostic_capacity) snprintf(diagnostic, diagnostic_capacity,
            "Native compiler: cannot publish executable '%s': %s", output, strerror(errno));
        unlink(temporary_output); free(temporary_output); return 0;
    }
    free(temporary_output);
    return 1;
}
