#ifndef INTERPRETER_H
#define INTERPRETER_H

#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdarg.h>
#include <dlfcn.h>
#include <ffi.h>
#include "../ffi/cgoscript.h"
#include "../ast/ast.h"
#include <setjmp.h>

typedef struct NnlContext NnlContext;

typedef struct Value {
    int type;
    union {
        void* ptr_val;
        long long int_val;
        double float_val;
        char* string_val;
        int bool_val;
        struct {
            struct ASTNode* node;
            struct Environment* closure;
        } func_val;
        struct {
            struct {
                struct Value* key;
                struct Value* value;
            }* entries;
            int count;
            int capacity;
        } dict_val;
struct {
    ASTNode* node;
    struct Environment* closure;
} lambda_val;

struct {
    ASTNodeList* elements;
    int count;
} array_val;
        struct {
            void* func_ptr;
            ffi_cif cif;
            ffi_type** arg_types;
            unsigned char* arg_is_callback;
            ffi_type* ret_type;
            int ret_is_string;
            int arg_count;
            char* name;
            struct Environment* module_context;
        } cfunc_val;
        struct {
            char* struct_name;
            struct {
                char* name;
                struct Value* value;
            }* fields;
            int field_count;
        } struct_val;
    };
} Value;
typedef struct Environment {
    struct Environment* parent;
    struct GsCallbackHandle* native_callbacks;
    struct {
        char* name;
        Value value;
    }* vars;
    int var_count;
    int var_capacity;
} Environment;

typedef struct GsCallbackHandle {
    Value callback;
    Environment* owner;
    struct GsCallbackHandle* next;
} GsCallbackHandle;

typedef struct InterpreterSession InterpreterSession;

// Structure pour un module chargé
#define VALUE_TYPE_DICT 10
#define VALUE_TYPE_POINTER 13

// Type de module
typedef enum {
    MODULE_TYPE_FILE,
    MODULE_TYPE_PACKAGE,
    MODULE_TYPE_NATIVE
} ModuleType;

// Structure pour un module chargé
typedef struct LoadedModule {
    char* module_path;      // Chemin absolu (fichier ou dossier)
    char* module_name;      // Nom complet du module (ex: "time.ft")
    char* alias;            // Alias d'import (optionnel)
    Environment* env;       // Environnement propre au module
    
    ModuleType type;        // FILE ou PACKAGE
    struct LoadedModule* parent; // Package parent (si sous-module)
    ASTNode* ast;           // AST retained by the module registry
    void* native_handle;    // Handle de la bibliothèque d'extension C
    
    struct {
        struct LoadedModule** list;
        int count;
        int capacity;
    } submodules;           // Pour un PACKAGE, liste des sous-modules chargés
    
    int status;             // 0: unloaded, 1: loading, 2: loaded, -1: error
    int ref_count;          // Nombre de références
    
    struct {
        char** allowed_names;  // Noms autorisés (only)
        int allowed_count;
        int allowed_capacity;
        int timeout_ms;        // Timeout en ms
        int sandbox;           // 1 = sandboxé
        int allow_ffi;         // 1 = FFI autorisé
    } constraints;
} LoadedModule;


// Table globale des modules
typedef struct ModuleRegistry {
    LoadedModule** modules;
    int count;
    int capacity;
} ModuleRegistry;

// Types de valeurs pour les promesses
#define VALUE_TYPE_PROMISE 11
#define VALUE_TYPE_FUTURE 12

// Structure pour une promesse
typedef struct Promise {
    int state;           // 0: pending, 1: resolved, 2: rejected
    Value result;
    struct Promise* next;
    char* command;       // Commande shell exécutée
    int pid;             // PID du processus
    int pipe_fd;         // Pipe pour lire la sortie
    ASTNode* function_node;
    Environment* closure;
    Value* args;
    int arg_count;
} Promise;

// Structure pour le contexte d'exécution async
typedef struct AsyncContext {
    struct Promise* pending_promises;
    int promise_count;
    struct Environment* env;
    struct AsyncContext* next;
} AsyncContext;

// Structure pour Future
typedef struct Future {
    Promise* promise;
    int is_ready;
    Value* callback;
} Future;

// Fonctions async
Promise* create_promise(char* command);
Promise* run_async_command(char* command);
int poll_promise(Promise* p);
Value await_promise(Promise* p, Environment* env);
void run_event_loop(AsyncContext* ctx);

// Fonctions pour les appels système asynchrones
Value async_curl(char* url, Environment* env);
Value async_wget(char* url, char* output, Environment* env);
Value async_tar(char* flags, char* archive, Environment* env);
Value async_git(char* command, Environment* env);

// MODULE
ModuleRegistry* init_module_registry(void);
void register_module(ModuleRegistry* reg, LoadedModule* mod);
LoadedModule* find_module(ModuleRegistry* reg, char* path);
void free_module_registry(ModuleRegistry* reg);
char* resolve_module_path(char* current_file, char* import_path);
LoadedModule* load_module(ModuleRegistry* reg, Environment* parent_env,
                          char* current_file, char* import_path, 
                          char* alias, ASTNode* constraints);
ASTNode* create_constraints_node(char* constraint_type, ASTNodeList* list);
ASTNode* create_timeout_constraint(int timeout_ms);
ASTNode* merge_constraints(ASTNode* a, ASTNode* b);
void process_constraints(LoadedModule* module, ASTNode* constraints);
int is_name_allowed(LoadedModule* module, char* name);
int is_ffi_allowed(LoadedModule* module);
// Fonctions de gestion des modules
ModuleRegistry* init_module_registry();
void register_native_c_functions(Environment* env);
void register_module(ModuleRegistry* reg, LoadedModule* mod);
LoadedModule* find_module(ModuleRegistry* reg, char* path);
void free_module_registry(ModuleRegistry* reg);
// Fonctions d'environnement
Environment* create_env(Environment* parent);
void free_env(Environment* env);
void env_set(Environment* env, char* name, Value value);
Value* env_get(Environment* env, char* name);


// Fonctions FFI
ffi_type* get_ffi_type(char* type_name);
void register_c_function(Environment* env, char* name, void* func_ptr, char* ret_type, int arg_count, ...);
int register_c_function_signature(Environment* env, const char* name, void* func_ptr,
                                  const char* ret_type, int arg_count,
                                  const char* const* arg_types);
void* load_c_library(char* path);
void call_c_function(Value* cfunc, Value* args, int arg_count, Value* result);
Value call_c_function_ffi(Value* cfunc, Value* args, int arg_count);
void* retain_goscript_callback(Environment* env, Value callback);
int invoke_goscript_callback(void* module_context, void* callback);

// Fonctions réseau + DB natives (interpreter_net.c)
void register_net_functions(Environment* env);
void register_gpm_functions(Environment* env);

// Fonctions d'affichage
void print_value(Value val, int newline);

// Fonctions d'évaluation
void init_interpreter(void); 
int evaluate_statement(ASTNode* node, Environment* env, char* current_file);
void interpret_program(ASTNode* program);
InterpreterSession* interpreter_session_create(void);
int interpreter_session_execute(InterpreterSession* session, ASTNode* program, char* current_file);
int interpreter_session_reset(InterpreterSession* session);
void interpreter_session_destroy(InterpreterSession* session);
void free_impl_table(void);

#endif
