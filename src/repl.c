#include <readline/history.h>
#include <readline/readline.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "interpreter.h"
#include "lexer/token_cache.h"

extern ASTNode* program_root;
extern FILE* yyin;
extern int yyparse(void);

#define GREEN "\033[32m"
#define CYAN "\033[36m"
#define RESET "\033[0m"
#define BOLD "\033[1m"

static int append_text(char** buffer, size_t* length, const char* text, size_t text_length) {
    if (text_length > (size_t)-1 - *length - 1) return 0;
    char* resized = realloc(*buffer, *length + text_length + 1);
    if (!resized) return 0;
    memcpy(resized + *length, text, text_length);
    *length += text_length;
    resized[*length] = '\0';
    *buffer = resized;
    return 1;
}

static int has_open_delimiter(const char* source) {
    char* delimiters = NULL;
    size_t depth = 0;
    size_t capacity = 0;
    int in_comment = 0;
    char quote = '\0';
    int escaped = 0;

    for (size_t i = 0; source[i]; i++) {
        char c = source[i];
        if (c == '\n') {
            in_comment = 0;
            quote = '\0';
            escaped = 0;
            continue;
        }
        if (in_comment) continue;

        if (quote) {
            if (escaped) escaped = 0;
            else if (c == '\\') escaped = 1;
            else if (c == quote) quote = '\0';
            continue;
        }

        if (c == '/' && source[i + 1] == '/') {
            in_comment = 1;
            i++;
        } else if (c == '"' || c == '\'') {
            quote = c;
        } else if (c == '{' || c == '(' || c == '[') {
            if (depth == capacity) {
                size_t new_capacity = capacity ? capacity * 2 : 16;
                char* resized = realloc(delimiters, new_capacity);
                if (!resized) {
                    free(delimiters);
                    return 0;
                }
                delimiters = resized;
                capacity = new_capacity;
            }
            delimiters[depth++] = c;
        } else if (c == '}' || c == ')' || c == ']') {
            char expected = c == '}' ? '{' : c == ')' ? '(' : '[';
            if (!depth || delimiters[depth - 1] != expected) {
                free(delimiters);
                return 0;
            }
            depth--;
        }
    }

    free(delimiters);
    return depth > 0;
}

static int ends_with_continuation(const char* input, size_t length) {
    size_t slash_count = 0;
    while (length > slash_count && input[length - slash_count - 1] == '\\') slash_count++;
    return slash_count % 2 != 0;
}

static int evaluate_input(InterpreterSession* session, const char* source) {
    FILE* input = tmpfile();
    if (!input) {
        perror("REPL: cannot create temporary source");
        return 1;
    }

    size_t source_length = strlen(source);
    if (fwrite(source, 1, source_length, input) != source_length ||
        fputc('\n', input) == EOF || fflush(input) != 0) {
        perror("REPL: cannot write temporary source");
        fclose(input);
        return 1;
    }
    rewind(input);

    program_root = NULL;
    yyin = input;
    int parse_result;
    if (!gs_token_cache_prepare("REPL", source, source_length)) {
        fprintf(stderr, "REPL: cannot tokenize input\n");
        gs_token_cache_finish();
        fclose(input);
        yyin = NULL;
        return 1;
    }
    parse_result = yyparse();
    gs_token_cache_finish();
    fclose(input);
    yyin = NULL;

    if (parse_result == 0 && program_root) {
        if (interpreter_session_execute(session, program_root, "REPL") == 0) {
            program_root = NULL;
        } else {
            fprintf(stderr, "REPL: could not retain parsed program\n");
            parse_result = 1;
        }
    } else if (parse_result == 0) {
        fprintf(stderr, "REPL: parsing produced no program\n");
        parse_result = 1;
    }

    if (program_root) {
        free_ast(program_root);
        program_root = NULL;
    }
    return parse_result != 0;
}

static void show_help(void) {
    printf("\n%s=== Goscript REPL Help ===%s\n", BOLD CYAN, RESET);
    printf("  .exit   Exit the REPL\n");
    printf("  .help   Show this help\n");
    printf("  .clear  Clear the screen\n");
    printf("  .reset  Reset Goscript state and keep command history\n");
    printf("\n");
    printf("Open braces, parentheses, and brackets continue on the next line.\n");
    printf("A trailing backslash also continues input explicitly.\n\n");
}

int repl_main(void) {
    printf("\n%s╔════════════════════════════════════════╗%s\n", BOLD CYAN, RESET);
    printf("%s║             Goscript REPL              ║%s\n", BOLD CYAN, RESET);
    printf("%s║          Type .help for help           ║%s\n", BOLD CYAN, RESET);
    printf("%s╚════════════════════════════════════════╝%s\n\n", BOLD CYAN, RESET);

    InterpreterSession* session = interpreter_session_create();
    if (!session) {
        fprintf(stderr, "REPL: could not initialize interpreter session\n");
        return 1;
    }

    char* source = NULL;
    size_t source_length = 0;
    int continuing = 0;

    for (;;) {
        char* input = readline(continuing ? "... " : GREEN ">>> " RESET);
        if (!input) {
            if (continuing) fprintf(stderr, "\nREPL: incomplete input discarded at end of input\n");
            free(source);
            break;
        }

        if (*input) add_history(input);
        if (!continuing) {
            if (strcmp(input, ".exit") == 0) {
                free(input);
                break;
            }
            if (strcmp(input, ".help") == 0) {
                show_help();
                free(input);
                continue;
            }
            if (strcmp(input, ".clear") == 0) {
                printf("\033[2J\033[H");
                free(input);
                continue;
            }
            if (strcmp(input, ".reset") == 0) {
                if (interpreter_session_reset(session) != 0) {
                    fprintf(stderr, "REPL: could not reset interpreter session\n");
                    free(input);
                    free(source);
                    interpreter_session_destroy(session);
                    return 1;
                }
                free(input);
                continue;
            }
        }

        size_t input_length = strlen(input);
        int explicit_continuation = ends_with_continuation(input, input_length);
        if (explicit_continuation) input_length--;
        if (!source_length && input_length == 0 && !explicit_continuation) {
            free(input);
            continue;
        }

        char separator = explicit_continuation ? ' ' : '\n';
        if (!append_text(&source, &source_length, input, input_length) ||
            !append_text(&source, &source_length, &separator, 1)) {
            fprintf(stderr, "REPL: out of memory while buffering input\n");
            free(input);
            free(source);
            interpreter_session_destroy(session);
            return 1;
        }
        free(input);

        continuing = explicit_continuation || has_open_delimiter(source);
        if (continuing) continue;

        evaluate_input(session, source);
        free(source);
        source = NULL;
        source_length = 0;
    }

    interpreter_session_destroy(session);
    printf("%sGoodbye!%s\n", GREEN, RESET);
    return 0;
}
