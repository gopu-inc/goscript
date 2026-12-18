%{
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "parser.h"

/* Keep the real scanner available to the persistent token-cache wrapper. */
#define YY_DECL int goscript_scan_token(void)

extern int yylineno;
extern char* yytext;

void yyerror(const char* msg);
%}

%option noyywrap
%option yylineno

/* État exclusif pour les décorateurs @app::server(port=8080) */
%x DECORATOR

%%

^#![^\n]*             { /* Ignorer le shebang du lanceur golem. */ }

 /* ============================================ */
 /*   DÉCORATEURS  @name  ou  @ns::name(...)     */
 /* ============================================ */

"@"                     { BEGIN(DECORATOR); return TOKEN_AT; }

<DECORATOR>[a-zA-Z_][a-zA-Z0-9_]* {
    yylval.string = strdup(yytext);
    return TOKEN_IDENTIFIER;
}
<DECORATOR>"::"         { return TOKEN_DOUBLE_COLON; }
<DECORATOR>"("          { return TOKEN_LPAREN; }
<DECORATOR>")"          { BEGIN(INITIAL); return TOKEN_RPAREN; }
<DECORATOR>"="          { return TOKEN_ASSIGN; }
<DECORATOR>","          { return TOKEN_COMMA; }
<DECORATOR>[0-9]+       { yylval.number = atoi(yytext); return TOKEN_NUMBER; }
<DECORATOR>[0-9]+\.[0-9]+ { yylval.float_val = atof(yytext); return TOKEN_FLOAT; }
<DECORATOR>\"(\\.|[^"\\])*\" {
    int len = strlen(yytext);
    char* s = malloc(len - 1);
    int i, j = 0;
    for (i = 1; i < len - 1; i++) s[j++] = yytext[i];
    s[j] = '\0';
    yylval.string = s;
    return TOKEN_STRING;
}
<DECORATOR>[ \t]+       { /* ignorer les espaces */ }
<DECORATOR>"\n"         { BEGIN(INITIAL); }
<DECORATOR>.            { BEGIN(INITIAL); yyless(0); }

 /* ============================================ */
 /*              MOTS-CLÉS                       */
 /* ============================================ */

"async"                 { return TOKEN_ASYNC; }
"with"                  { return TOKEN_WITH; }
"whith"                 { return TOKEN_WITH; }
"use"                   { return TOKEN_USE; }
"await"                 { return TOKEN_AWAIT; }
"spawn"                 { return TOKEN_SPAWN; }
"fn"                    { return TOKEN_FN; }
"lt"                    { return TOKEN_LET; }
"let"                   { return TOKEN_LET; }     /* alias backward-compat */
"cn"                    { return TOKEN_CONST; }
"ret"                   { return TOKEN_RETURN; }
"return"                { return TOKEN_RETURN; }  /* alias backward-compat */
"if"                    { return TOKEN_IF; }
"else"                  { return TOKEN_ELSE; }
"for"                   { return TOKEN_FOR; }
"while"                 { return TOKEN_WHILE; }
"loop"                  { return TOKEN_LOOP; }
"break"                 { return TOKEN_BREAK; }
"continue"              { return TOKEN_CONTINUE; }
"lambda"                { return TOKEN_LAMBDA; }
"nnl"                   { return TOKEN_NNL; }
"jmp"                   { return TOKEN_JMP; }
"import"                { return TOKEN_IMPORT; }
"export"                { return TOKEN_EXPORT; }
"packet"                { return TOKEN_PACKET; }
^[ \t]*"golem"/[ \t]+ { return TOKEN_GOLEM; }
"struct"                { return TOKEN_STRUCT; }
"class"                 { return TOKEN_STRUCT; }
"enm"                   { return TOKEN_ENUM; }
"impl"                  { return TOKEN_IMPL; }
"match"                 { return TOKEN_MATCH; }
"type"                  { return TOKEN_TYPE; }
"true"                  { return TOKEN_TRUE; }
"false"                 { return TOKEN_FALSE; }
"nil"                   { return TOKEN_NIL; }
"as"                    { return TOKEN_AS; }
"in"                    { return TOKEN_IN; }
"from"                  { return TOKEN_FROM; }
"pub"                   { return TOKEN_PUB; }
"new"                   { return TOKEN_NEW; }
"only"                  { return TOKEN_ONLY; }
"sandbox"               { return TOKEN_SANDBOX; }
"allow_ffi"            { return TOKEN_ALLOW_FFI; }
"security"              { return TOKEN_SECURITY; }
"extends"               { return TOKEN_EXTENDS; }
"dict"                  { return TOKEN_DICT; }
"map"                   { return TOKEN_MAP; }
"timeout"               { return TOKEN_TIMEOUT; }
"muts"                  { return TOKEN_MUTS; }
"unsafe"                { return TOKEN_UNSAFE; }
"_"                     { return TOKEN_UNDERSCORE; }
"sysf"                  { return TOKEN_SYSF; }
"sh"                    { return TOKEN_SH; }
"switch"                { return TOKEN_SWITCH; }
 /* Try/Catch/Throw */
"try"                   { return TOKEN_TRY; }
"catch"                 { return TOKEN_CATCH; }
"finally"               { return TOKEN_FINALLY; }
"throw"                 { return TOKEN_THROW; }
"except"                { return TOKEN_EXCEPT; }
"raise"                 { return TOKEN_RAISE; }

 /* Types primitifs (traités comme identifiants) */
"int"                   { yylval.string = strdup(yytext); return TOKEN_IDENTIFIER; }
"float"                 { yylval.string = strdup(yytext); return TOKEN_IDENTIFIER; }
"string"                { yylval.string = strdup(yytext); return TOKEN_IDENTIFIER; }
"bool"                  { yylval.string = strdup(yytext); return TOKEN_IDENTIFIER; }
"void"                  { yylval.string = strdup(yytext); return TOKEN_IDENTIFIER; }

 /* ============================================ */
 /*              IDENTIFIANTS                    */
 /* ============================================ */

[a-zA-Z_][a-zA-Z0-9_]*  { 
    yylval.string = strdup(yytext); 
    return TOKEN_IDENTIFIER; 
}

 /* ============================================ */
 /*              NOMBRES                         */
 /* ============================================ */

[0-9]+                  {
    yylval.number = strtoll(yytext, NULL, 10);
    return TOKEN_NUMBER;
}

[0-9]+\.[0-9]+          {
    yylval.float_val = atof(yytext);
    return TOKEN_FLOAT;
}

0x[0-9a-fA-F]+          {
    yylval.number = strtoll(yytext, NULL, 16);
    return TOKEN_NUMBER;
}

0[0-7]+                 {
    yylval.number = strtoll(yytext, NULL, 8);
    return TOKEN_NUMBER;
}

0b[01]+                 {
    yylval.number = strtoll(yytext + 2, NULL, 2);
    return TOKEN_NUMBER;
}

 /* ============================================ */
 /*              F-STRINGS                       */
 /* ============================================ */

f\"(\\.|[^"\\])*\"     {
    int len = strlen(yytext);
    char* raw = malloc(len - 2);
    int i, j = 0;
    for (i = 2; i < len - 1; i++) {
        if (yytext[i] == '\\' && i+1 < len-1) {
            i++;
            switch (yytext[i]) {
                case 'n': raw[j++] = '\n'; break;
                case 't': raw[j++] = '\t'; break;
                case 'r': raw[j++] = '\r'; break;
                case '\\': raw[j++] = '\\'; break;
                case '"': raw[j++] = '"'; break;
                case '\'': raw[j++] = '\''; break;
                case '{': raw[j++] = '{'; break;
                case '}': raw[j++] = '}'; break;
                /* Support ANSI Escape \033 ou \x1b */
                case '0':
                    if (i+2 < len-1 && yytext[i+1] == '3' && yytext[i+2] == '3') {
                        raw[j++] = '\033';
                        i += 2;
                    } else {
                        raw[j++] = '0';
                    }
                    break;
                case 'x':
                    if (i+2 < len-1 && yytext[i+1] == '1' && yytext[i+2] == 'b') {
                        raw[j++] = '\033';
                        i += 2;
                    } else {
                        raw[j++] = 'x';
                    }
                    break;
                default: raw[j++] = yytext[i]; break;
            }
        } else {
            raw[j++] = yytext[i];
        }
    }
    raw[j] = '\0';
    yylval.string = raw;
    return TOKEN_F_STRING;
}

f\'(\\.|[^'\\])*\'     {
    int len = strlen(yytext);
    char* raw = malloc(len - 2);
    int i, j = 0;
    for (i = 2; i < len - 1; i++) {
        if (yytext[i] == '\\' && i+1 < len-1) {
            i++;
            switch (yytext[i]) {
                case 'n': raw[j++] = '\n'; break;
                case 't': raw[j++] = '\t'; break;
                case 'r': raw[j++] = '\r'; break;
                case '\\': raw[j++] = '\\'; break;
                case '\'': raw[j++] = '\''; break;
                case '"': raw[j++] = '"'; break;
                case '{': raw[j++] = '{'; break;
                case '}': raw[j++] = '}'; break;
                /* Support ANSI Escape */
                case '0':
                    if (i+2 < len-1 && yytext[i+1] == '3' && yytext[i+2] == '3') {
                        raw[j++] = '\033';
                        i += 2;
                    } else {
                        raw[j++] = '0';
                    }
                    break;
                case 'x':
                    if (i+2 < len-1 && yytext[i+1] == '1' && yytext[i+2] == 'b') {
                        raw[j++] = '\033';
                        i += 2;
                    } else {
                        raw[j++] = 'x';
                    }
                    break;
                default: raw[j++] = yytext[i]; break;
            }
        } else {
            raw[j++] = yytext[i];
        }
    }
    raw[j] = '\0';
    yylval.string = raw;
    return TOKEN_F_STRING;
}

 /* ============================================ */
 /*              CHAÎNES                        */
 /* ============================================ */

\"(\\.|[^"\\])*\"       {
    int len = strlen(yytext);
    char* str = malloc(len - 1);
    int i, j = 0;
    for (i = 1; i < len - 1; i++) {
        if (yytext[i] == '\\' && i+1 < len-1) {
            i++;
            switch (yytext[i]) {
                case 'n': str[j++] = '\n'; break;
                case 't': str[j++] = '\t'; break;
                case 'r': str[j++] = '\r'; break;
                case '\\': str[j++] = '\\'; break;
                case '"': str[j++] = '"'; break;
                case '\'': str[j++] = '\''; break;
                /* Support ANSI Escape */
                case '0':
                    if (i+2 < len-1 && yytext[i+1] == '3' && yytext[i+2] == '3') {
                        str[j++] = '\033';
                        i += 2;
                    } else {
                        str[j++] = '0';
                    }
                    break;
                case 'x':
                    if (i+2 < len-1 && yytext[i+1] == '1' && yytext[i+2] == 'b') {
                        str[j++] = '\033';
                        i += 2;
                    } else {
                        str[j++] = 'x';
                    }
                    break;
                default: str[j++] = yytext[i]; break;
            }
        } else {
            str[j++] = yytext[i];
        }
    }
    str[j] = '\0';
    yylval.string = str;
    return TOKEN_STRING;
}

\'(\\.|[^'\\])*\'       {
    int len = strlen(yytext);
    char* str = malloc(len - 1);
    int i, j = 0;
    for (i = 1; i < len - 1; i++) {
        if (yytext[i] == '\\' && i+1 < len-1) {
            i++;
            switch (yytext[i]) {
                case 'n': str[j++] = '\n'; break;
                case 't': str[j++] = '\t'; break;
                case 'r': str[j++] = '\r'; break;
                case '\\': str[j++] = '\\'; break;
                case '\'': str[j++] = '\''; break;
                case '"': str[j++] = '"'; break;
                /* Support ANSI Escape */
                case '0':
                    if (i+2 < len-1 && yytext[i+1] == '3' && yytext[i+2] == '3') {
                        str[j++] = '\033';
                        i += 2;
                    } else {
                        str[j++] = '0';
                    }
                    break;
                case 'x':
                    if (i+2 < len-1 && yytext[i+1] == '1' && yytext[i+2] == 'b') {
                        str[j++] = '\033';
                        i += 2;
                    } else {
                        str[j++] = 'x';
                    }
                    break;
                default: str[j++] = yytext[i]; break;
            }
        } else {
            str[j++] = yytext[i];
        }
    }
    str[j] = '\0';
    yylval.string = str;
    return TOKEN_STRING;
}

 /* Chaînes multi-lignes */
\"\"\"([^\"\\]|\\.)*\"\"\"     {
    int len = strlen(yytext);
    char* str = malloc(len - 5);
    int i, j = 0;
    for (i = 3; i < len - 3; i++) {
        if (yytext[i] == '\\' && i+1 < len-3) {
            i++;
            switch (yytext[i]) {
                case 'n': str[j++] = '\n'; break;
                case 't': str[j++] = '\t'; break;
                case 'r': str[j++] = '\r'; break;
                case '\\': str[j++] = '\\'; break;
                case '"': str[j++] = '"'; break;
                /* Support ANSI Escape */
                case '0':
                    if (i+2 < len-3 && yytext[i+1] == '3' && yytext[i+2] == '3') {
                        str[j++] = '\033';
                        i += 2;
                    } else {
                        str[j++] = '0';
                    }
                    break;
                case 'x':
                    if (i+2 < len-3 && yytext[i+1] == '1' && yytext[i+2] == 'b') {
                        str[j++] = '\033';
                        i += 2;
                    } else {
                        str[j++] = 'x';
                    }
                    break;
                default: str[j++] = yytext[i]; break;
            }
        } else {
            str[j++] = yytext[i];
        }
    }
    str[j] = '\0';
    yylval.string = str;
    return TOKEN_STRING;
}

\'\'\'([^'\\]|\\.)*\'\'\'     {
    int len = strlen(yytext);
    char* str = malloc(len - 5);
    int i, j = 0;
    for (i = 3; i < len - 3; i++) {
        if (yytext[i] == '\\' && i+1 < len-3) {
            i++;
            switch (yytext[i]) {
                case 'n': str[j++] = '\n'; break;
                case 't': str[j++] = '\t'; break;
                case 'r': str[j++] = '\r'; break;
                case '\\': str[j++] = '\\'; break;
                case '\'': str[j++] = '\''; break;
                /* Support ANSI Escape */
                case '0':
                    if (i+2 < len-3 && yytext[i+1] == '3' && yytext[i+2] == '3') {
                        str[j++] = '\033';
                        i += 2;
                    } else {
                        str[j++] = '0';
                    }
                    break;
                case 'x':
                    if (i+2 < len-3 && yytext[i+1] == '1' && yytext[i+2] == 'b') {
                        str[j++] = '\033';
                        i += 2;
                    } else {
                        str[j++] = 'x';
                    }
                    break;
                default: str[j++] = yytext[i]; break;
            }
        } else {
            str[j++] = yytext[i];
        }
    }
    str[j] = '\0';
    yylval.string = str;
    return TOKEN_STRING;
}

 /* ============================================ */
 /*              OPÉRATEURS                      */
 /* ============================================ */

"+"                     { return TOKEN_PLUS; }
"-"                     { return TOKEN_MINUS; }
"*"                     { return TOKEN_MULTIPLY; }
"/"                     { return TOKEN_DIVIDE; }
"%"                     { return TOKEN_MODULO; }
"="                     { return TOKEN_ASSIGN; }
"+="                    { return TOKEN_PLUS_ASSIGN; }
"-="                    { return TOKEN_MINUS_ASSIGN; }
"*="                    { return TOKEN_MULTIPLY_ASSIGN; }
"/="                    { return TOKEN_DIVIDE_ASSIGN; }
"%="                    { return TOKEN_MODULO_ASSIGN; }
"=="                    { return TOKEN_EQ; }
"!="                    { return TOKEN_NEQ; }
"<"                     { return TOKEN_LT; }
"<="                    { return TOKEN_LTE; }
">"                     { return TOKEN_GT; }
">="                    { return TOKEN_GTE; }
"&&"                    { return TOKEN_AND; }
"||"                    { return TOKEN_OR; }
"!"                     { return TOKEN_NOT; }
"&"                     { return TOKEN_AMP; }
"|"                     { return TOKEN_PIPE; }
"^"                     { return TOKEN_XOR; }
"<<"                    { return TOKEN_LSHIFT; }
">>"                    { return TOKEN_RSHIFT; }
"::"                    { return TOKEN_DOUBLE_COLON; }
"."                     { return TOKEN_DOT; }
":"                     { return TOKEN_COLON; }
";"                     { return TOKEN_SEMICOLON; }
","                     { return TOKEN_COMMA; }
"->"                    { return TOKEN_ARROW; }
"=>"                    { return TOKEN_FAT_ARROW; }
"|>"                    { return TOKEN_PIPE_FORWARD; }
"?"                     { return TOKEN_OPTIONAL; }
"??"                    { return TOKEN_COALESCE; }
".."                    { return TOKEN_RANGE; }
"..="                   { return TOKEN_RANGE_INC; }

 /* ============================================ */
 /*              DÉLIMITEURS                     */
 /* ============================================ */

"("                     { return TOKEN_LPAREN; }
")"                     { return TOKEN_RPAREN; }
"{"                     { return TOKEN_LBRACE; }
"}"                     { return TOKEN_RBRACE; }
"["                     { return TOKEN_LBRACKET; }
"]"                     { return TOKEN_RBRACKET; }

 /* ============================================ */
 /*              COMMENTAIRES                    */
 /* ============================================ */

"//".*                  { /* Ignorer */ }
"/*"([^*]|\*+[^*/])*\*+"/" { /* Ignorer */ }

 /* ============================================ */
 /*              ESPACES                         */
 /* ============================================ */

[ \t\r\n]+              { /* Ignorer */ }

 /* ============================================ */
 /*              CARACTÈRE INVALIDE              */
 /* ============================================ */

.                       { 
    fprintf(stderr, "Error at line %d: Invalid character '%c' (ASCII %d)\n", 
            yylineno, yytext[0], yytext[0]);
    yyerror("Invalid character"); 
}

%%

/* ============================================ */
/*              FONCTIONS                       */
/* ============================================ */

void cleanup_scanner(void) {
    /* Rien à faire pour l'instant */
}
