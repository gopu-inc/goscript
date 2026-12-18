#include <unistd.h>
#include <stdlib.h>
#include <sys/types.h>
#include <sys/stat.h>
#include <fcntl.h>
#include "interpreter.h"
#include <dlfcn.h>
#include <ffi.h>
#include "../tensor.h"
#include "../nn.h"





extern void register_native_c_functions(Environment* env);
extern Value evaluate_expr(ASTNode* node, Environment* env);
extern int evaluate_statement(ASTNode* node, Environment* env, char* current_file);
extern int goscript_argc;
extern char** goscript_argv;
extern char* goscript_current_file;
/* static char* current_source_file = NULL; */
// ======================== GESTION DES IMPLÉMENTATIONS ====================

typedef struct {
    char* struct_name;
    ASTNode* impl_node;
    Environment* closure;
} ImplEntry;

static ImplEntry* impl_table = NULL;
static int impl_count = 0;

static ASTNode* resolve_array_element_node(ASTNode* access, Environment* env) {
    if (!access || access->type != NODE_ARRAY_ACCESS) return NULL;
    ASTNode* base = access->array_access.array;
    Value idx = evaluate_expr(access->array_access.index, env);
    if (idx.type != 0) return NULL;
    if (base && base->type == NODE_ARRAY_ACCESS) {
        ASTNode* parent = resolve_array_element_node(base, env);
        if (!parent || parent->type != NODE_ARRAY) return NULL;
        if (idx.int_val < 0 || idx.int_val >= parent->array.elements->count) return NULL;
        return parent->array.elements->nodes[idx.int_val];
    }
    Value container = evaluate_expr(base, env);
    if (container.type != 8 || idx.int_val < 0 || idx.int_val >= container.array_val.count) return NULL;
    return container.array_val.elements->nodes[idx.int_val];
}

static int set_array_element_node(ASTNode* element, Value right_val) {
    if (!element) return 0;
    if (right_val.type == 2) {
        element->type = NODE_STRING;
        free(element->string_val.value);
        element->string_val.value = right_val.string_val ? strdup(right_val.string_val) : strdup("");
    } else if (right_val.type == 3) {
        element->type = NODE_BOOL;
        element->bool_val.value = right_val.bool_val;
    } else if (right_val.type == 1) {
        element->type = NODE_FLOAT;
        element->float_val.value = right_val.float_val;
    } else {
        element->type = NODE_NUMBER;
        element->number.value = right_val.int_val;
    }
    return 1;
}
static int impl_capacity = 0;

/* Valeur de retour de la dernière instruction `ret` rencontrée.
 * Stockée ici pour permettre la propagation depuis des blocs imbriqués
 * (ret à l'intérieur d'un if, while, for…). */
static Value g_return_value;

static ASTNode* freeze_array_element(ASTNode* expression, Environment* env) {
    Value value = evaluate_expr(expression, env);
    switch (value.type) {
        case 0:
            return create_number_node(value.int_val);
        case 1:
            return create_float_node(value.float_val);
        case 2:
            return create_string_node(value.string_val ? value.string_val : "");
        case 3:
            return create_bool_node(value.bool_val);
        case 8: {
            ASTNodeList* elements = create_node_list();
            if (value.array_val.elements) {
                for (int i = 0; i < value.array_val.elements->count; i++) {
                    add_to_node_list(elements, freeze_array_element(value.array_val.elements->nodes[i], env));
                }
            }
            return create_array_node(elements);
        }
        default:
            return expression;
    }
}

static Value concatenate_arrays(Value left, Value right, Environment* env) {
    Value result = {0};
    result.type = 8;
    result.array_val.elements = create_node_list();
    result.array_val.count = 0;

    if (left.array_val.elements) {
        for (int i = 0; i < left.array_val.elements->count; i++) {
            add_to_node_list(result.array_val.elements,
                             freeze_array_element(left.array_val.elements->nodes[i], env));
        }
    }
    if (right.array_val.elements) {
        for (int i = 0; i < right.array_val.elements->count; i++) {
            add_to_node_list(result.array_val.elements,
                             freeze_array_element(right.array_val.elements->nodes[i], env));
        }
    }
    result.array_val.count = result.array_val.elements->count;
    return result;
}

typedef struct NnlContext {
    char* label;
    jmp_buf env;
    Value return_value;
    struct NnlContext* next;
} NnlContext;

// Pile de contextes
static NnlContext* nnl_stack = NULL;

typedef struct { int kind; void* ptr; } GoscriptMLHandle;
static GoscriptMLHandle ml_handles[1024];
static int ml_store(int kind, void* ptr) { if(!ptr)return 0;for(int i=1;i<1024;i++) if(!ml_handles[i].ptr){ml_handles[i].kind=kind;ml_handles[i].ptr=ptr;return i;} return 0; }
static GsTensor* ml_tensor(int id){return id>0&&id<1024&&ml_handles[id].kind==1?(GsTensor*)ml_handles[id].ptr:NULL;}
static GsDense* ml_model(int id){return id>0&&id<1024&&ml_handles[id].kind==2?(GsDense*)ml_handles[id].ptr:NULL;}
static int ml_tensor_zeros(int r,int c){GsTensor*t=gs_tensor_zeros(2,(int64_t[]){r,c},GS_FLOAT32);return ml_store(1,t);}
static int ml_tensor_rand(int r,int c){GsTensor*t=gs_tensor_rand(2,(int64_t[]){r,c},GS_FLOAT32);return ml_store(1,t);}
static int ml_tensor_set(int id,int r,int c,double v){GsTensor*t=ml_tensor(id);if(!t||r<0||c<0||r>=t->shape[0]||c>=t->shape[1])return 0;gs_tensor_set_f64(t,(int64_t[]){r,c},v);return 1;}
static double ml_tensor_get(int id,int r,int c){GsTensor*t=ml_tensor(id);return t?gs_tensor_get_f64(t,(int64_t[]){r,c}):0;}
static int ml_tensor_binary(int a,int b,int op){GsTensor*x=ml_tensor(a),*y=ml_tensor(b);GsTensor*z=op==0?gs_tensor_add(x,y):op==1?gs_tensor_mul(x,y):gs_tensor_matmul(x,y);return ml_store(1,z);}
static int ml_tensor_add(int a,int b){return ml_tensor_binary(a,b,0);}
static int ml_tensor_mul(int a,int b){return ml_tensor_binary(a,b,1);}
static int ml_tensor_matmul(int a,int b){return ml_tensor_binary(a,b,2);}
static int ml_tensor_relu(int id){return ml_store(1,gs_tensor_relu(ml_tensor(id)));}
static int ml_tensor_sigmoid(int id){return ml_store(1,gs_tensor_sigmoid(ml_tensor(id)));}
static int ml_tensor_require_grad(int id){GsTensor*t=ml_tensor(id);if(!t)return 0;t->requires_grad=1;return 1;}
static int ml_tensor_backward(int id){GsTensor*t=ml_tensor(id);if(!t)return 0;gs_tensor_backward(t);return gs_tensor_last_error()[0]?0:1;}
static int ml_tensor_grad(int id){GsTensor*t=ml_tensor(id);if(!t||!t->grad)return 0;gs_tensor_retain(t->grad);return ml_store(1,t->grad);}
static int ml_release(int id){if(id<=0||id>=1024||!ml_handles[id].ptr)return 0;if(ml_handles[id].kind==1)gs_tensor_release(ml_handles[id].ptr);else if(ml_handles[id].kind==2){gs_dense_free(ml_handles[id].ptr);free(ml_handles[id].ptr);}ml_handles[id].ptr=NULL;ml_handles[id].kind=0;return 1;}
static int ml_tensor_save(int id,const char*path){return gs_tensor_save(ml_tensor(id),path);}
static int ml_model_create(int in,int out){GsDense*m=calloc(1,sizeof(*m));if(!m||!gs_dense_init(m,in,out)){free(m);return 0;}return ml_store(2,m);}
static int ml_model_forward(int id,int x){GsDense*m=ml_model(id);return ml_store(1,m?gs_dense_forward(m,ml_tensor(x),GS_ACT_LINEAR):NULL);}
static int ml_model_forward_activation(int id,int x,int activation){GsDense*m=ml_model(id);if(activation<0||activation>3)return 0;return ml_store(1,m?gs_dense_forward(m,ml_tensor(x),(GsActivation)activation):NULL);}
static double ml_model_train_file(int id,const char*path,int in,int out,int epochs,double lr){GsDense*m=ml_model(id);GsDataset*d=gs_dataset_load_numeric(path,in,out);if(!m||!d)return -1;double loss=gs_train_dense_dataset(m,d,epochs,lr);gs_dataset_free(d);return loss;}
static double ml_model_train_text(int id,const char*text,int in,int out,int epochs,double lr){if(!text)return -1;char path[]="/tmp/goscript-ml-XXXXXX";int fd=mkstemp(path);if(fd<0)return -1;FILE*f=fdopen(fd,"w");if(!f){close(fd);unlink(path);return -1;}size_t n=strlen(text);int ok=fwrite(text,1,n,f)==n&&fflush(f)==0;fclose(f);double value=ok?ml_model_train_file(id,path,in,out,epochs,lr):-1;unlink(path);return value;}
static int ml_model_save(int id,const char*path){GsDense*m=ml_model(id);return m?gs_dense_save_model(m,path):0;}
#include <sys/types.h>
#include <sys/wait.h>
#include <unistd.h>
#include <fcntl.h>
#include <ctype.h>

typedef struct {
    Value error;
    int is_thrown;
    jmp_buf env;
} ExceptionContext;

static ExceptionContext* current_exception = NULL;

/* Erreur d'exécution : levée comme exception (attrapable par try/catch),
 * ou message + exit(1) si aucun try n'est actif. */
static void runtime_throw(const char* msg) {
    if (current_exception) {
        current_exception->is_thrown = 1;
        current_exception->error = (Value){.type = 2, .string_val = strdup(msg)};
        longjmp(current_exception->env, 1);
    }
    fprintf(stderr, "Runtime error: %s\n", msg);
    exit(1);
}

// Créer une promesse pour une commande shell
Promise* create_promise(char* command) {
    Promise* p = calloc(1, sizeof(Promise));
    if (!p) return NULL;
    p->state = 0;  // pending
    p->command = command ? strdup(command) : NULL;
    p->pid = -1;
    p->pipe_fd = -1;
    return p;
}

// Exécuter une commande en arrière-plan
Promise* run_async_command(char* command) {
    Promise* p = create_promise(command);
    
    int pipefd[2];
    if (pipe(pipefd) == -1) {
        p->state = 2;  // rejected
        return p;
    }
    
    pid_t pid = fork();
    
    if (pid == 0) {
        // Processus enfant
        close(pipefd[0]);
        dup2(pipefd[1], STDOUT_FILENO);
        dup2(pipefd[1], STDERR_FILENO);
        close(pipefd[1]);
        
        execl("/bin/sh", "sh", "-c", command, NULL);
        exit(1);
    } else if (pid > 0) {
        // Processus parent
        close(pipefd[1]);
        p->pid = pid;
        p->pipe_fd = pipefd[0];
        
        // Mettre le pipe en mode non-bloquant
        int flags = fcntl(pipefd[0], F_GETFL, 0);
        fcntl(pipefd[0], F_SETFL, flags | O_NONBLOCK);
    } else {
        p->state = 2;  // rejected
    }
    
    return p;
}




// Structure pour await qui préserve stdin
Value builtin_await(Value* args, int arg_count) {
    Value result = {0};
    result.type = 2;
    
    if (arg_count < 1) {
        result.string_val = strdup("");
        return result;
    }
    
    // Si c'est une promesse
    if (args[0].type == VALUE_TYPE_PROMISE) {
        Promise* p = args[0].ptr_val;
        result = await_promise(p, NULL);
        return result;
    }
    
    // Si c'est une commande string
    if (args[0].type == 2 && args[0].string_val) {
        char* cmd = args[0].string_val;
        
        // Utiliser un template modifiable
        char temp_out[] = "/tmp/goscript_await_XXXXXX";
        int fd = mkstemp(temp_out);
        if (fd == -1) {
            perror("mkstemp");
            result.string_val = strdup("");
            return result;
        }
        close(fd);  // On ferme le fd car on va rouvrir avec fopen
        
        // Créer la commande complète avec redirection
        char* full_cmd = malloc(strlen(cmd) + strlen(temp_out) + 20);
        if (!full_cmd) {
            unlink(temp_out);
            result.string_val = strdup("");
            return result;
        }
        sprintf(full_cmd, "(%s) > %s 2>&1", cmd, temp_out);
        
        // Exécuter avec system()
        int ret = system(full_cmd);
        free(full_cmd);
        
        // Lire le résultat
        FILE* f = fopen(temp_out, "r");
        if (f) {
            fseek(f, 0, SEEK_END);
            long size = ftell(f);
            fseek(f, 0, SEEK_SET);
            
            char* output = malloc(size + 1);
            if (output) {
                size_t read_size = fread(output, 1, size, f);
                output[read_size] = '\0';
                
                // Enlever le \n final si présent
                if (read_size > 0 && output[read_size-1] == '\n') {
                    output[read_size-1] = '\0';
                }
                result.string_val = output;
            } else {
                result.string_val = strdup("");
            }
            fclose(f);
        } else {
            result.string_val = strdup("");
        }
        
        unlink(temp_out);
        return result;
    }
    
    result.string_val = strdup("");
    return result;
}
// Vérifier si une promesse est résolue
int poll_promise(Promise* p) {
    if (p->state != 0) return 1;
    
    int status;
    pid_t result = waitpid(p->pid, &status, WNOHANG);
    
    if (result == p->pid) {
        // Lire la sortie
        char buffer[4096];
        ssize_t n = read(p->pipe_fd, buffer, sizeof(buffer) - 1);
        
        if (n > 0) {
            buffer[n] = '\0';
            p->result.type = 2;  // string
            p->result.string_val = strdup(buffer);
        } else {
            p->result.type = 0;  // int
            p->result.int_val = WEXITSTATUS(status);
        }
        
        close(p->pipe_fd);
        p->state = 1;  // resolved
        return 1;
    }
    
    return 0;
}

static Value execute_async_function(Promise* promise) {
    Value result = {0};
    ASTNode* function = promise->function_node;
    Environment* function_env = create_env(promise->closure);
    g_return_value = (Value){0};

    if (function->function.params) {
        int count = function->function.params->count;
        for (int i = 0; i < count && i < promise->arg_count; i++) {
            ASTNode* param = function->function.params->nodes[i];
            env_set(function_env, param->identifier.name, promise->args[i]);
        }
    }

    promise->state = 1;
    for (int i = 0; i < function->function.body->count; i++) {
        ASTNode* stmt = function->function.body->nodes[i];
        if (stmt->type == NODE_RETURN) {
            result = evaluate_expr(stmt->return_stmt.value, function_env);
            break;
        }
        if (evaluate_statement(stmt, function_env, NULL) == 1) {
            result = g_return_value;
            break;
        }
    }
    free(function_env);
    promise->result = result;
    return result;
}

// Attendre une promesse
Value await_promise(Promise* p, Environment* env) {
    (void)env;
    if (!p) return (Value){0};
    if (p->function_node) {
        if (p->state == 0) return execute_async_function(p);
        return p->result;
    }
    // Boucle d'attente non-bloquante
    while (p->state == 0) {
        poll_promise(p);
        usleep(1000000000);  // 1000ms
    }
    
    return p->result;
}

// Boucle d'événements
void run_event_loop(AsyncContext* ctx) {
    int pending = 1;
    
    while (pending) {
        pending = 0;
        
        for (Promise* p = ctx->pending_promises; p; p = p->next) {
            if (p->state == 0) {
                poll_promise(p);
                pending = 1;
            }
        }
        
        if (pending) {
            usleep(1000000);  // 1200ms
        }
    }
}


// ==================== FONCTIONS UTILITAIRES ====================

int values_equal(Value a, Value b) {
    if (a.type != b.type) return 0;
    
    switch (a.type) {
        case 0: return a.int_val == b.int_val;
        case 1: return a.float_val == b.float_val;
        case 2: 
            if (!a.string_val && !b.string_val) return 1;
            if (!a.string_val || !b.string_val) return 0;
            return strcmp(a.string_val, b.string_val) == 0;
        case 3: return a.bool_val == b.bool_val;
        default: return 0;
    }
}

// Fonction pour chercher un contexte
static NnlContext* find_nnl_context(char* label) {
    NnlContext* ctx = nnl_stack;
    while (ctx) {
        if (strcmp(ctx->label, label) == 0) {
            return ctx;
        }
        ctx = ctx->next;
    }
    return NULL;
}

// Dans interpreter_eval.c

Value async_curl(char* url, Environment* env) {
    char command[1024];
    snprintf(command, sizeof(command), "curl -s '%s'", url);
    Promise* p = run_async_command(command);
    
    Value result;
    result.type = VALUE_TYPE_PROMISE;
    result.ptr_val = p;
    return result;
}

Value async_wget(char* url, char* output, Environment* env) {
    char command[1024];
    if (output) {
        snprintf(command, sizeof(command), "wget -q -O '%s' '%s'", output, url);
    } else {
        snprintf(command, sizeof(command), "wget -q '%s'", url);
    }
    Promise* p = run_async_command(command);
    
    Value result;
    result.type = VALUE_TYPE_PROMISE;
    result.ptr_val = p;
    return result;
}

Value async_tar(char* flags, char* archive, Environment* env) {
    char command[1024];
    snprintf(command, sizeof(command), "tar %s '%s'", flags, archive);
    Promise* p = run_async_command(command);
    
    Value result;
    result.type = VALUE_TYPE_PROMISE;
    result.ptr_val = p;
    return result;
}

// Enregistrer une implémentation
void register_impl(char* struct_name, ASTNode* impl_node, Environment* closure) {
    if (impl_count >= impl_capacity) {
        impl_capacity = impl_capacity == 0 ? 10 : impl_capacity * 2;
        impl_table = realloc(impl_table, impl_capacity * sizeof(ImplEntry));
    }
    impl_table[impl_count].struct_name = strdup(struct_name);
    impl_table[impl_count].impl_node = impl_node;
    impl_table[impl_count].closure = closure;
    impl_count++;
}
void dump_module_env(LoadedModule* mod) {
    if (!mod || !mod->env) return;
    printf("--- Symboles dans le module [%s] ---\n", mod->module_name);
    for (int i = 0; i < mod->env->var_count; i++) {
        printf("  [%d] %s (Type: %d)\n", i, mod->env->vars[i].name, mod->env->vars[i].value.type);
    }
    printf("-----------------------------------\n");
}

// Trouver une implémentation par nom de structure
ASTNode* find_impl(const char* struct_name) {
    for (int i = 0; i < impl_count; i++) {
        if (strcmp(impl_table[i].struct_name, struct_name) == 0) {
            return impl_table[i].impl_node;
        }
    }
    return NULL;
}

static Environment* find_impl_closure(const char* struct_name) {
    for (int i = 0; i < impl_count; i++) {
        if (strcmp(impl_table[i].struct_name, struct_name) == 0) {
            return impl_table[i].closure;
        }
    }
    return NULL;
}

static ModuleRegistry* module_registry = NULL;

ModuleRegistry* get_module_registry(void) {
    if (!module_registry) {
        module_registry = init_module_registry();
    }
    return module_registry;
}

// Handle global pour la libc (ouvert une seule fois)
extern ASTNode* program_root;
static void* libc_handle = NULL;
static int libc_initialized = 0;

// Initialiser le handle de la libc
void init_libc() {
    if (!libc_initialized) {
        // Sur Alpine Linux, la libc est musl
        libc_handle = dlopen("libc.musl-x86.so.1", RTLD_LAZY);
        if (!libc_handle) {
            // Essayer avec le nom standard
            libc_handle = dlopen("libc.so.6", RTLD_LAZY);
        }
        if (!libc_handle) {
            // Essayer avec NULL pour le programme courant
            libc_handle = dlopen("libc*", RTLD_LAZY);
        }
        if (!libc_handle) {
            // Essayer avec NULL pour le programme courant
            libc_handle = dlopen(NULL, RTLD_LAZY);
        }
        libc_initialized = 1;
    }
}

// Fonction pour appeler puts
Value call_puts(Value* args, int arg_count) {
    Value result = {0};
    if (arg_count > 0 && args[0].type == 2) {
        printf("%s\n", args[0].string_val);
    }
    return result;
}

// Fonction pour appeler putchar
Value call_putchar(Value* args, int arg_count) {
    Value result = {0};
    if (arg_count > 0 && args[0].type == 0) {
        putchar(args[0].int_val);
        result.int_val = args[0].int_val;
    }
    return result;
}

void print_value(Value val, int newline) {
    switch (val.type) {
        case 0: printf("%lld", val.int_val); break;
        case 1: printf("%f", val.float_val); break;
        case 2: printf("%s", val.string_val); break;
        case 3: printf("%s", val.bool_val ? "true" : "false"); break;
        case VALUE_TYPE_POINTER: printf("<native pointer>"); break;
        case 8: {
            // Tableau
            printf("[");
            for (int i = 0; i < val.array_val.count; i++) {
                if (i > 0) printf(", ");
                Value elem = evaluate_expr(val.array_val.elements->nodes[i], NULL);
                print_value(elem, 0);
            }
            printf("]");
            break;
        }
        case 9: printf("<lambda>"); break;
        case 10: {
            // Dictionnaire
            printf("{");
            for (int i = 0; i < val.dict_val.count; i++) {
                if (i > 0) printf(", ");
                print_value(*(val.dict_val.entries[i].key), 0);
                printf(": ");
                print_value(*(val.dict_val.entries[i].value), 0);
            }
            printf("}");
            break;
        }
        default: printf("unknown(%d)", val.type);
    }
    if (newline) printf("\n");
}

void register_native_c_functions(Environment* env) {
    init_libc();

    gs_tensor_init(GS_TENSOR_BACKEND_NAIVE);
    register_c_function(env, "tensor_zeros", (void*)ml_tensor_zeros, "int", 2, "int", "int");
    register_c_function(env, "tensor_rand", (void*)ml_tensor_rand, "int", 2, "int", "int");
    register_c_function(env, "tensor_set", (void*)ml_tensor_set, "int", 4, "int", "int", "int", "double");
    register_c_function(env, "tensor_get", (void*)ml_tensor_get, "double", 3, "int", "int", "int");
    register_c_function(env, "tensor_add", (void*)ml_tensor_add, "int", 2, "int", "int");
    register_c_function(env, "tensor_mul", (void*)ml_tensor_mul, "int", 2, "int", "int");
    register_c_function(env, "tensor_matmul", (void*)ml_tensor_matmul, "int", 2, "int", "int");
    register_c_function(env, "tensor_relu", (void*)ml_tensor_relu, "int", 1, "int");
    register_c_function(env, "tensor_sigmoid", (void*)ml_tensor_sigmoid, "int", 1, "int");
    register_c_function(env, "tensor_require_grad", (void*)ml_tensor_require_grad, "int", 1, "int");
    register_c_function(env, "tensor_backward", (void*)ml_tensor_backward, "int", 1, "int");
    register_c_function(env, "tensor_grad", (void*)ml_tensor_grad, "int", 1, "int");
    register_c_function(env, "tensor_release", (void*)ml_release, "int", 1, "int");
    register_c_function(env, "tensor_save", (void*)ml_tensor_save, "int", 2, "int", "string");
    register_c_function(env, "model_create", (void*)ml_model_create, "int", 2, "int", "int");
    register_c_function(env, "model_forward", (void*)ml_model_forward, "int", 2, "int", "int");
    register_c_function(env, "model_forward_activation", (void*)ml_model_forward_activation, "int", 3, "int", "int", "int");
    register_c_function(env, "model_train_file", (void*)ml_model_train_file, "double", 6, "int", "string", "int", "int", "int", "double");
    register_c_function(env, "model_train_text", (void*)ml_model_train_text, "double", 6, "int", "string", "int", "int", "int", "double");
    register_c_function(env, "model_save_native", (void*)ml_model_save, "int", 2, "int", "string");
    
    if (!libc_handle) {
        fprintf(stderr, "Warning: libc handle not available\n");
        return;
    }
    
    // ============================================
    // STRING FUNCTIONS (string.h)
    // ============================================
    
    void* strlen_ptr = dlsym(libc_handle, "strlen");
    if (strlen_ptr) register_c_function(env, "strlen_c", strlen_ptr, "int", 1, "string");
    
    void* strcmp_ptr = dlsym(libc_handle, "strcmp");
    if (strcmp_ptr) register_c_function(env, "strcmp_c", strcmp_ptr, "int", 2, "string", "string");
    
    void* strncmp_ptr = dlsym(libc_handle, "strncmp");
    if (strncmp_ptr) register_c_function(env, "strncmp_c", strncmp_ptr, "int", 3, "string", "string", "int");
    
    void* strcpy_ptr = dlsym(libc_handle, "strcpy");
    if (strcpy_ptr) register_c_function(env, "strcpy_c", strcpy_ptr, "string", 2, "string", "string");
    
    void* strncpy_ptr = dlsym(libc_handle, "strncpy");
    if (strncpy_ptr) register_c_function(env, "strncpy_c", strncpy_ptr, "string", 3, "string", "string", "int");
    
    void* strcat_ptr = dlsym(libc_handle, "strcat");
    if (strcat_ptr) register_c_function(env, "strcat_c", strcat_ptr, "string", 2, "string", "string");
    
    void* strncat_ptr = dlsym(libc_handle, "strncat");
    if (strncat_ptr) register_c_function(env, "strncat_c", strncat_ptr, "string", 3, "string", "string", "int");
    
    void* strchr_ptr = dlsym(libc_handle, "strchr");
    if (strchr_ptr) register_c_function(env, "strchr_c", strchr_ptr, "string", 2, "string", "int");
    
    void* strrchr_ptr = dlsym(libc_handle, "strrchr");
    if (strrchr_ptr) register_c_function(env, "strrchr_c", strrchr_ptr, "string", 2, "string", "int");
    
    void* strstr_ptr = dlsym(libc_handle, "strstr");
    if (strstr_ptr) register_c_function(env, "strstr_c", strstr_ptr, "string", 2, "string", "string");
    
    void* strtok_ptr = dlsym(libc_handle, "strtok");
    if (strtok_ptr) register_c_function(env, "strtok_c", strtok_ptr, "string", 2, "string", "string");
    
    void* strspn_ptr = dlsym(libc_handle, "strspn");
    if (strspn_ptr) register_c_function(env, "strspn_c", strspn_ptr, "int", 2, "string", "string");
    
    void* strcspn_ptr = dlsym(libc_handle, "strcspn");
    if (strcspn_ptr) register_c_function(env, "strcspn_c", strcspn_ptr, "int", 2, "string", "string");
    
    void* strpbrk_ptr = dlsym(libc_handle, "strpbrk");
    if (strpbrk_ptr) register_c_function(env, "strpbrk_c", strpbrk_ptr, "string", 2, "string", "string");
    
    void* strdup_ptr = dlsym(libc_handle, "strdup");
    if (strdup_ptr) register_c_function(env, "strdup_c", strdup_ptr, "string", 1, "string");
    
    // ============================================
    // MEMORY FUNCTIONS (string.h)
    // ============================================
    
    void* memcpy_ptr = dlsym(libc_handle, "memcpy");
    if (memcpy_ptr) register_c_function(env, "memcpy_c", memcpy_ptr, "int", 3, "int", "int", "int");
    
    void* memmove_ptr = dlsym(libc_handle, "memmove");
    if (memmove_ptr) register_c_function(env, "memmove_c", memmove_ptr, "int", 3, "int", "int", "int");
    
    void* memset_ptr = dlsym(libc_handle, "memset");
    if (memset_ptr) register_c_function(env, "memset_c", memset_ptr, "int", 3, "int", "int", "int");
    
    void* memcmp_ptr = dlsym(libc_handle, "memcmp");
    if (memcmp_ptr) register_c_function(env, "memcmp_c", memcmp_ptr, "int", 3, "int", "int", "int");
    
    void* memchr_ptr = dlsym(libc_handle, "memchr");
    if (memchr_ptr) register_c_function(env, "memchr_c", memchr_ptr, "int", 3, "int", "int", "int");
    
    // ============================================
    // STDIO FUNCTIONS (stdio.h)
    // ============================================
    
    void* fopen_ptr = dlsym(libc_handle, "fopen");
    if (fopen_ptr) register_c_function(env, "fopen_c", fopen_ptr, "int", 2, "string", "string");
    
    void* fclose_ptr = dlsym(libc_handle, "fclose");
    if (fclose_ptr) register_c_function(env, "fclose_c", fclose_ptr, "int", 1, "int");
    
    void* fread_ptr = dlsym(libc_handle, "fread");
    if (fread_ptr) register_c_function(env, "fread_c", fread_ptr, "int", 4, "int", "int", "int", "int");
    
    void* fwrite_ptr = dlsym(libc_handle, "fwrite");
    if (fwrite_ptr) register_c_function(env, "fwrite_c", fwrite_ptr, "int", 4, "int", "int", "int", "int");
    
    void* fseek_ptr = dlsym(libc_handle, "fseek");
    if (fseek_ptr) register_c_function(env, "fseek_c", fseek_ptr, "int", 3, "int", "int", "int");
    
    void* ftell_ptr = dlsym(libc_handle, "ftell");
    if (ftell_ptr) register_c_function(env, "ftell_c", ftell_ptr, "int", 1, "int");
    
    void* rewind_ptr = dlsym(libc_handle, "rewind");
    if (rewind_ptr) register_c_function(env, "rewind_c", rewind_ptr, "void", 1, "int");
    
    void* fgetc_ptr = dlsym(libc_handle, "fgetc");
    if (fgetc_ptr) register_c_function(env, "fgetc_c", fgetc_ptr, "int", 1, "int");
    
    void* fputc_ptr = dlsym(libc_handle, "fputc");
    if (fputc_ptr) register_c_function(env, "fputc_c", fputc_ptr, "int", 2, "int", "int");
    
    void* fgets_ptr = dlsym(libc_handle, "fgets");
    if (fgets_ptr) register_c_function(env, "fgets_c", fgets_ptr, "string", 3, "string", "int", "int");
    
    void* fputs_ptr = dlsym(libc_handle, "fputs");
    if (fputs_ptr) register_c_function(env, "fputs_c", fputs_ptr, "int", 2, "string", "int");
    
    void* fprintf_ptr = dlsym(libc_handle, "fprintf");
    if (fprintf_ptr) register_c_function(env, "fprintf_c", fprintf_ptr, "int", 2, "int", "string");
    
    void* printf_ptr = dlsym(libc_handle, "printf");
    if (printf_ptr) register_c_function(env, "printf_c", printf_ptr, "int", 1, "string");
    
    void* sprintf_ptr = dlsym(libc_handle, "sprintf");
    if (sprintf_ptr) register_c_function(env, "sprintf_c", sprintf_ptr, "int", 2, "string", "string");
    
    void* scanf_ptr = dlsym(libc_handle, "scanf");
    if (scanf_ptr) register_c_function(env, "scanf_c", scanf_ptr, "int", 1, "string");
    
    void* sscanf_ptr = dlsym(libc_handle, "sscanf");
    if (sscanf_ptr) register_c_function(env, "sscanf_c", sscanf_ptr, "int", 3, "string", "string", "int");
    
    void* remove_ptr = dlsym(libc_handle, "remove");
    if (remove_ptr) register_c_function(env, "remove_c", remove_ptr, "int", 1, "string");
    
    void* rename_ptr = dlsym(libc_handle, "rename");
    if (rename_ptr) register_c_function(env, "rename_c", rename_ptr, "int", 2, "string", "string");
    
    void* tmpfile_ptr = dlsym(libc_handle, "tmpfile");
    if (tmpfile_ptr) register_c_function(env, "tmpfile_c", tmpfile_ptr, "int", 0);
    
    void* tmpnam_ptr = dlsym(libc_handle, "tmpnam");
    if (tmpnam_ptr) register_c_function(env, "tmpnam_c", tmpnam_ptr, "string", 1, "string");
    
    // ============================================
    // STD LIB FUNCTIONS (stdlib.h)
    // ============================================
    
    void* atoi_ptr = dlsym(libc_handle, "atoi");
    if (atoi_ptr) register_c_function(env, "atoi_c", atoi_ptr, "int", 1, "string");
    
    void* atol_ptr = dlsym(libc_handle, "atol");
    if (atol_ptr) register_c_function(env, "atol_c", atol_ptr, "int", 1, "string");
    
    void* atoll_ptr = dlsym(libc_handle, "atoll");
    if (atoll_ptr) register_c_function(env, "atoll_c", atoll_ptr, "int", 1, "string");
    
    void* atof_ptr = dlsym(libc_handle, "atof");
    if (atof_ptr) register_c_function(env, "atof_c", atof_ptr, "double", 1, "string");
    
    void* strtol_ptr = dlsym(libc_handle, "strtol");
    if (strtol_ptr) register_c_function(env, "strtol_c", strtol_ptr, "int", 3, "string", "int", "int");
    
    void* strtoll_ptr = dlsym(libc_handle, "strtoll");
    if (strtoll_ptr) register_c_function(env, "strtoll_c", strtoll_ptr, "int", 3, "string", "int", "int");
    
    void* strtoul_ptr = dlsym(libc_handle, "strtoul");
    if (strtoul_ptr) register_c_function(env, "strtoul_c", strtoul_ptr, "int", 3, "string", "int", "int");
    
    void* strtod_ptr = dlsym(libc_handle, "strtod");
    if (strtod_ptr) register_c_function(env, "strtod_c", strtod_ptr, "double", 2, "string", "int");
    
    void* malloc_ptr = dlsym(libc_handle, "malloc");
    if (malloc_ptr) register_c_function(env, "malloc_c", malloc_ptr, "int", 1, "int");
    
    void* calloc_ptr = dlsym(libc_handle, "calloc");
    if (calloc_ptr) register_c_function(env, "calloc_c", calloc_ptr, "int", 2, "int", "int");
    
    void* realloc_ptr = dlsym(libc_handle, "realloc");
    if (realloc_ptr) register_c_function(env, "realloc_c", realloc_ptr, "int", 2, "int", "int");
    
    void* free_ptr = dlsym(libc_handle, "free");
    if (free_ptr) register_c_function(env, "free_c", free_ptr, "void", 1, "int");
    
    void* abort_ptr = dlsym(libc_handle, "abort");
    if (abort_ptr) register_c_function(env, "abort_c", abort_ptr, "void", 0);
    
    void* exit_ptr = dlsym(libc_handle, "exit");
    if (exit_ptr) register_c_function(env, "exit_c", exit_ptr, "void", 1, "int");
    
    void* _exit_ptr = dlsym(libc_handle, "_exit");
    if (_exit_ptr) register_c_function(env, "_exit_c", _exit_ptr, "void", 1, "int");
    
    void* system_ptr = dlsym(libc_handle, "system");
    if (system_ptr) register_c_function(env, "system_c", system_ptr, "int", 1, "string");
    
    void* getenv_ptr = dlsym(libc_handle, "getenv");
    if (getenv_ptr) register_c_function(env, "getenv_c", getenv_ptr, "string", 1, "string");
    
    void* setenv_ptr = dlsym(libc_handle, "setenv");
    if (setenv_ptr) register_c_function(env, "setenv_c", setenv_ptr, "int", 3, "string", "string", "int");
    
    void* unsetenv_ptr = dlsym(libc_handle, "unsetenv");
    if (unsetenv_ptr) register_c_function(env, "unsetenv_c", unsetenv_ptr, "int", 1, "string");
    
    void* clearenv_ptr = dlsym(libc_handle, "clearenv");
    if (clearenv_ptr) register_c_function(env, "clearenv_c", clearenv_ptr, "int", 0);
    
    void* qsort_ptr = dlsym(libc_handle, "qsort");
    if (qsort_ptr) register_c_function(env, "qsort_c", qsort_ptr, "void", 4, "int", "int", "int", "int");
    
    void* bsearch_ptr = dlsym(libc_handle, "bsearch");
    if (bsearch_ptr) register_c_function(env, "bsearch_c", bsearch_ptr, "int", 5, "int", "int", "int", "int", "int");
    
    void* rand_ptr = dlsym(libc_handle, "rand");
    if (rand_ptr) register_c_function(env, "rand_c", rand_ptr, "int", 0);
    
    void* srand_ptr = dlsym(libc_handle, "srand");
    if (srand_ptr) register_c_function(env, "srand_c", srand_ptr, "void", 1, "int");
    
    void* rand_r_ptr = dlsym(libc_handle, "rand_r");
    if (rand_r_ptr) register_c_function(env, "rand_r_c", rand_r_ptr, "int", 1, "int");
    
    // ============================================
    // TIME FUNCTIONS (time.h)
    // ============================================
    
    void* time_ptr = dlsym(libc_handle, "time");
    if (time_ptr) register_c_function(env, "time_c", time_ptr, "int", 1, "int");
    
    void* clock_ptr = dlsym(libc_handle, "clock");
    if (clock_ptr) register_c_function(env, "clock_c", clock_ptr, "int", 0);
    
    void* difftime_ptr = dlsym(libc_handle, "difftime");
    if (difftime_ptr) register_c_function(env, "difftime_c", difftime_ptr, "double", 2, "int", "int");
    
    void* mktime_ptr = dlsym(libc_handle, "mktime");
    if (mktime_ptr) register_c_function(env, "mktime_c", mktime_ptr, "int", 1, "int");
    
    void* asctime_ptr = dlsym(libc_handle, "asctime");
    if (asctime_ptr) register_c_function(env, "asctime_c", asctime_ptr, "string", 1, "int");
    
    void* ctime_ptr = dlsym(libc_handle, "ctime");
    if (ctime_ptr) register_c_function(env, "ctime_c", ctime_ptr, "string", 1, "int");
    
    void* gmtime_ptr = dlsym(libc_handle, "gmtime");
    if (gmtime_ptr) register_c_function(env, "gmtime_c", gmtime_ptr, "int", 1, "int");
    
    void* localtime_ptr = dlsym(libc_handle, "localtime");
    if (localtime_ptr) register_c_function(env, "localtime_c", localtime_ptr, "int", 1, "int");
    
    void* strftime_ptr = dlsym(libc_handle, "strftime");
    if (strftime_ptr) register_c_function(env, "strftime_c", strftime_ptr, "int", 5, "string", "int", "string", "int", "int");
    
    void* nanosleep_ptr = dlsym(libc_handle, "nanosleep");
    if (nanosleep_ptr) register_c_function(env, "nanosleep_c", nanosleep_ptr, "int", 2, "int", "int");
    
    // ============================================
    // UNISTD FUNCTIONS (unistd.h)
    // ============================================
    
    void* getpid_ptr = dlsym(libc_handle, "getpid");
    if (getpid_ptr) register_c_function(env, "getpid_c", getpid_ptr, "int", 0);
    
    void* getppid_ptr = dlsym(libc_handle, "getppid");
    if (getppid_ptr) register_c_function(env, "getppid_c", getppid_ptr, "int", 0);
    
    void* getuid_ptr = dlsym(libc_handle, "getuid");
    if (getuid_ptr) register_c_function(env, "getuid_c", getuid_ptr, "int", 0);
    
    void* geteuid_ptr = dlsym(libc_handle, "geteuid");
    if (geteuid_ptr) register_c_function(env, "geteuid_c", geteuid_ptr, "int", 0);
    
    void* getgid_ptr = dlsym(libc_handle, "getgid");
    if (getgid_ptr) register_c_function(env, "getgid_c", getgid_ptr, "int", 0);
    
    void* getegid_ptr = dlsym(libc_handle, "getegid");
    if (getegid_ptr) register_c_function(env, "getegid_c", getegid_ptr, "int", 0);
    
    void* getcwd_ptr = dlsym(libc_handle, "getcwd");
    if (getcwd_ptr) register_c_function(env, "getcwd_c", getcwd_ptr, "string", 2, "string", "int");
    
    void* chdir_ptr = dlsym(libc_handle, "chdir");
    if (chdir_ptr) register_c_function(env, "chdir_c", chdir_ptr, "int", 1, "string");
    
    void* sleep_ptr = dlsym(libc_handle, "sleep");
    if (sleep_ptr) register_c_function(env, "sleep_c", sleep_ptr, "int", 1, "int");
    
    void* usleep_ptr = dlsym(libc_handle, "usleep");
    if (usleep_ptr) register_c_function(env, "usleep_c", usleep_ptr, "int", 1, "int");
    
    void* fork_ptr = dlsym(libc_handle, "fork");
    if (fork_ptr) register_c_function(env, "fork_c", fork_ptr, "int", 0);
    
    void* execv_ptr = dlsym(libc_handle, "execv");
    if (execv_ptr) register_c_function(env, "execv_c", execv_ptr, "int", 2, "string", "int");
    
    void* execvp_ptr = dlsym(libc_handle, "execvp");
    if (execvp_ptr) register_c_function(env, "execvp_c", execvp_ptr, "int", 2, "string", "int");
    
    void* wait_ptr = dlsym(libc_handle, "wait");
    if (wait_ptr) register_c_function(env, "wait_c", wait_ptr, "int", 1, "int");
    
    void* waitpid_ptr = dlsym(libc_handle, "waitpid");
    if (waitpid_ptr) register_c_function(env, "waitpid_c", waitpid_ptr, "int", 3, "int", "int", "int");
    
    void* pipe_ptr = dlsym(libc_handle, "pipe");
    if (pipe_ptr) register_c_function(env, "pipe_c", pipe_ptr, "int", 1, "int");
    
    void* read_ptr = dlsym(libc_handle, "read");
    if (read_ptr) register_c_function(env, "read_c", read_ptr, "int", 3, "int", "int", "int");
    
    void* write_ptr = dlsym(libc_handle, "write");
    if (write_ptr) register_c_function(env, "write_c", write_ptr, "int", 3, "int", "int", "int");
    
    void* close_ptr = dlsym(libc_handle, "close");
    if (close_ptr) register_c_function(env, "close_c", close_ptr, "int", 1, "int");
    
    void* lseek_ptr = dlsym(libc_handle, "lseek");
    if (lseek_ptr) register_c_function(env, "lseek_c", lseek_ptr, "int", 3, "int", "int", "int");
    
    void* unlink_ptr = dlsym(libc_handle, "unlink");
    if (unlink_ptr) register_c_function(env, "unlink_c", unlink_ptr, "int", 1, "string");
    
    // ============================================
    // FCNTL FUNCTIONS (fcntl.h)
    // ============================================
    
    void* open_ptr = dlsym(libc_handle, "open");
    if (open_ptr) register_c_function(env, "open_c", open_ptr, "int", 3, "string", "int", "int");
    
    void* creat_ptr = dlsym(libc_handle, "creat");
    if (creat_ptr) register_c_function(env, "creat_c", creat_ptr, "int", 2, "string", "int");
    
    void* fcntl_ptr = dlsym(libc_handle, "fcntl");
    if (fcntl_ptr) register_c_function(env, "fcntl_c", fcntl_ptr, "int", 3, "int", "int", "int");
    
    // ============================================
    // STAT FUNCTIONS (sys/stat.h)
    // ============================================
    
    void* stat_ptr = dlsym(libc_handle, "stat");
    if (stat_ptr) register_c_function(env, "stat_c", stat_ptr, "int", 2, "string", "int");
    
    void* lstat_ptr = dlsym(libc_handle, "lstat");
    if (lstat_ptr) register_c_function(env, "lstat_c", lstat_ptr, "int", 2, "string", "int");
    
    void* fstat_ptr = dlsym(libc_handle, "fstat");
    if (fstat_ptr) register_c_function(env, "fstat_c", fstat_ptr, "int", 2, "int", "int");
    
    void* chmod_ptr = dlsym(libc_handle, "chmod");
    if (chmod_ptr) register_c_function(env, "chmod_c", chmod_ptr, "int", 2, "string", "int");
    
    void* mkdir_ptr = dlsym(libc_handle, "mkdir");
    if (mkdir_ptr) register_c_function(env, "mkdir_c", mkdir_ptr, "int", 2, "string", "int");
    
    void* rmdir_ptr = dlsym(libc_handle, "rmdir");
    if (rmdir_ptr) register_c_function(env, "rmdir_c", rmdir_ptr, "int", 1, "string");
    
    // ============================================
    // DLFCN FUNCTIONS (dlfcn.h)
    // ============================================
    
    void* dlopen_ptr = dlsym(libc_handle, "dlopen");
    if (dlopen_ptr) register_c_function(env, "dlopen_c", dlopen_ptr, "int", 2, "string", "int");
    
    void* dlsym_ptr = dlsym(libc_handle, "dlsym");
    if (dlsym_ptr) register_c_function(env, "dlsym_c", dlsym_ptr, "int", 2, "int", "string");
    
    void* dlclose_ptr = dlsym(libc_handle, "dlclose");
    if (dlclose_ptr) register_c_function(env, "dlclose_c", dlclose_ptr, "int", 1, "int");
    
    void* dlerror_ptr = dlsym(libc_handle, "dlerror");
    if (dlerror_ptr) register_c_function(env, "dlerror_c", dlerror_ptr, "string", 0);
    
    // ============================================
    // SIGNAL FUNCTIONS (signal.h)
    // ============================================
    
    void* signal_ptr = dlsym(libc_handle, "signal");
    if (signal_ptr) register_c_function(env, "signal_c", signal_ptr, "int", 2, "int", "int");
    
    void* raise_ptr = dlsym(libc_handle, "raise");
    if (raise_ptr) register_c_function(env, "raise_c", raise_ptr, "int", 1, "int");
    
    // ============================================
    // MATH FUNCTIONS (math.h)
    // ============================================
    
    void* sin_ptr = dlsym(libc_handle, "sin");
    if (sin_ptr) register_c_function(env, "sin_c", sin_ptr, "double", 1, "double");
    
    void* cos_ptr = dlsym(libc_handle, "cos");
    if (cos_ptr) register_c_function(env, "cos_c", cos_ptr, "double", 1, "double");
    
    void* tan_ptr = dlsym(libc_handle, "tan");
    if (tan_ptr) register_c_function(env, "tan_c", tan_ptr, "double", 1, "double");
    
    void* sqrt_ptr = dlsym(libc_handle, "sqrt");
    if (sqrt_ptr) register_c_function(env, "sqrt_c", sqrt_ptr, "double", 1, "double");
    
    void* pow_ptr = dlsym(libc_handle, "pow");
    if (pow_ptr) register_c_function(env, "pow_c", pow_ptr, "double", 2, "double", "double");
    
    void* exp_ptr = dlsym(libc_handle, "exp");
    if (exp_ptr) register_c_function(env, "exp_c", exp_ptr, "double", 1, "double");
    
    void* log_ptr = dlsym(libc_handle, "log");
    if (log_ptr) register_c_function(env, "log_c", log_ptr, "double", 1, "double");
    
    void* log10_ptr = dlsym(libc_handle, "log10");
    if (log10_ptr) register_c_function(env, "log10_c", log10_ptr, "double", 1, "double");
    
    void* fabs_ptr = dlsym(libc_handle, "fabs");
    if (fabs_ptr) register_c_function(env, "fabs_c", fabs_ptr, "double", 1, "double");
    
    void* ceil_ptr = dlsym(libc_handle, "ceil");
    if (ceil_ptr) register_c_function(env, "ceil_c", ceil_ptr, "double", 1, "double");
    
    void* floor_ptr = dlsym(libc_handle, "floor");
    if (floor_ptr) register_c_function(env, "floor_c", floor_ptr, "double", 1, "double");
    
    // ============================================
    // CTYPE FUNCTIONS (ctype.h)
    // ============================================
    
    void* isalnum_ptr = dlsym(libc_handle, "isalnum");
    if (isalnum_ptr) register_c_function(env, "isalnum_c", isalnum_ptr, "int", 1, "int");
    
    void* isalpha_ptr = dlsym(libc_handle, "isalpha");
    if (isalpha_ptr) register_c_function(env, "isalpha_c", isalpha_ptr, "int", 1, "int");
    
    void* isdigit_ptr = dlsym(libc_handle, "isdigit");
    if (isdigit_ptr) register_c_function(env, "isdigit_c", isdigit_ptr, "int", 1, "int");
    
    void* isspace_ptr = dlsym(libc_handle, "isspace");
    if (isspace_ptr) register_c_function(env, "isspace_c", isspace_ptr, "int", 1, "int");
    
    void* isupper_ptr = dlsym(libc_handle, "isupper");
    if (isupper_ptr) register_c_function(env, "isupper_c", isupper_ptr, "int", 1, "int");
    
    void* islower_ptr = dlsym(libc_handle, "islower");
    if (islower_ptr) register_c_function(env, "islower_c", islower_ptr, "int", 1, "int");
    
    void* toupper_ptr = dlsym(libc_handle, "toupper");
    if (toupper_ptr) register_c_function(env, "toupper_c", toupper_ptr, "int", 1, "int");
    
    void* tolower_ptr = dlsym(libc_handle, "tolower");
    if (tolower_ptr) register_c_function(env, "tolower_c", tolower_ptr, "int", 1, "int");


    // ============================================
    // SOCKET FUNCTIONS (sys/socket.h)
    // ============================================
    
    void* socket_ptr = dlsym(libc_handle, "socket");
    if (socket_ptr) register_c_function(env, "socket_c", socket_ptr, "int", 3, "int", "int", "int");
    
    void* bind_ptr = dlsym(libc_handle, "bind");
    if (bind_ptr) register_c_function(env, "bind_c", bind_ptr, "int", 3, "int", "int", "int");
    
    void* listen_ptr = dlsym(libc_handle, "listen");
    if (listen_ptr) register_c_function(env, "listen_c", listen_ptr, "int", 2, "int", "int");
    
    void* accept_ptr = dlsym(libc_handle, "accept");
    if (accept_ptr) register_c_function(env, "accept_c", accept_ptr, "int", 3, "int", "int", "int");
    
    void* connect_ptr = dlsym(libc_handle, "connect");
    if (connect_ptr) register_c_function(env, "connect_c", connect_ptr, "int", 3, "int", "int", "int");
    
    void* send_ptr = dlsym(libc_handle, "send");
    if (send_ptr) register_c_function(env, "send_c", send_ptr, "int", 4, "int", "int", "int", "int");
    
    void* recv_ptr = dlsym(libc_handle, "recv");
    if (recv_ptr) register_c_function(env, "recv_c", recv_ptr, "int", 4, "int", "int", "int", "int");

    // ============================================
    // TUI FUNCTIONS (ncurses)
    // ============================================
    void* tui_handle = dlopen("libncursesw.so.6", RTLD_LAZY);
    if (!tui_handle) tui_handle = dlopen("libncurses.so.6", RTLD_LAZY);
    if (!tui_handle) tui_handle = dlopen("libncursesw.so", RTLD_LAZY);
    if (!tui_handle) tui_handle = dlopen("libncurses.so", RTLD_LAZY);
    if (tui_handle) {
        void* endwin_ptr = dlsym(tui_handle, "endwin");
        if (endwin_ptr) register_c_function(env, "tui_end_c", endwin_ptr, "int", 0);
        void* refresh_ptr = dlsym(tui_handle, "refresh");
        if (refresh_ptr) register_c_function(env, "tui_refresh_c", refresh_ptr, "int", 0);
        void* clear_ptr = dlsym(tui_handle, "clear");
        if (clear_ptr) register_c_function(env, "tui_clear_c", clear_ptr, "int", 0);
        void* getch_ptr = dlsym(tui_handle, "getch");
        if (getch_ptr) register_c_function(env, "tui_getch_c", getch_ptr, "int", 0);
        void* mvaddstr_ptr = dlsym(tui_handle, "mvaddstr");
        if (mvaddstr_ptr) register_c_function(env, "tui_mvaddstr_c", mvaddstr_ptr, "int", 3, "int", "int", "string");
        void* addstr_ptr = dlsym(tui_handle, "addstr");
        if (addstr_ptr) register_c_function(env, "tui_addstr_c", addstr_ptr, "int", 1, "string");
        void* move_ptr = dlsym(tui_handle, "move");
        if (move_ptr) register_c_function(env, "tui_move_c", move_ptr, "int", 2, "int", "int");
        void* init_pair_ptr = dlsym(tui_handle, "init_pair");
        if (init_pair_ptr) register_c_function(env, "tui_init_pair_c", init_pair_ptr, "int", 3, "int", "int", "int");
        void* start_color_ptr = dlsym(tui_handle, "start_color");
        if (start_color_ptr) register_c_function(env, "tui_start_color_c", start_color_ptr, "int", 0);
    }

    // ============================================
    // CURL / HTTP helpers
    // ============================================
    void* curl_handle = dlopen("libcurl.so.4", RTLD_LAZY);
    if (!curl_handle) curl_handle = dlopen("libcurl.so", RTLD_LAZY);
    if (curl_handle) {
        void* curl_version_ptr = dlsym(curl_handle, "curl_version");
        if (curl_version_ptr) register_c_function(env, "curl_version_c", curl_version_ptr, "string", 0);
    }

    // ============================================
    // PUTS & PUTCHAR (wrapper functions)
    // ============================================
    
    Value puts_func = {0};
    puts_func.type = 5;
    puts_func.cfunc_val.func_ptr = (void*)call_puts;
    puts_func.cfunc_val.ret_type = &ffi_type_sint32;
    puts_func.cfunc_val.arg_count = 1;
    puts_func.cfunc_val.arg_is_callback = NULL;
    puts_func.cfunc_val.arg_types = malloc(sizeof(ffi_type*));
    puts_func.cfunc_val.arg_types[0] = &ffi_type_pointer;
    ffi_prep_cif(&puts_func.cfunc_val.cif, FFI_DEFAULT_ABI, 1, &ffi_type_sint32, (ffi_type*[]){&ffi_type_pointer});
    env_set(env, "puts", puts_func);
    
    Value putchar_func = {0};
    putchar_func.type = 5;
    putchar_func.cfunc_val.func_ptr = (void*)call_putchar;
    putchar_func.cfunc_val.ret_type = &ffi_type_sint32;
    putchar_func.cfunc_val.arg_count = 1;
    putchar_func.cfunc_val.arg_is_callback = NULL;
    putchar_func.cfunc_val.arg_types = malloc(sizeof(ffi_type*));
    putchar_func.cfunc_val.arg_types[0] = &ffi_type_sint32;
    ffi_prep_cif(&putchar_func.cfunc_val.cif, FFI_DEFAULT_ABI, 1, &ffi_type_sint32, (ffi_type*[]){&ffi_type_sint32});
    env_set(env, "putchar", putchar_func);
}
// cette fonction pour trouver une méthode dans une implémentation
ASTNode* find_method(ASTNode* impl_node, char* method_name) {
    if (!impl_node || impl_node->type != NODE_IMPL) return NULL;
    
    for (int i = 0; i < impl_node->impl.methods->count; i++) {
        ASTNode* method = impl_node->impl.methods->nodes[i];
        if ((method->type == NODE_FUNCTION ||
             method->type == NODE_PUBLIC_FUNCTION ||
             method->type == NODE_ASYNC_FUNCTION) &&
            strcmp(method->function.name, method_name) == 0) {
            return method;
        }
    }
    return NULL;
}

// Fonction de comparaison profonde pour le pattern matching
int match_pattern(ASTNode* pattern, Value target, Environment* env) {
    if (!pattern) return 0;

    // Cas 1: Joker '_'
    if (pattern->type == NODE_PATTERN_WILDCARD) {
        return 1;
    }

    // Cas 2: Nombres
    if (pattern->type == NODE_PATTERN_NUMBER) {
        return (target.type == 0 && target.int_val == pattern->pattern_number.value);
    }

    // Cas 3: Chaînes de caractères
    if (pattern->type == NODE_PATTERN_STRING) {
        return (target.type == 2 && target.string_val && 
                strcmp(target.string_val, pattern->pattern_string.value) == 0);
    }

    // Cas 4: Binding de variable (ex: "lt port")
    if (pattern->type == NODE_PATTERN_BINDING) {
        // Capture la valeur cible dans l'environnement local
        env_set(env, pattern->pattern_binding.var_name, target);
        return 1;
    }

    // Cas 5: Tableaux (Comparaison profonde)
    if (pattern->type == NODE_PATTERN_ARRAY) {
        if (target.type != 8) return 0; // La cible doit être un tableau
        
        ASTNodeList* pat_elems = pattern->pattern_array.elements;
        int pat_count = pat_elems ? pat_elems->count : 0;
        
        // Les tailles doivent correspondre
        if (pat_count != target.array_val.count) return 0;
        
        // Comparer chaque élément récursivement
        for (int i = 0; i < pat_count; i++) {
            Value elem = evaluate_expr(target.array_val.elements->nodes[i], env);
            if (!match_pattern(pat_elems->nodes[i], elem, env)) {
                return 0;
            }
        }
        return 1;
    }
    
    // Cas 6: Identifiants (Variables existantes)
    if (pattern->type == NODE_PATTERN_IDENT) {
        Value* v = env_get(env, pattern->pattern_ident.value);
        if (v && target.type == v->type) {
            if (target.type == 0) return target.int_val == v->int_val;
            if (target.type == 1) return target.float_val == v->float_val;
            if (target.type == 2) return strcmp(target.string_val, v->string_val) == 0;
            if (target.type == 3) return target.bool_val == v->bool_val;
        }
        return 0;
    }

    return 0;
}

Value call_method(Value* obj, char* method_name, ASTNodeList* args, Environment* env) {
    Value result = {0};
    
    if (obj->type != 6) return result;
    
    ASTNode* impl_node = find_impl(obj->struct_val.struct_name);
    if (!impl_node) return result;
    
    ASTNode* method = find_method(impl_node, method_name);
    if (!method) return result;
    
    Environment* method_env = create_env(find_impl_closure(obj->struct_val.struct_name));
    if (!method_env->parent) {
        method_env->parent = env;
    }
    env_set(method_env, "self", *obj);
    env_set(method_env, "this", *obj);
    
    if (args) {
        for (int i = 0; i < args->count; i++) {
            Value arg_val = evaluate_expr(args->nodes[i], env);
            if (method->function.params && i < method->function.params->count) {
                ASTNode* param = method->function.params->nodes[i];
                env_set(method_env, param->identifier.name, arg_val);
            }
        }
    }
    
    for (int i = 0; i < method->function.body->count; i++) {
        ASTNode* stmt = method->function.body->nodes[i];
        if (stmt->type == NODE_RETURN) {
            result = evaluate_expr(stmt->return_stmt.value, method_env);
            break;
        } else {
            int rv = evaluate_statement(stmt, method_env, NULL);
            if (rv == 1) { result = g_return_value; break; }
        }
    }
    
    free(method_env);
    return result;
}

Value evaluate_expr(ASTNode* node, Environment* env) {
    Value result = {0};
    if (!node) return result; // PROTECTION ANTI-CRASH OBLIGATOIRE
    switch (node->type) {

// ==================== VALEURS LITTÉRALES ====================
       case NODE_RETURN_STRUCT_FIELD: {
    // Chercher la structure dans l'environnement
    char* struct_name = node->return_struct_field.struct_name;
    char* field_name = node->return_struct_field.field_name;
    
    Value* struct_val = env_get(env, struct_name);
    if (struct_val && struct_val->type == 6) {
        // Chercher le champ dans la structure
        for (int i = 0; i < struct_val->struct_val.field_count; i++) {
            if (struct_val->struct_val.fields[i].name && 
                strcmp(struct_val->struct_val.fields[i].name, field_name) == 0) {
                return *struct_val->struct_val.fields[i].value;
            }
        }
    }
    
    fprintf(stderr, "Error: Field '%s' not found in struct '%s'\n", 
            field_name, struct_name);
    return (Value){.type = 0, .int_val = 0};
}
        case NODE_NUMBER:
            result.type = 0;
            result.int_val = node->number.value;
            break;
            
        case NODE_FLOAT:
            result.type = 1;
            result.float_val = node->float_val.value;
            break;
            
        case NODE_STRING:
            result.type = 2;
            result.string_val = strdup(node->string_val.value);
            break;
            
        case NODE_BOOL:
            result.type = 3;
            result.bool_val = node->bool_val.value;
            break;
            
        case NODE_NIL:
            result.type = 0;
            result.int_val = 0;
            break;
            
        // ==================== IDENTIFIANT ====================
        case NODE_IDENTIFIER: {
    Value* val = env_get(env, node->identifier.name);
    if (val) {
        return *val;
    }
    // Si ce n'est pas une variable, peut-être que c'est une fonction ?
    // Les fonctions sont déjà dans l'environnement
    fprintf(stderr, "Undefined: %s\n", node->identifier.name);
    return (Value){.type = 0, .int_val = 0};
}
        
        // ==================== OPÉRATIONS BINAIRES ====================
        
    
    // Opérations binaires standard
    case NODE_BINARY_OP: {
    // Gestion des assignations composées
    if (node->binary.op == OP_ADD_ASSIGN ||
        node->binary.op == OP_SUB_ASSIGN ||
        node->binary.op == OP_MUL_ASSIGN ||
        node->binary.op == OP_DIV_ASSIGN ||
        node->binary.op == OP_MOD_ASSIGN) {
        
        if (node->binary.left->type == NODE_IDENTIFIER) {
            char* var_name = node->binary.left->identifier.name;
            Value* current = env_get(env, var_name);
            Value right_val = evaluate_expr(node->binary.right, env);
            Value new_val = {0};
            
            if (current) {
                switch (node->binary.op) {
                    case OP_ADD_ASSIGN:
                        if (current->type == 0 && right_val.type == 0) {
                            new_val.type = 0;
                            new_val.int_val = current->int_val + right_val.int_val;
                        } else if (current->type == 8 && right_val.type == 8) {
                            new_val = concatenate_arrays(*current, right_val, env);
                        }
                        break;
                    case OP_SUB_ASSIGN:
                        if (current->type == 0 && right_val.type == 0) {
                            new_val.type = 0;
                            new_val.int_val = current->int_val - right_val.int_val;
                        }
                        break;
                    case OP_MUL_ASSIGN:
                        if (current->type == 0 && right_val.type == 0) {
                            new_val.type = 0;
                            new_val.int_val = current->int_val * right_val.int_val;
                        }
                        break;
                    case OP_DIV_ASSIGN:
                        if (current->type == 0 && right_val.type == 0 && right_val.int_val != 0) {
                            new_val.type = 0;
                            new_val.int_val = current->int_val / right_val.int_val;
                        }
                        break;
                    case OP_MOD_ASSIGN:
                        if (current->type == 0 && right_val.type == 0 && right_val.int_val != 0) {
                            new_val.type = 0;
                            new_val.int_val = current->int_val % right_val.int_val;
                        }
                        break;
                }
                env_set(env, var_name, new_val);
                result = new_val;
            }
        }
        break;
    }
    
    // Assignation simple
    
if (node->binary.op == OP_ASSIGN) {
    // Cas 1: Assignation à un identifiant
    if (node->binary.left->type == NODE_IDENTIFIER) {
        char* var_name = node->binary.left->identifier.name;
        Value right_val = evaluate_expr(node->binary.right, env);
        env_set(env, var_name, right_val);
        result = right_val;
    }
    // Cas 2: Assignation à un élément de tableau/dictionnaire (a[2] = 99 ou dict["key"] = value)
    else if (node->binary.left->type == NODE_ARRAY_ACCESS) {
        ASTNode* array_access = node->binary.left;
        
        // Évaluer le container
        Value container = evaluate_expr(array_access->array_access.array, env);
        Value idx = evaluate_expr(array_access->array_access.index, env);
        Value right_val = evaluate_expr(node->binary.right, env);

        if (array_access->array_access.array &&
            array_access->array_access.array->type == NODE_ARRAY_ACCESS) {
            ASTNode* parent = resolve_array_element_node(array_access->array_access.array, env);
            if (parent && parent->type == NODE_ARRAY &&
                idx.type == 0 && idx.int_val >= 0 &&
                idx.int_val < parent->array.elements->count) {
                set_array_element_node(parent->array.elements->nodes[idx.int_val], right_val);
                result = right_val;
            }
        }
        
        // Cas 2a: Tableau
        if (container.type == 8 && idx.type == 0) {
            int index = idx.int_val;
            if (index >= 0 && index < container.array_val.count) {
                ASTNode* element = container.array_val.elements->nodes[index];
                if (element->type == NODE_NUMBER) {
                    element->number.value = right_val.int_val;
                } else if (element->type == NODE_STRING) {
                    free(element->string_val.value);
                    element->string_val.value = right_val.string_val ? strdup(right_val.string_val) : strdup("");
                } else if (element->type == NODE_FLOAT) {
                    element->float_val.value = right_val.float_val;
                } else if (element->type == NODE_BOOL) {
                    element->bool_val.value = right_val.bool_val;
                }
                result = right_val;
            }
        }
        // Cas 2b: Dictionnaire
        else if (container.type == 10) {
            int found = 0;
            
            // Chercher la clé existante
            for (int i = 0; i < container.dict_val.count; i++) {
                Value* k = container.dict_val.entries[i].key;
                
                // Utiliser la fonction de comparaison
                if (values_equal(*k, idx)) {
                    // Modifier la valeur existante
                    if (right_val.type == 2) {
                        if (container.dict_val.entries[i].value->string_val) 
                            free(container.dict_val.entries[i].value->string_val);
                        container.dict_val.entries[i].value->type = 2;
                        container.dict_val.entries[i].value->string_val = strdup(right_val.string_val);
                    } else {
                        *(container.dict_val.entries[i].value) = right_val;
                    }
                    found = 1;
                    break;
                }
            }
            
            // Si la clé n'existe pas, l'ajouter
            if (!found) {
                // Agrandir le tableau si nécessaire
                if (container.dict_val.count >= container.dict_val.capacity) {
                    container.dict_val.capacity = container.dict_val.capacity == 0 ? 8 : container.dict_val.capacity * 2;
                    container.dict_val.entries = realloc(container.dict_val.entries,
                        container.dict_val.capacity * sizeof(*container.dict_val.entries));
                }
                
                // Ajouter la nouvelle clé
                container.dict_val.entries[container.dict_val.count].key = malloc(sizeof(Value));
                if (idx.type == 2) {
                    container.dict_val.entries[container.dict_val.count].key->type = 2;
                    container.dict_val.entries[container.dict_val.count].key->string_val = strdup(idx.string_val);
                } else {
                    *(container.dict_val.entries[container.dict_val.count].key) = idx;
                }
                
                // Ajouter la nouvelle valeur
                container.dict_val.entries[container.dict_val.count].value = malloc(sizeof(Value));
                if (right_val.type == 2) {
                    container.dict_val.entries[container.dict_val.count].value->type = 2;
                    container.dict_val.entries[container.dict_val.count].value->string_val = strdup(right_val.string_val);
                } else {
                    *(container.dict_val.entries[container.dict_val.count].value) = right_val;
                }
                
                container.dict_val.count++;
            }
            
            // CRUCIAL: Sauvegarder le dictionnaire modifié dans l'environnement
            if (array_access->array_access.array->type == NODE_IDENTIFIER) {
                env_set(env, array_access->array_access.array->identifier.name, container);
            }
            else if (array_access->array_access.array->type == NODE_MEMBER_ACCESS) {
                // Gestion des dictionnaires imbriqués dans des structures
                ASTNode* member_access = array_access->array_access.array;
                Value obj = evaluate_expr(member_access->member.object, env);
                char* member_name = member_access->member.member;
                
                if (obj.type == 6) {
                    for (int i = 0; i < obj.struct_val.field_count; i++) {
                        if (obj.struct_val.fields[i].name && 
                            strcmp(obj.struct_val.fields[i].name, member_name) == 0) {
                            *(obj.struct_val.fields[i].value) = container;
                            if (member_access->member.object->type == NODE_IDENTIFIER) {
                                env_set(env, member_access->member.object->identifier.name, obj);
                            }
                            break;
                        }
                    }
                }
            }
            
            result = right_val;
        }
    }
        // Cas 3: Assignation à un membre de structure
        else if (node->binary.left->type == NODE_MEMBER_ACCESS) {
            ASTNode* member_access = node->binary.left;
            Value obj = evaluate_expr(member_access->member.object, env);
            Value right_val = evaluate_expr(node->binary.right, env);
            char* member_name = member_access->member.member;
            
            if (obj.type == 6) {
                int found = 0;
                for (int i = 0; i < obj.struct_val.field_count; i++) {
                    if (obj.struct_val.fields[i].name && 
                        strcmp(obj.struct_val.fields[i].name, member_name) == 0) {
                        if (right_val.type == 2) {
                            if (obj.struct_val.fields[i].value->string_val) free(obj.struct_val.fields[i].value->string_val);
                            obj.struct_val.fields[i].value->string_val = strdup(right_val.string_val);
                            obj.struct_val.fields[i].value->type = 2;
                        } else {
                            *(obj.struct_val.fields[i].value) = right_val;
                        }
                        found = 1;
                        break;
                    }
                }
                if (!found) {
                    fprintf(stderr, "Error: Field '%s' not found in struct\n", member_name);
                }
                if (member_access->member.object->type == NODE_IDENTIFIER) {
                    env_set(env, member_access->member.object->identifier.name, obj);
                }
                result = right_val;
            }
        }
        break;
    }
    
    // Opérations binaires standard
    Value left = evaluate_expr(node->binary.left, env);
    Value right = evaluate_expr(node->binary.right, env);

    /* Promotion int -> float quand les deux côtés sont numériques mixtes */
    if ((left.type == 0 && right.type == 1) || (left.type == 1 && right.type == 0)) {
        switch (node->binary.op) {
            case OP_ADD: case OP_SUB: case OP_MUL: case OP_DIV:
            case OP_LT: case OP_GT: case OP_LTE: case OP_GTE:
            case OP_EQ: case OP_NEQ:
                if (left.type == 0) { left.float_val = (double)left.int_val; left.type = 1; }
                else { right.float_val = (double)right.int_val; right.type = 1; }
                break;
            default: break;
        }
    }
    
    switch (node->binary.op) {
        case OP_ADD:
            if (left.type == 0 && right.type == 0) {
                result.type = 0;
                result.int_val = left.int_val + right.int_val;
            } else if (left.type == 1 && right.type == 1) {
                result.type = 1;
                result.float_val = left.float_val + right.float_val;
            } else if (left.type == 8 && right.type == 8) {
                result = concatenate_arrays(left, right, env);
            } else if (left.type == 2 || right.type == 2 || left.type == 8 || right.type == 8 || left.type == 10 || right.type == 10) {
                char buf1[1024], buf2[1024];
                char* left_str = "";
                char* right_str = "";
                int left_alloc = 0, right_alloc = 0;
                
                // Conversion de left
                if (left.type == 0) { sprintf(buf1, "%lld", left.int_val); left_str = buf1; }
                else if (left.type == 1) { sprintf(buf1, "%f", left.float_val); left_str = buf1; }
                else if (left.type == 2) left_str = left.string_val;
                else if (left.type == 3) left_str = left.bool_val ? "true" : "false";
                else if (left.type == 8) {
                    char* temp = malloc(4096);
                    char* ptr = temp;
                    ptr += sprintf(ptr, "[");
                    for (int i = 0; i < left.array_val.count; i++) {
                        if (i > 0) ptr += sprintf(ptr, ", ");
                        Value elem = evaluate_expr(left.array_val.elements->nodes[i], env);
                        if (elem.type == 0) ptr += sprintf(ptr, "%lld", elem.int_val);
                        else if (elem.type == 1) ptr += sprintf(ptr, "%f", elem.float_val);
                        else if (elem.type == 2) ptr += sprintf(ptr, "%s", elem.string_val);
                        else if (elem.type == 3) ptr += sprintf(ptr, "%s", elem.bool_val ? "true" : "false");
                        else ptr += sprintf(ptr, "?");
                    }
                    ptr += sprintf(ptr, "]");
                    left_str = strdup(temp);
                    left_alloc = 1;
                    free(temp);
                }
                else if (left.type == 10) {
                    char* temp = malloc(4096);
                    char* ptr = temp;
                    ptr += sprintf(ptr, "{");
                    for (int i = 0; i < left.dict_val.count; i++) {
                        if (i > 0) ptr += sprintf(ptr, ", ");
                        Value* k = left.dict_val.entries[i].key;
                        Value* v = left.dict_val.entries[i].value;
                        if (k->type == 0) ptr += sprintf(ptr, "%lld: ", k->int_val);
                        else if (k->type == 1) ptr += sprintf(ptr, "%f: ", k->float_val);
                        else if (k->type == 2) ptr += sprintf(ptr, "%s: ", k->string_val);
                        else if (k->type == 3) ptr += sprintf(ptr, "%s: ", k->bool_val ? "true" : "false");
                        else ptr += sprintf(ptr, "?: ");
                        if (v->type == 0) ptr += sprintf(ptr, "%lld", v->int_val);
                        else if (v->type == 1) ptr += sprintf(ptr, "%f", v->float_val);
                        else if (v->type == 2) ptr += sprintf(ptr, "%s", v->string_val);
                        else if (v->type == 3) ptr += sprintf(ptr, "%s", v->bool_val ? "true" : "false");
                        else ptr += sprintf(ptr, "?");
                    }
                    ptr += sprintf(ptr, "}");
                    left_str = strdup(temp);
                    left_alloc = 1;
                    free(temp);
                }
                
                // Conversion de right
                if (right.type == 0) { sprintf(buf2, "%lld", right.int_val); right_str = buf2; }
                else if (right.type == 1) { sprintf(buf2, "%f", right.float_val); right_str = buf2; }
                else if (right.type == 2) right_str = right.string_val;
                else if (right.type == 3) right_str = right.bool_val ? "true" : "false";
                else if (right.type == 8) {
                    char* temp = malloc(4096);
                    char* ptr = temp;
                    ptr += sprintf(ptr, "[");
                    for (int i = 0; i < right.array_val.count; i++) {
                        if (i > 0) ptr += sprintf(ptr, ", ");
                        Value elem = evaluate_expr(right.array_val.elements->nodes[i], env);
                        if (elem.type == 0) ptr += sprintf(ptr, "%lld", elem.int_val);
                        else if (elem.type == 1) ptr += sprintf(ptr, "%f", elem.float_val);
                        else if (elem.type == 2) ptr += sprintf(ptr, "%s", elem.string_val);
                        else if (elem.type == 3) ptr += sprintf(ptr, "%s", elem.bool_val ? "true" : "false");
                        else ptr += sprintf(ptr, "?");
                    }
                    ptr += sprintf(ptr, "]");
                    right_str = strdup(temp);
                    right_alloc = 1;
                    free(temp);
                }
                else if (right.type == 10) {
                    char* temp = malloc(4096);
                    char* ptr = temp;
                    ptr += sprintf(ptr, "{");
                    for (int i = 0; i < right.dict_val.count; i++) {
                        if (i > 0) ptr += sprintf(ptr, ", ");
                        Value* k = right.dict_val.entries[i].key;
                        Value* v = right.dict_val.entries[i].value;
                        if (k->type == 0) ptr += sprintf(ptr, "%lld: ", k->int_val);
                        else if (k->type == 1) ptr += sprintf(ptr, "%f: ", k->float_val);
                        else if (k->type == 2) ptr += sprintf(ptr, "%s: ", k->string_val);
                        else if (k->type == 3) ptr += sprintf(ptr, "%s: ", k->bool_val ? "true" : "false");
                        else ptr += sprintf(ptr, "?: ");
                        if (v->type == 0) ptr += sprintf(ptr, "%lld", v->int_val);
                        else if (v->type == 1) ptr += sprintf(ptr, "%f", v->float_val);
                        else if (v->type == 2) ptr += sprintf(ptr, "%s", v->string_val);
                        else if (v->type == 3) ptr += sprintf(ptr, "%s", v->bool_val ? "true" : "false");
                        else ptr += sprintf(ptr, "?");
                    }
                    ptr += sprintf(ptr, "}");
                    right_str = strdup(temp);
                    right_alloc = 1;
                    free(temp);
                }
                
                result.type = 2;
                result.string_val = malloc(strlen(left_str) + strlen(right_str) + 1);
                strcpy(result.string_val, left_str);
                strcat(result.string_val, right_str);
                
                if (left_alloc) free((void*)left_str);
                if (right_alloc) free((void*)right_str);
            }
            break;
            
        case OP_SUB:
            if (left.type == 0 && right.type == 0) {
                result.type = 0;
                result.int_val = left.int_val - right.int_val;
            } else if (left.type == 1 && right.type == 1) {
                result.type = 1;
                result.float_val = left.float_val - right.float_val;
            }
            break;
            
        case OP_MUL:
            if (left.type == 0 && right.type == 0) {
                result.type = 0;
                result.int_val = left.int_val * right.int_val;
            } else if (left.type == 1 && right.type == 1) {
                result.type = 1;
                result.float_val = left.float_val * right.float_val;
            }
            break;
            
        case OP_DIV:
            if ((left.type == 0 && right.type == 0 && right.int_val == 0) ||
                (left.type == 1 && right.type == 1 && right.float_val == 0)) {
                runtime_throw("division par zero");
            }
            if (left.type == 0 && right.type == 0 && right.int_val != 0) {
                result.type = 0;
                result.int_val = left.int_val / right.int_val;
            } else if (left.type == 1 && right.type == 1 && right.float_val != 0) {
                result.type = 1;
                result.float_val = left.float_val / right.float_val;
            }
            break;
            
        case OP_MOD:
            if (left.type == 0 && right.type == 0 && right.int_val == 0) {
                runtime_throw("modulo par zero");
            }
            if (left.type == 0 && right.type == 0 && right.int_val != 0) {
                result.type = 0;
                result.int_val = left.int_val % right.int_val;
            }
            break;
            
        case OP_LT:
            result.type = 3;
            if (left.type == 0 && right.type == 0) result.bool_val = left.int_val < right.int_val;
            else if (left.type == 1 && right.type == 1) result.bool_val = left.float_val < right.float_val;
            break;
            
        case OP_GT:
            result.type = 3;
            if (left.type == 0 && right.type == 0) result.bool_val = left.int_val > right.int_val;
            else if (left.type == 1 && right.type == 1) result.bool_val = left.float_val > right.float_val;
            break;
            
        case OP_LTE:
            result.type = 3;
            if (left.type == 0 && right.type == 0) result.bool_val = left.int_val <= right.int_val;
            else if (left.type == 1 && right.type == 1) result.bool_val = left.float_val <= right.float_val;
            break;
            
        case OP_GTE:
            result.type = 3;
            if (left.type == 0 && right.type == 0) result.bool_val = left.int_val >= right.int_val;
            else if (left.type == 1 && right.type == 1) result.bool_val = left.float_val >= right.float_val;
            break;
            
        case OP_EQ:
            result.type = 3;
            if (left.type == 0 && right.type == 0) result.bool_val = left.int_val == right.int_val;
            else if (left.type == 1 && right.type == 1) result.bool_val = left.float_val == right.float_val;
            else if (left.type == 2 && right.type == 2) result.bool_val = strcmp(left.string_val, right.string_val) == 0;
            else if (left.type == 3 && right.type == 3) result.bool_val = left.bool_val == right.bool_val;
            else if (left.type == 8 && right.type == 8) result.bool_val = (left.array_val.elements == right.array_val.elements);
            else if (left.type == 10 && right.type == 10) result.bool_val = (left.dict_val.entries == right.dict_val.entries);
            break;
            
        case OP_NEQ:
            result.type = 3;
            if (left.type == 0 && right.type == 0) result.bool_val = left.int_val != right.int_val;
            else if (left.type == 1 && right.type == 1) result.bool_val = left.float_val != right.float_val;
            else if (left.type == 2 && right.type == 2) result.bool_val = strcmp(left.string_val, right.string_val) != 0;
            else if (left.type == 3 && right.type == 3) result.bool_val = left.bool_val != right.bool_val;
            break;
            
        case OP_AND:
            result.type = 3;
            if (left.type == 3 && right.type == 3) result.bool_val = left.bool_val && right.bool_val;
            break;
            
        case OP_OR:
            result.type = 3;
            if (left.type == 3 && right.type == 3) result.bool_val = left.bool_val || right.bool_val;
            break;
            
        case OP_RANGE:
            result.type = 0;
            result.int_val = 0;
            break;
            
        case OP_PIPE:
            result = right;
            break;
            
        default:
            result.type = 0;
            result.int_val = 0;
            break;
    }
    break;
}
        case NODE_DICT: {
    result.type = VALUE_TYPE_DICT;
    result.dict_val.entries = NULL;
    result.dict_val.count = 0;
    result.dict_val.capacity = 0;
    
    if (node->dict.entries) {
        for (int i = 0; i < node->dict.entries->count; i++) {
            ASTNode* pair = node->dict.entries->nodes[i];
            if (pair->type == NODE_BINARY_OP && pair->binary.op == OP_ASSIGN) {
                Value key = evaluate_expr(pair->binary.left, env);
                Value val = evaluate_expr(pair->binary.right, env);
                
                // Ajouter au dictionnaire
                if (result.dict_val.count >= result.dict_val.capacity) {
                    result.dict_val.capacity = result.dict_val.capacity == 0 ? 8 : result.dict_val.capacity * 2;
                    result.dict_val.entries = realloc(result.dict_val.entries, 
                        result.dict_val.capacity * sizeof(*result.dict_val.entries));
                }
                
                result.dict_val.entries[result.dict_val.count].key = malloc(sizeof(Value));
                result.dict_val.entries[result.dict_val.count].value = malloc(sizeof(Value));
                *(result.dict_val.entries[result.dict_val.count].key) = key;
                *(result.dict_val.entries[result.dict_val.count].value) = val;
                result.dict_val.count++;
            }
        }
    }
    break;
}

case NODE_DICT_ACCESS: {
    Value dict_val = evaluate_expr(node->dict_access.dict, env);
    Value key_val = evaluate_expr(node->dict_access.key, env);
    
    if (dict_val.type == VALUE_TYPE_DICT) {
        for (int i = 0; i < dict_val.dict_val.count; i++) {
            Value* k = dict_val.dict_val.entries[i].key;
            // Comparaison des clés
            int match = 0;
            if (k->type == key_val.type) {
                if (k->type == 0) match = (k->int_val == key_val.int_val);
                else if (k->type == 1) match = (k->float_val == key_val.float_val);
                else if (k->type == 2) match = (strcmp(k->string_val, key_val.string_val) == 0);
                else if (k->type == 3) match = (k->bool_val == key_val.bool_val);
            }
            if (match) {
                result = *(dict_val.dict_val.entries[i].value);
                break;
            }
        }
    }
    break;
}
        case NODE_F_STRING: {
    char* template = node->f_string.template;
    char* result_str = malloc(strlen(template) * 4 + 4096);
    char* ptr = template;
    char* out = result_str;
    
    // Fonction helper pour trimmer
    #define TRIM(s) do { \
        while (*s == ' ') s++; \
        char* _end = s + strlen(s) - 1; \
        while (_end > s && *_end == ' ') *_end-- = '\0'; \
    } while(0)
    
    while (*ptr) {
        if (*ptr == '{' && (ptr == template || *(ptr-1) != '\\')) {
            char* start = ptr + 1;
            char* end = strchr(start, '}');
            if (end) {
                int len = end - start;
                char* expr_str = malloc(len + 1);
                strncpy(expr_str, start, len);
                expr_str[len] = '\0';
                
                // Trim
                char* trimmed = expr_str;
                TRIM(trimmed);
                
                char val_str[1024] = "";
                int evaluated = 0;
                
                // 1. Variable simple
                Value* val = env_get(env, trimmed);
                if (val) {
                    if (val->type == 0) {
                        sprintf(val_str, "%lld", val->int_val);
                        evaluated = 1;
                    } else if (val->type == 1) {
                        sprintf(val_str, "%f", val->float_val);
                        evaluated = 1;
                    } else if (val->type == 2) {
                        sprintf(val_str, "%s", val->string_val);
                        evaluated = 1;
                    } else if (val->type == 3) {
                        sprintf(val_str, "%s", val->bool_val ? "true" : "false");
                        evaluated = 1;
                    }
                }
                
                // 2. Chercher tous les opérateurs
                if (!evaluated) {
                    char* op = NULL;
                    char op_char = 0;
                    
                    // Priorité: +, -, *, /
                    if ((op = strstr(trimmed, "*"))) op_char = '*';
                    else if ((op = strstr(trimmed, "/"))) op_char = '/';
                    else if ((op = strstr(trimmed, "+"))) op_char = '+';
                    else if ((op = strstr(trimmed, "-"))) op_char = '-';
                    
                    if (op) {
                        *op = '\0';
                        char* left = trimmed;
                        char* right = op + 1;
                        
                        TRIM(left);
                        TRIM(right);
                        
                        Value* v1 = env_get(env, left);
                        Value* v2 = env_get(env, right);
                        
                        if (v1 && v2) {
                            if (v1->type == 0 && v2->type == 0) {
                                int l = v1->int_val;
                                int r = v2->int_val;
                                
                                switch (op_char) {
                                    case '+': sprintf(val_str, "%d", l + r); break;
                                    case '-': sprintf(val_str, "%d", l - r); break;
                                    case '*': sprintf(val_str, "%d", l * r); break;
                                    case '/': 
                                        if (r != 0) sprintf(val_str, "%d", l / r);
                                        else sprintf(val_str, "ERR");
                                        break;
                                }
                                evaluated = 1;
                            } else if (v1->type == 2 && v2->type == 2 && op_char == '+') {
                                sprintf(val_str, "%s%s", v1->string_val, v2->string_val);
                                evaluated = 1;
                            }
                        }
                        
                        // Si pas de variables, essayer comme nombres
                        if (!evaluated) {
                            int l = atoi(left);
                            int r = atoi(right);
                            
                            // Vérifier que c'est vraiment des nombres
                            if ((l != 0 || left[0] == '0') && (r != 0 || right[0] == '0')) {
                                switch (op_char) {
                                    case '+': sprintf(val_str, "%d", l + r); break;
                                    case '-': sprintf(val_str, "%d", l - r); break;
                                    case '*': sprintf(val_str, "%d", l * r); break;
                                    case '/': 
                                        if (r != 0) sprintf(val_str, "%d", l / r);
                                        else sprintf(val_str, "ERR");
                                        break;
                                }
                                evaluated = 1;
                            }
                        }
                        
                        *op = op_char; // Restaurer
                    }
                }
                
                if (!evaluated) {
                    snprintf(val_str, sizeof(val_str), "{%s}", trimmed);
                }
                
                strcpy(out, val_str);
                out += strlen(val_str);
                
                free(expr_str);
                ptr = end + 1;
                continue;
            }
        } else if (*ptr == '\\' && *(ptr+1) == '{') {
            ptr++;
        }
        
        *out++ = *ptr++;
    }
    *out = '\0';
    
    result.type = 2;
    result.string_val = result_str;
    break;
}
        case NODE_TERNARY: {
            Value cond = evaluate_expr(node->ternary.condition, env);
            if (cond.type == 3 && cond.bool_val) {
                return evaluate_expr(node->ternary.true_expr, env);
            }
            return evaluate_expr(node->ternary.false_expr, env);
        }
        // ==================== OPÉRATIONS UNAIRES ====================
        case NODE_UNARY_OP: {
            Value operand = evaluate_expr(node->unary.operand, env);
            switch (node->unary.op) {
                case OP_NOT:
                    result.type = 3;
                    result.bool_val = !operand.bool_val;
                    break;
                case OP_NEG:
                    if (operand.type == 0) {
                        result.type = 0;
                        result.int_val = -operand.int_val;
                    }
                    break;
                default:
                    result.type = 0;
                    result.int_val = 0;
                    break;
            }
            break;
        }
        
        // ==================== STRUCTURE INIT ====================
        case NODE_STRUCT_INIT: {
            result.type = 6;
            result.struct_val.struct_name = strdup(node->struct_init.name);
            
            int field_count = 0;
            if (node->struct_init.fields) {
                field_count = node->struct_init.fields->count;
            }
            
            result.struct_val.field_count = field_count;
            result.struct_val.fields = malloc(field_count * sizeof(*result.struct_val.fields));
            
            for (int i = 0; i < field_count; i++) {
                ASTNode* field_node = node->struct_init.fields->nodes[i];
                if (field_node->type == NODE_FIELD_INIT) {
                    result.struct_val.fields[i].name = strdup(field_node->field_init.name);
                    result.struct_val.fields[i].value = malloc(sizeof(Value));
                    *(result.struct_val.fields[i].value) = evaluate_expr(field_node->field_init.value, env);
                } else {
                    result.struct_val.fields[i].name = NULL;
                    result.struct_val.fields[i].value = NULL;
                }
            }
            break;
        }

        

case NODE_ARRAY: {
    Value arr_val;
    arr_val.type = 8; // Type array
    arr_val.array_val.elements = create_node_list();
    if (node->array.elements) {
        for (int i = 0; i < node->array.elements->count; i++) {
            add_to_node_list(arr_val.array_val.elements,
                             freeze_array_element(node->array.elements->nodes[i], env));
        }
    }
    arr_val.array_val.count = arr_val.array_val.elements->count;
    return arr_val;
}
case NODE_SYSF:
case NODE_SH: {
    Value cmd_val = evaluate_expr(node->sysf.command, env);
    
    if (cmd_val.type != 2) {
        fprintf(stderr, "Error: sysf/sh expects a string command\n");
        result.type = 0;
        result.int_val = -1;
        break;
    }
    
    char* command = cmd_val.string_val;
    
    if (node->type == NODE_SYSF) {
        // sysf - capturer la sortie
        char buffer[4096];
        FILE* pipe = popen(command, "r");
        if (pipe) {
            char* output = malloc(1);
            output[0] = '\0';
            size_t total = 0;
            
            while (fgets(buffer, sizeof(buffer), pipe)) {
                size_t len = strlen(buffer);
                output = realloc(output, total + len + 1);
                memcpy(output + total, buffer, len);
                total += len;
                output[total] = '\0';
            }
            pclose(pipe);
            
            // Enlever le \n final si présent
            if (total > 0 && output[total-1] == '\n') {
                output[total-1] = '\0';
            }
            
            result.type = 2;
            result.string_val = output;
        } else {
            result.type = 2;
            result.string_val = strdup("");
        }
    } else {
        // sh - exécuter sans capture, retourner le code de sortie
        int ret = system(command);
        result.type = 0;
        result.int_val = WEXITSTATUS(ret);
    }
    break;
}

case NODE_AWAIT: {
    Value val = evaluate_expr(node->await.expr, env);
    
    if (val.type == VALUE_TYPE_PROMISE) {
        Promise* p = val.ptr_val;
        result = await_promise(p, env);
        free(p->args);
        free(p->command);
        free(p);
    } else if (val.type == 2 && val.string_val) {
        // Utiliser la nouvelle fonction builtin_await
        Value args[1];
        args[0] = val;
        result = builtin_await(args, 1);
    } else {
        result = val;
    }
    break;
}

case NODE_AWAIT_BLOCK: {
    // Exécuter un bloc de manière asynchrone
    Promise* p = create_promise(NULL);
    p->state = 1;  // resolved immediately
    
    // Exécuter le bloc dans un thread séparé (simplifié)
    for (int i = 0; i < node->await_block.body->count; i++) {
        evaluate_statement(node->await_block.body->nodes[i], env, NULL);
    }
    
    result.type = VALUE_TYPE_PROMISE;
    result.ptr_val = p;
    break;
}

case NODE_SPAWN: {
    // Lancer une tâche en parallèle
    Value task = evaluate_expr(node->spawn.expr, env);
    
    Promise* p = create_promise(NULL);
    
    if (task.type == 4) {  // function
        // Exécuter la fonction dans un processus séparé
        pid_t pid = fork();
        
        if (pid == 0) {
            // Enfant
            Environment* child_env = create_env(env);
            Value result = {0};
            
            // Exécuter la fonction
            for (int i = 0; i < task.func_val.node->function.body->count; i++) {
                ASTNode* stmt = task.func_val.node->function.body->nodes[i];
                if (stmt->type == NODE_RETURN) {
                    result = evaluate_expr(stmt->return_stmt.value, child_env);
                    break;
                } else {
                    evaluate_statement(stmt, child_env, NULL);
                }
            }
            
            // Envoyer le résultat au parent (via pipe)
            exit(result.int_val);
        } else {
            p->pid = pid;
            p->state = 0;
        }
    }
    
    result.type = VALUE_TYPE_PROMISE;
    result.ptr_val = p;
    break;
}

case NODE_ARRAY_ACCESS: {
    Value container = evaluate_expr(node->array_access.array, env);
    Value idx = evaluate_expr(node->array_access.index, env);
    
    // Cas 1: Tableau
    
    // Cas 1: Tableau
    if (container.type == 8 && idx.type == 0) {
        int index = idx.int_val;
        if (index >= 0 && index < container.array_val.count) {
            return evaluate_expr(container.array_val.elements->nodes[index], env);
        }
    }
    // Cas 2: Dictionnaire
    else if (container.type == 10) {
        for (int i = 0; i < container.dict_val.count; i++) {
            Value* k = container.dict_val.entries[i].key;
            int match = 0;
            if (k->type == idx.type) {
                if (k->type == 0) match = (k->int_val == idx.int_val);
                else if (k->type == 1) match = (k->float_val == idx.float_val);
                else if (k->type == 2) match = (strcmp(k->string_val, idx.string_val) == 0);
                else if (k->type == 3) match = (k->bool_val == idx.bool_val);
            }
            if (match) {
                // Retourner une COPIE de la valeur
                return *(container.dict_val.entries[i].value);
            }
        }
        // Clé non trouvée, retourner nil
        return (Value){.type = 0, .int_val = 0};
    }
    // Cas 3: Chaîne de caractères
    else if (container.type == 2 && idx.type == 0) {
        int index = idx.int_val;
        // On récupère la longueur de la chaîne
        int length = strlen(container.string_val); 
        
        if (index >= 0 && index < length) {
            Value char_val;
            char_val.type = 2; // Type String
            char_val.string_val = malloc(2);
            char_val.string_val[0] = container.string_val[index];
            char_val.string_val[1] = '\0';
            return char_val;
        }
    }

    return (Value){.type = 0, .int_val = 0};
}
case NODE_LAMBDA: {
    Value lambda_val;
    lambda_val.type = 9; // Type lambda
    lambda_val.lambda_val.node = node;
    lambda_val.lambda_val.closure = env;
    return lambda_val;
}
        // ==================== ACCÈS MEMBRE ====================
        case NODE_MEMBER_ACCESS: {
            Value obj = evaluate_expr(node->member.object, env);
            
            if (obj.type == 6) {
                char* member_name = node->member.member;
                Value* found = NULL;
                for (int i = 0; i < obj.struct_val.field_count; i++) {
                    if (obj.struct_val.fields[i].name && 
                        strcmp(obj.struct_val.fields[i].name, member_name) == 0) {
                        found = obj.struct_val.fields[i].value;
                        break;
                    }
                }
                if (found) {
                    result = *found;
                } else {
                    result.type = 0;
                    result.int_val = 0;
                }
            }
            break;
        }
        
        // ==================== ACCÈS STATIQUE (MODULE) ====================
        case NODE_STATIC_ACCESS: {
    Value obj = evaluate_expr(node->static_access.object, env);
    
    if (obj.type == 7) {
        LoadedModule* mod = (LoadedModule*)obj.ptr_val;
        
        Value* val = env_get(mod->env, node->static_access.member);
        if (val) {
            
            return *val;
        }
        printf("ERROR: %s NOT found in module\n", node->static_access.member);
    }
    return (Value){.type = 0};
}
        // ==================== APPEL DE MÉTHODE ====================
        // ==================== APPEL DE MÉTHODE (VERSION COMPLÈTE) ====================
case NODE_METHOD_CALL: {
    /* Route DSL sugar: port::route.post(method=html, "/") { ... }
     * lowers at runtime to strean::post_as(path, handler, format). */
    ASTNode* route_target = node->method_call.object;
    if (route_target && route_target->type == NODE_STATIC_ACCESS &&
        route_target->static_access.member &&
        strcmp(route_target->static_access.member, "route") == 0 &&
        route_target->static_access.object &&
        route_target->static_access.object->type == NODE_IDENTIFIER &&
        strcmp(route_target->static_access.object->identifier.name, "port") == 0 &&
        env_get(env, "port") && node->method_call.args &&
        node->method_call.args->count >= 2 && env_get(env, "strean")) {
        ASTNode* path_expr = NULL;
        ASTNode* handler_expr = NULL;
        char format[32] = "text";
        for (int i = 0; i < node->method_call.args->count; i++) {
            ASTNode* arg = node->method_call.args->nodes[i];
            if (arg && arg->type == NODE_BINARY_OP && arg->binary.op == OP_ASSIGN &&
                arg->binary.left && arg->binary.left->type == NODE_IDENTIFIER &&
                strcmp(arg->binary.left->identifier.name, "method") == 0) {
                ASTNode* mode = arg->binary.right;
                if (mode && mode->type == NODE_IDENTIFIER &&
                    (!strcmp(mode->identifier.name, "html") ||
                     !strcmp(mode->identifier.name, "json") ||
                     !strcmp(mode->identifier.name, "text") ||
                     !strcmp(mode->identifier.name, "stream"))) {
                    snprintf(format, sizeof(format), "%s", mode->identifier.name);
                } else if (mode && mode->type == NODE_STRING) {
                    snprintf(format, sizeof(format), "%s", mode->string_val.value);
                }
            } else if (!path_expr) {
                path_expr = arg;
            } else {
                handler_expr = arg;
            }
        }
        if (path_expr && handler_expr) {
            ASTNode* callee = create_member_access(create_identifier_node("strean"),
                                                   (char*)"post" );
            char method_name[64];
            const char* suffix = "_as";
            snprintf(method_name, sizeof(method_name), "%s%s",
                     node->method_call.method, suffix);
            callee->member.member = strdup(method_name);
            ASTNode synthetic_call = {0};
            synthetic_call.type = NODE_CALL;
            synthetic_call.call.callee = callee;
            synthetic_call.call.args = create_arg_list();
            add_arg(synthetic_call.call.args, path_expr);
            add_arg(synthetic_call.call.args, handler_expr);
            add_arg(synthetic_call.call.args, create_string_node(format));
            return evaluate_expr(&synthetic_call, env);
        }
    }
    Value obj = evaluate_expr(node->method_call.object, env);
    char* method_name = node->method_call.method;
    
    // ============================================
    // CAS 1: STRUCTURE (type 6)
    // ============================================
    if (obj.type == 6) {
        int method_found = 0;
        
        // 1a. Chercher dans la table des implémentations
        ASTNode* impl_node = find_impl(obj.struct_val.struct_name);
        if (impl_node) {
            ASTNode* method = find_method(impl_node, method_name);
            if (method) {
                method_found = 1;
                if (method->type == NODE_ASYNC_FUNCTION) {
                    Promise* promise = create_promise(NULL);
                    int arg_count = method->function.params ? method->function.params->count : 0;
                    if (!promise || (arg_count && !(promise->args = calloc((size_t)arg_count, sizeof(Value))))) {
                        free(promise);
                        fprintf(stderr, "Error: unable to create async method task\n");
                        return result;
                    }
                    promise->function_node = method;
                    promise->closure = find_impl_closure(obj.struct_val.struct_name);
                    promise->arg_count = arg_count;
                    if (arg_count > 0) promise->args[0] = obj;
                    for (int i = 1; i < arg_count && node->method_call.args &&
                         i - 1 < node->method_call.args->count; i++) {
                        promise->args[i] = evaluate_expr(node->method_call.args->nodes[i - 1], env);
                    }
                    result.type = VALUE_TYPE_PROMISE;
                    result.ptr_val = promise;
                } else {
                    Environment* method_env = create_env(find_impl_closure(obj.struct_val.struct_name));
                    if (!method_env->parent) {
                        method_env->parent = env;
                    }

                    env_set(method_env, "self", obj);
                    env_set(method_env, "this", obj);

                    if (method->function.params && method->function.params->count > 0) {
                        ASTNode* first_param = method->function.params->nodes[0];
                        env_set(method_env, first_param->identifier.name, obj);

                        if (node->method_call.args) {
                            for (int i = 0; i < node->method_call.args->count &&
                                 (i + 1) < method->function.params->count; i++) {
                                Value arg_val = evaluate_expr(node->method_call.args->nodes[i], env);
                                ASTNode* param = method->function.params->nodes[i + 1];
                                env_set(method_env, param->identifier.name, arg_val);
                            }
                        }
                    }

                    for (int i = 0; i < method->function.body->count; i++) {
                        ASTNode* stmt = method->function.body->nodes[i];
                        if (stmt->type == NODE_RETURN) {
                            result = evaluate_expr(stmt->return_stmt.value, method_env);
                            break;
                        } else {
                            int return_status = evaluate_statement(stmt, method_env, NULL);
                            if (return_status == 1) {
                                result = g_return_value;
                                break;
                            }
                        }
                    }
                    free(method_env);
                }
            }
        }
        
        // 1b. Chercher dans l'environnement (méthodes exportées)
        if (!method_found) {
            // Format: Method_post
            char* method_key = malloc(strlen(obj.struct_val.struct_name) + strlen(method_name) + 2);
            sprintf(method_key, "%s_%s", obj.struct_val.struct_name, method_name);
            
            // Format: Method::post
            char* method_full = malloc(strlen(obj.struct_val.struct_name) + strlen(method_name) + 4);
            sprintf(method_full, "%s::%s", obj.struct_val.struct_name, method_name);
            
            Value* func = env_get(env, method_key);
            if (!func) func = env_get(env, method_full);
            
            if (func) {
                method_found = 1;
                
                // ============ FONCTION GOSCRIPT (type 4) ============
                if (func->type == 4) {
                    Environment* func_env = create_env(func->func_val.closure);
                    env_set(func_env, "self", obj);
                    env_set(func_env, "this", obj);
                    
                    if (func->func_val.node->function.params && 
                        func->func_val.node->function.params->count > 0) {
                        ASTNode* first_param = func->func_val.node->function.params->nodes[0];
                        env_set(func_env, first_param->identifier.name, obj);
                        
                        if (node->method_call.args) {
                            for (int i = 0; i < node->method_call.args->count && 
                                 (i + 1) < func->func_val.node->function.params->count; i++) {
                                Value arg_val = evaluate_expr(node->method_call.args->nodes[i], env);
                                ASTNode* param = func->func_val.node->function.params->nodes[i + 1];
                                env_set(func_env, param->identifier.name, arg_val);
                            }
                        }
                    }
                    
                    for (int i = 0; i < func->func_val.node->function.body->count; i++) {
                        ASTNode* stmt = func->func_val.node->function.body->nodes[i];
                        if (stmt->type == NODE_RETURN) {
                            result = evaluate_expr(stmt->return_stmt.value, func_env);
                            break;
                        } else {
                            int rv = evaluate_statement(stmt, func_env, NULL);
                            if (rv == 1) { result = g_return_value; break; }
                        }
                    }
                    if (result.type != 9) free(func_env);
                }
                // ============ LAMBDA (type 9) ============
                else if (func->type == 9) {
                    Environment* lambda_env = create_env(func->lambda_val.closure);
                    env_set(lambda_env, "self", obj);
                    env_set(lambda_env, "this", obj);
                    
                    if (func->lambda_val.node->lambda.params && 
                        func->lambda_val.node->lambda.params->count > 0) {
                        ASTNode* first_param = func->lambda_val.node->lambda.params->nodes[0];
                        env_set(lambda_env, first_param->identifier.name, obj);
                        
                        if (node->method_call.args) {
                            for (int i = 0; i < node->method_call.args->count && 
                                 (i + 1) < func->lambda_val.node->lambda.params->count; i++) {
                                Value arg_val = evaluate_expr(node->method_call.args->nodes[i], env);
                                ASTNode* param = func->lambda_val.node->lambda.params->nodes[i + 1];
                                env_set(lambda_env, param->identifier.name, arg_val);
                            }
                        }
                    }
                    
                    for (int i = 0; i < func->lambda_val.node->lambda.body->count; i++) {
                        ASTNode* stmt = func->lambda_val.node->lambda.body->nodes[i];
                        if (stmt->type == NODE_RETURN) {
                            result = evaluate_expr(stmt->return_stmt.value, lambda_env);
                            break;
                        } else {
                            evaluate_statement(stmt, lambda_env, NULL);
                        }
                    }
                    free(lambda_env);
                }
                // ============ FONCTION C FFI (type 5) ============
                else if (func->type == 5) {
                    int arg_count = (node->method_call.args ? node->method_call.args->count : 0) + 1;
                    Value* args = malloc(arg_count * sizeof(Value));
                    args[0] = obj;
                    
                    if (node->method_call.args) {
                        for (int i = 0; i < node->method_call.args->count; i++) {
                            args[i + 1] = evaluate_expr(node->method_call.args->nodes[i], env);
                        }
                    }
                    
                    // Appeler via FFI
                    result = call_c_function_ffi(func, args, arg_count);
                    
                    free(args);
                }
                // ============ PROMESSE (type 11) ============
                else if (func->type == VALUE_TYPE_PROMISE) {
                    // Une promesse comme méthode ? Traiter comme une exécution async
                    Promise* p = func->ptr_val;
                    result = await_promise(p, env);
                }
                // ============ FUTUR (type 12) ============
                else if (func->type == VALUE_TYPE_FUTURE) {
                    Future* f = (Future*)func->int_val;
                    if (f->is_ready) {
                        result = f->promise->result;
                    } else {
                        result = await_promise(f->promise, env);
                    }
                }
            }
            
            free(method_key);
            free(method_full);
        }
        
        // 1c. Méthode spéciale intégrée pour les structures
        if (!method_found) {
            // Méthodes intégrées pour toutes les structures
            if (strcmp(method_name, "to_string") == 0 || strcmp(method_name, "toString") == 0) {
                char* repr = malloc(4096);
                sprintf(repr, "%s{", obj.struct_val.struct_name);
                for (int i = 0; i < obj.struct_val.field_count; i++) {
                    if (i > 0) strcat(repr, ", ");
                    if (obj.struct_val.fields[i].name) {
                        strcat(repr, obj.struct_val.fields[i].name);
                        strcat(repr, ": ");
                        
                        if (obj.struct_val.fields[i].value) {
                            char val_str[256] = "";
                            Value* v = obj.struct_val.fields[i].value;
                            if (v->type == 2) snprintf(val_str, 256, "\"%s\"", v->string_val);
                            else if (v->type == 0) snprintf(val_str, 256, "%lld", v->int_val);
                            else if (v->type == 1) snprintf(val_str, 256, "%f", v->float_val);
                            else if (v->type == 3) snprintf(val_str, 256, "%s", v->bool_val ? "true" : "false");
                            else snprintf(val_str, 256, "?");
                            strcat(repr, val_str);
                        }
                    }
                }
                strcat(repr, "}");
                result.type = 2;
                result.string_val = repr;
                method_found = 1;
            }
        }
        
        // 1d. Méthode non trouvée
        if (!method_found) {
            fprintf(stderr, "Error: Method '%s' not found for struct '%s'\n", 
                    method_name, obj.struct_val.struct_name);
            // Retourner une valeur nulle
            result.type = 0;
            result.int_val = 0;
        }
    }
    
    // ============================================
    // CAS 2: MODULE (type 7)
    // ============================================
    else if (obj.type == 7) {
        LoadedModule* module = (LoadedModule*)obj.ptr_val;
        
        // Chercher dans l'environnement du module
        Value* func = env_get(module->env, method_name);
        
        if (func) {
            // ============ FONCTION GOSCRIPT (type 4) ============
            if (func->type == 4) {
                Environment* func_env = create_env(func->func_val.closure);
                
                if (node->method_call.args && func->func_val.node->function.params) {
                    int arg_count = node->method_call.args->count;
                    int param_count = func->func_val.node->function.params->count;
                    
                    for (int i = 0; i < arg_count && i < param_count; i++) {
                        Value arg_val = evaluate_expr(node->method_call.args->nodes[i], env);
                        ASTNode* param = func->func_val.node->function.params->nodes[i];
                        env_set(func_env, param->identifier.name, arg_val);
                    }
                }
                
                for (int i = 0; i < func->func_val.node->function.body->count; i++) {
                    ASTNode* stmt = func->func_val.node->function.body->nodes[i];
                    if (stmt->type == NODE_RETURN) {
                        result = evaluate_expr(stmt->return_stmt.value, func_env);
                        break;
                    } else {
                        int rv = evaluate_statement(stmt, func_env, NULL);
                        if (rv == 1) { result = g_return_value; break; }
                    }
                }
                if (result.type != 9) free(func_env);
            }
            // ============ LAMBDA (type 9) ============
            else if (func->type == 9) {
                Environment* lambda_env = create_env(func->lambda_val.closure);
                
                if (node->method_call.args && func->lambda_val.node->lambda.params) {
                    int arg_count = node->method_call.args->count;
                    int param_count = func->lambda_val.node->lambda.params->count;
                    
                    for (int i = 0; i < arg_count && i < param_count; i++) {
                        Value arg_val = evaluate_expr(node->method_call.args->nodes[i], env);
                        ASTNode* param = func->lambda_val.node->lambda.params->nodes[i];
                        env_set(lambda_env, param->identifier.name, arg_val);
                    }
                }
                
                for (int i = 0; i < func->lambda_val.node->lambda.body->count; i++) {
                    ASTNode* stmt = func->lambda_val.node->lambda.body->nodes[i];
                    if (stmt->type == NODE_RETURN) {
                        result = evaluate_expr(stmt->return_stmt.value, lambda_env);
                        break;
                    } else {
                        evaluate_statement(stmt, lambda_env, NULL);
                    }
                }
                free(lambda_env);
            }
            // ============ FONCTION C FFI (type 5) ============
            else if (func->type == 5) {
                int arg_count = node->method_call.args ? node->method_call.args->count : 0;
                Value* args = malloc(arg_count * sizeof(Value));
                
                if (node->method_call.args) {
                    for (int i = 0; i < arg_count; i++) {
                        args[i] = evaluate_expr(node->method_call.args->nodes[i], env);
                    }
                }
                
                result = call_c_function_ffi(func, args, arg_count);
                free(args);
            }
            // ============ VALEUR DIRECTE ============
            else {
                result = *func;
            }
        } else {
            fprintf(stderr, "Error: Function '%s' not found in module '%s'\n", 
                    method_name, module->module_name);
            result.type = 0;
            result.int_val = 0;
        }
    }
    
    // ============================================
    // CAS 3: TYPES PRIMITIFS - UFCS (Unified Function Call Syntax)
    // ============================================
    else {
        Value* func = env_get(env, method_name);
        
        if (func) {
            // ============ FONCTION GOSCRIPT (type 4) ============
            if (func->type == 4) {
                Environment* func_env = create_env(func->func_val.closure);
                
                // Premier paramètre = l'objet lui-même (self)
                if (func->func_val.node->function.params && 
                    func->func_val.node->function.params->count > 0) {
                    ASTNode* first_param = func->func_val.node->function.params->nodes[0];
                    env_set(func_env, first_param->identifier.name, obj);
                    env_set(func_env, "self", obj);
                    
                    if (node->method_call.args) {
                        for (int i = 0; i < node->method_call.args->count && 
                             (i + 1) < func->func_val.node->function.params->count; i++) {
                            Value arg_val = evaluate_expr(node->method_call.args->nodes[i], env);
                            ASTNode* param = func->func_val.node->function.params->nodes[i + 1];
                            env_set(func_env, param->identifier.name, arg_val);
                        }
                    }
                }
                
                for (int i = 0; i < func->func_val.node->function.body->count; i++) {
                    ASTNode* stmt = func->func_val.node->function.body->nodes[i];
                    if (stmt->type == NODE_RETURN) {
                        result = evaluate_expr(stmt->return_stmt.value, func_env);
                        break;
                    } else {
                        int rv = evaluate_statement(stmt, func_env, NULL);
                        if (rv == 1) { result = g_return_value; break; }
                    }
                }
                if (result.type != 9) free(func_env);
            }
            // ============ LAMBDA (type 9) ============
            else if (func->type == 9) {
                Environment* lambda_env = create_env(func->lambda_val.closure);
                
                if (func->lambda_val.node->lambda.params && 
                    func->lambda_val.node->lambda.params->count > 0) {
                    ASTNode* first_param = func->lambda_val.node->lambda.params->nodes[0];
                    env_set(lambda_env, first_param->identifier.name, obj);
                    env_set(lambda_env, "self", obj);
                    
                    if (node->method_call.args) {
                        for (int i = 0; i < node->method_call.args->count && 
                             (i + 1) < func->lambda_val.node->lambda.params->count; i++) {
                            Value arg_val = evaluate_expr(node->method_call.args->nodes[i], env);
                            ASTNode* param = func->lambda_val.node->lambda.params->nodes[i + 1];
                            env_set(lambda_env, param->identifier.name, arg_val);
                        }
                    }
                }
                
                for (int i = 0; i < func->lambda_val.node->lambda.body->count; i++) {
                    ASTNode* stmt = func->lambda_val.node->lambda.body->nodes[i];
                    if (stmt->type == NODE_RETURN) {
                        result = evaluate_expr(stmt->return_stmt.value, lambda_env);
                        break;
                    } else {
                        evaluate_statement(stmt, lambda_env, NULL);
                    }
                }
                free(lambda_env);
            }
            // ============ FONCTION C FFI (type 5) ============
            else if (func->type == 5) {
                // L'objet devient le premier argument
                int arg_count = (node->method_call.args ? node->method_call.args->count : 0) + 1;
                Value* args = malloc(arg_count * sizeof(Value));
                args[0] = obj;
                
                if (node->method_call.args) {
                    for (int i = 0; i < node->method_call.args->count; i++) {
                        args[i + 1] = evaluate_expr(node->method_call.args->nodes[i], env);
                    }
                }
                
                result = call_c_function_ffi(func, args, arg_count);
                free(args);
            }
            // ============ PROMESSE (type 11) ============
            else if (func->type == VALUE_TYPE_PROMISE) {
                Promise* p = func->ptr_val;
                result = await_promise(p, env);
            }
            // ============ FUTUR (type 12) ============
            else if (func->type == VALUE_TYPE_FUTURE) {
                Future* f = (Future*)func->int_val;
                if (f->is_ready) {
                    result = f->promise->result;
                } else {
                    result = await_promise(f->promise, env);
                }
            }
            // ============ AUTRES TYPES ============
            else {
                result = *func;
            }
        } 
        // ============ MÉTHODES INTÉGRÉES POUR TYPES PRIMITIFS ============
        else {
            int builtin_found = 0;
            
            // Méthodes pour les strings (type 2)
            if (obj.type == 2) {
                if (strcmp(method_name, "len") == 0 || strcmp(method_name, "length") == 0) {
                    result.type = 0;
                    result.int_val = strlen(obj.string_val);
                    builtin_found = 1;
                }
                else if (strcmp(method_name, "upper") == 0) {
                    char* upper = strdup(obj.string_val);
                    for (char* p = upper; *p; p++) *p = toupper(*p);
                    result.type = 2;
                    result.string_val = upper;
                    builtin_found = 1;
                }
                else if (strcmp(method_name, "lower") == 0) {
                    char* lower = strdup(obj.string_val);
                    for (char* p = lower; *p; p++) *p = tolower(*p);
                    result.type = 2;
                    result.string_val = lower;
                    builtin_found = 1;
                }
                else if (strcmp(method_name, "trim") == 0) {
                    char* s = obj.string_val;
                    while (isspace(*s)) s++;
                    char* e = s + strlen(s) - 1;
                    while (e > s && isspace(*e)) e--;
                    size_t len = e - s + 1;
                    char* trimmed = malloc(len + 1);
                    strncpy(trimmed, s, len);
                    trimmed[len] = '\0';
                    result.type = 2;
                    result.string_val = trimmed;
                    builtin_found = 1;
                }
                else if (strcmp(method_name, "split") == 0) {
                    // split(delimiter) -> array
                    if (node->method_call.args && node->method_call.args->count > 0) {
                        Value delim = evaluate_expr(node->method_call.args->nodes[0], env);
                        if (delim.type == 2 && delim.string_val) {
                            // Implémentation simplifiée
                            result.type = 8;
                            result.array_val.elements = create_node_list();
                            result.array_val.count = 0;
                            
                            char* copy = strdup(obj.string_val);
                            char* token = strtok(copy, delim.string_val);
                            while (token) {
                                ASTNode* elem = create_string_node(token);
                                add_to_node_list(result.array_val.elements, elem);
                                result.array_val.count++;
                                token = strtok(NULL, delim.string_val);
                            }
                            free(copy);
                            builtin_found = 1;
                        }
                    }
                }
                else if (strcmp(method_name, "split_once") == 0) {
                    if (node->method_call.args && node->method_call.args->count > 0) {
                        Value delim = evaluate_expr(node->method_call.args->nodes[0], env);
                        if (delim.type == 2 && delim.string_val && delim.string_val[0]) {
                            char* found = strstr(obj.string_val, delim.string_val);
                            result.type = 8;
                            result.array_val.elements = create_node_list();
                            result.array_val.count = 0;
                            if (found) {
                                size_t left_len = (size_t)(found - obj.string_val);
                                char* left = malloc(left_len + 1);
                                memcpy(left, obj.string_val, left_len);
                                left[left_len] = '\0';
                                add_to_node_list(result.array_val.elements, create_string_node(left));
                                free(left);
                                add_to_node_list(result.array_val.elements,
                                    create_string_node(found + strlen(delim.string_val)));
                            } else {
                                add_to_node_list(result.array_val.elements, create_string_node(obj.string_val));
                                add_to_node_list(result.array_val.elements, create_string_node(""));
                            }
                            result.array_val.count = 2;
                            builtin_found = 1;
                        }
                    }
                }
                else if (strcmp(method_name, "contains") == 0) {
                    if (node->method_call.args && node->method_call.args->count > 0) {
                        Value needle = evaluate_expr(node->method_call.args->nodes[0], env);
                        result.type = 3;
                        result.bool_val = needle.type == 2 && needle.string_val &&
                            strstr(obj.string_val, needle.string_val) != NULL;
                        builtin_found = 1;
                    }
                }
            }
            // Méthodes pour les tableaux (type 8)
            else if (obj.type == 8) {
                if (strcmp(method_name, "len") == 0 || strcmp(method_name, "length") == 0) {
                    result.type = 0;
                    result.int_val = obj.array_val.count;
                    builtin_found = 1;
                }
                else if (strcmp(method_name, "push") == 0) {
                    if (node->method_call.args && node->method_call.args->count > 0) {
                        Value val = evaluate_expr(node->method_call.args->nodes[0], env);
                        ASTNode* elem = create_number_node(val.int_val); // Simplifié
                        if (val.type == 2) {
                            free(elem);
                            elem = create_string_node(val.string_val);
                        }
                        add_to_node_list(obj.array_val.elements, elem);
                        obj.array_val.count++;
                        result = obj;
                        builtin_found = 1;
                    }
                }
            }
            // Méthodes pour les dictionnaires (type 10)
            else if (obj.type == VALUE_TYPE_DICT) {
                if (strcmp(method_name, "len") == 0 || strcmp(method_name, "length") == 0) {
                    result.type = 0;
                    result.int_val = obj.dict_val.count;
                    builtin_found = 1;
                }
                else if (strcmp(method_name, "keys") == 0) {
                    result.type = 8;
                    result.array_val.elements = create_node_list();
                    result.array_val.count = 0;
                    for (int i = 0; i < obj.dict_val.count; i++) {
                        Value* key = obj.dict_val.entries[i].key;
                        ASTNode* elem;
                        if (key->type == 2) {
                            elem = create_string_node(key->string_val);
                        } else {
                            elem = create_number_node(key->int_val);
                        }
                        add_to_node_list(result.array_val.elements, elem);
                        result.array_val.count++;
                    }
                    builtin_found = 1;
                }
            }
            
            if (!builtin_found) {
                fprintf(stderr, "Error: Method '%s' not found for type %d\n", 
                        method_name, obj.type);
                result.type = 0;
                result.int_val = 0;
            }
        }
    }
    
    break;
}
        
        // ==================== APPEL DE FONCTION ====================
        case NODE_CALL: {
    // Bison peut représenter `value.method(args)` comme un appel dont la
    // cible est un accès membre. Le réorienter vers le chemin des méthodes.
    if (node->call.callee && node->call.callee->type == NODE_MEMBER_ACCESS) {
        ASTNode method_call = {0};
        method_call.type = NODE_METHOD_CALL;
        method_call.method_call.object = node->call.callee->member.object;
        method_call.method_call.method = node->call.callee->member.member;
        method_call.method_call.args = node->call.args;
        return evaluate_expr(&method_call, env);
    }

    char* func_name = node->call.callee->identifier.name;
    Value* func = env_get(env, func_name);

    if (func && func->type == 4 && func->func_val.node &&
        func->func_val.node->type == NODE_ASYNC_FUNCTION) {
        Promise* promise = create_promise(NULL);
        int arg_count = node->call.args ? node->call.args->count : 0;
        if (!promise || (arg_count && !(promise->args = calloc((size_t)arg_count, sizeof(Value))))) {
            free(promise);
            fprintf(stderr, "Error: unable to create async function task\n");
            return result;
        }
        promise->function_node = func->func_val.node;
        promise->closure = func->func_val.closure;
        promise->arg_count = arg_count;
        for (int i = 0; i < arg_count; i++) {
            promise->args[i] = evaluate_expr(node->call.args->nodes[i], env);
        }
        result.type = VALUE_TYPE_PROMISE;
        result.ptr_val = promise;
        return result;
    }

    /* open(path) reads and closes the file before returning its contents. */
    if (strcmp(func_name, "open") == 0) {
        if (!node->call.args || (node->call.args->count != 1 && node->call.args->count != 2)) {
            fprintf(stderr, "Error: open() expects a path and an optional read mode\n");
            result.type = 2;
            result.string_val = strdup("");
            return result;
        }
        Value path = evaluate_expr(node->call.args->nodes[0], env);
        if (path.type != 2 || !path.string_val) {
            fprintf(stderr, "Error: open() path must be a string\n");
            result.type = 2;
            result.string_val = strdup("");
            return result;
        }
        const char* mode = "rb";
        if (node->call.args->count == 2) {
            Value requested_mode = evaluate_expr(node->call.args->nodes[1], env);
            if (requested_mode.type != 2 || !requested_mode.string_val ||
                (strcmp(requested_mode.string_val, "r") != 0 &&
                 strcmp(requested_mode.string_val, "rt") != 0 &&
                 strcmp(requested_mode.string_val, "rb") != 0)) {
                fprintf(stderr, "Error: open() currently supports read-only modes: r, rt, rb\n");
                result.type = 2;
                result.string_val = strdup("");
                return result;
            }
            mode = requested_mode.string_val;
        }
        FILE* file = fopen(path.string_val, mode);
        if (!file) {
            perror(path.string_val);
            result.type = 2;
            result.string_val = strdup("");
            return result;
        }
        if (fseek(file, 0, SEEK_END) != 0) {
            fclose(file);
            result.type = 2;
            result.string_val = strdup("");
            return result;
        }
        long length = ftell(file);
        if (length < 0 || fseek(file, 0, SEEK_SET) != 0) {
            fclose(file);
            result.type = 2;
            result.string_val = strdup("");
            return result;
        }
        result.string_val = malloc((size_t)length + 1);
        if (!result.string_val) { fclose(file); return result; }
        size_t read_count = fread(result.string_val, 1, (size_t)length, file);
        fclose(file);
        result.string_val[read_count] = '\0';
        result.type = 2;
        return result;
    }

    if (strcmp(func_name, "type_of") == 0 && node->call.args && node->call.args->count == 1) {
        Value value = evaluate_expr(node->call.args->nodes[0], env);
        const char* name = value.type == 0 ? "int" : value.type == 1 ? "float" :
                           value.type == 2 ? "string" : value.type == 3 ? "bool" :
                           value.type == 8 ? "array" : value.type == VALUE_TYPE_DICT ? "dict" :
                           value.type == 4 || value.type == 9 ? "function" : "unknown";
        result.type = 2;
        result.string_val = strdup(name);
        return result;
    }
    
    if (func && func->type == 4) {
        Environment* func_env = create_env(func->func_val.closure);
        
        if (node->call.args && func->func_val.node->function.params) {
            for (int i = 0; i < node->call.args->count && i < func->func_val.node->function.params->count; i++) {
                Value arg_val = evaluate_expr(node->call.args->nodes[i], env);
                ASTNode* param = func->func_val.node->function.params->nodes[i];
                env_set(func_env, param->identifier.name, arg_val);
            }
        }
        
        for (int i = 0; i < func->func_val.node->function.body->count; i++) {
            ASTNode* stmt = func->func_val.node->function.body->nodes[i];
            if (stmt->type == NODE_RETURN) {
                result = evaluate_expr(stmt->return_stmt.value, func_env);
                break;
            } else {
                int rv = evaluate_statement(stmt, func_env, NULL);
                if (rv == 1) { result = g_return_value; break; }
            }
        }
        /* Ne pas libérer func_env si une lambda est retournée : elle capture cet env */
        if (result.type != 9) free(func_env);
    } 
    else if (func && func->type == 5) {
        int arg_count = node->call.args ? node->call.args->count : 0;
        Value* args = malloc(arg_count * sizeof(Value));
        for (int i = 0; i < arg_count; i++) {
            args[i] = evaluate_expr(node->call.args->nodes[i], env);
        }
        result = call_c_function_ffi(func, args, arg_count);
        free(args);
    } 
    // Gestion des lambdas
    else if (func && func->type == 9) {
        // Une lambda est un Value avec type 9 contenant un node lambda
        ASTNode* lambda_node = func->lambda_val.node;
        
        if (lambda_node && lambda_node->type == NODE_LAMBDA) {
            Environment* lambda_env = create_env(func->lambda_val.closure);
            
            // Passage des paramètres
            if (node->call.args && lambda_node->lambda.params) {
                for (int i = 0; i < node->call.args->count && 
                           i < lambda_node->lambda.params->count; i++) {
                    Value arg_val = evaluate_expr(node->call.args->nodes[i], env);
                    ASTNode* param = lambda_node->lambda.params->nodes[i];
                    env_set(lambda_env, param->identifier.name, arg_val);
                }
            }
            
            /* Exécution du corps de la lambda */
            for (int i = 0; i < lambda_node->lambda.body->count; i++) {
                ASTNode* stmt = lambda_node->lambda.body->nodes[i];
                if (stmt->type == NODE_RETURN) {
                    result = evaluate_expr(stmt->return_stmt.value, lambda_env);
                    break;
                } else {
                    int rv = evaluate_statement(stmt, lambda_env, NULL);
                    if (rv == 1) { result = g_return_value; break; }
                }
            }
            free(lambda_env);
        } else {
            fprintf(stderr, "Error: Lambda value corrupted\n");
            result.type = 0;
            result.int_val = 0;
        }
    }
    else if (strcmp(func_name, "print") == 0) {
        if (node->call.args && node->call.args->count > 0) {
            Value arg = evaluate_expr(node->call.args->nodes[0], env);
            print_value(arg, 0);
        }
        result.type = 0;
        result.int_val = 0;
    } 
    else if (strcmp(func_name, "println") == 0) {
        if (node->call.args && node->call.args->count > 0) {
            Value arg = evaluate_expr(node->call.args->nodes[0], env);
            print_value(arg, 1);
        } else {
            printf("\n");
        }
        result.type = 0;
        result.int_val = 0;
    } 
    else {
        fprintf(stderr, "Error: Undefined function '%s'\n", func_name);
        result.type = 0;
        result.int_val = 0;
    }
    break;
}
        
        default:
            break;
    }
    
    return result;
}
int evaluate_statement(ASTNode* node, Environment* env, char* current_file) {
    switch (node->type) {
        case NODE_PROGRAM: {
            ASTNodeList* statements = node->program.statements;
            if (!statements) return 0;
            for (int i = 0; i < statements->count; i++) {
                int status = evaluate_statement(statements->nodes[i], env, current_file);
                if (status != 0) return status;
            }
            return 0;
        }
        case NODE_WITH: {
            Value resource = evaluate_expr(node->with_stmt.resource, env);
            Environment* scope = create_env(env);
            env_set(scope, node->with_stmt.name, resource);
            int status = evaluate_statement(node->with_stmt.body, scope, current_file);
            free(scope);
            return status;
        }
        case NODE_LET:
        case NODE_CONST: {
            Value val = evaluate_expr(node->var_decl.value, env);
            env_set(env, node->var_decl.name, val);
            return 0;
        }
        
        case NODE_RETURN: {
            g_return_value = evaluate_expr(node->return_stmt.value, env);
            return 1;  /* retourne 1 pour indiquer un return */
        }
        
        case NODE_IF: {
    Value cond = evaluate_expr(node->if_stmt.condition, env);
    if (cond.type == 3 && cond.bool_val) {
        for (int i = 0; i < node->if_stmt.then_branch->count; i++) {
            int ret = evaluate_statement(node->if_stmt.then_branch->nodes[i], env, current_file);
            if (ret == 1) return 1;
            if (ret == 2) return 2;
            if (ret == 3) return 3; // <-- AJOUT POUR PROPAGER LE BREAK (EVAL_BREAK)
        }
    } else if (node->if_stmt.else_branch) {
        for (int i = 0; i < node->if_stmt.else_branch->count; i++) {
            int ret = evaluate_statement(node->if_stmt.else_branch->nodes[i], env, current_file);
            if (ret == 1) return 1;
            if (ret == 2) return 2;
            if (ret == 3) return 3; // <-- AJOUT POUR PROPAGER LE BREAK (EVAL_BREAK)
        }
    }
    return 0;
}

        
        // Structure pour stocker les contextes de saut

case NODE_NNL: {
    // Créer un nouveau contexte
    NnlContext* ctx = malloc(sizeof(NnlContext));
    ctx->label = node->nnl_stmt.label;
    ctx->next = nnl_stack;
    
    // Sauvegarder le contexte
    if (setjmp(ctx->env) == 0) {
        // Premier passage
        nnl_stack = ctx;
        
        // Exécuter le corps
        for (int i = 0; i < node->nnl_stmt.body->count; i++) {
            int ret = evaluate_statement(node->nnl_stmt.body->nodes[i], env, current_file);
            if (ret == 1) { // return
                // Nettoyer la pile
                nnl_stack = ctx->next;
                free(ctx);
                return 1;
            }
        }
        
        // Nettoyer
        nnl_stack = ctx->next;
        free(ctx);
    } else {
        // Retour après longjmp
        Value val = ctx->return_value;
        nnl_stack = ctx->next;
        free(ctx);
        
        // Si c'est un return, propager
        return 1;
    }
    return 0;
}
// Structure pour les exceptions
case NODE_TRY: {
    ExceptionContext ctx;
    ctx.is_thrown = 0;
    ctx.error.type = 0;
    ctx.error.int_val = 0;
    
    ExceptionContext* old_ctx = current_exception;
    current_exception = &ctx;
    
    if (setjmp(ctx.env) == 0) {
        // Exécuter le bloc try
        for (int i = 0; i < node->try_stmt.try_body->count; i++) {
            int ret = evaluate_statement(node->try_stmt.try_body->nodes[i], env, current_file);
            if (ret == 1) {
                current_exception = old_ctx;
                return 1;
            }
        }
    } else {
        // Exception attrapée
        if (node->try_stmt.catch_block) {
            ASTNode* catch_node = node->try_stmt.catch_block;
            env_set(env, catch_node->catch_block.error_var, ctx.error);
            for (int i = 0; i < catch_node->catch_block.body->count; i++) {
                evaluate_statement(catch_node->catch_block.body->nodes[i], env, current_file);
            }
        }
    }
    
    // Finally block
    if (node->try_stmt.finally_block) {
        for (int i = 0; i < node->try_stmt.finally_block->finally_block.body->count; i++) {
            evaluate_statement(node->try_stmt.finally_block->finally_block.body->nodes[i], env, current_file);
        }
    }
    
    current_exception = old_ctx;
    
    // Si l'exception n'a pas été attrapée, la propager
    if (ctx.is_thrown && !node->try_stmt.catch_block) {
        if (current_exception) {
            current_exception->is_thrown = 1;
            current_exception->error = ctx.error;
            longjmp(current_exception->env, 1);
        }
    }
    
    return 0;
}

case NODE_THROW: {
    Value error = evaluate_expr(node->throw_stmt.value, env);
    if (current_exception) {
        current_exception->is_thrown = 1;
        current_exception->error = error;
        longjmp(current_exception->env, 1);
    } else {
        fprintf(stderr, "Uncaught exception: ");
        print_value(error, 1);
        exit(1);
    }
    return 0;
}

case NODE_JMP: {
    char* label = node->jmp_stmt.label;
    NnlContext* ctx = find_nnl_context(label);
    
    if (ctx) {
        // Stocker la valeur de retour
        if (node->jmp_stmt.value) {
            ctx->return_value = evaluate_expr(node->jmp_stmt.value, env);
        } else {
            ctx->return_value = (Value){.type = 0, .int_val = 0};
        }
        
        // Sauter
        longjmp(ctx->env, 1);
    } else {
        fprintf(stderr, "Error: No nnl context for label '%s'\n", label);
    }
    return 0;
}
        #define EVAL_RETURN 1
#define EVAL_CONTINUE 2
#define EVAL_BREAK 3

case NODE_WHILE: {
    while (1) {
        Value cond = evaluate_expr(node->while_stmt.condition, env);
        if (cond.type != 3 || !cond.bool_val) break;
        
        for (int i = 0; i < node->while_stmt.body->count; i++) {
            int ret = evaluate_statement(node->while_stmt.body->nodes[i], env, current_file);
            if (ret == EVAL_RETURN) return EVAL_RETURN;
            if (ret == EVAL_BREAK) goto while_end;
            if (ret == EVAL_CONTINUE) break;  // continue l'itération suivante
        }
    }
    while_end:
    return 0;
}

case NODE_BREAK:
    return EVAL_BREAK;

case NODE_CONTINUE:
    return EVAL_CONTINUE;

        
        case NODE_MUTS: {
            Value val = evaluate_expr(node->muts_decl.value, env);
            env_set(env, node->muts_decl.name, val);
            return 0;
        }
        case NODE_LOOP: {
            while (1) {
                for (int i = 0; i < node->loop_stmt.body->count; i++) {
                    int ret = evaluate_statement(node->loop_stmt.body->nodes[i], env, current_file);
                    if (ret == 1) return 1;
                    if (ret == 2) break;
                }
            }
            return 0;
        }
        
        case NODE_FOR: {
            // Initialisation
            if (node->for_range.start) {
                evaluate_statement(node->for_range.start, env, current_file);
            }
            
            // Boucle
            while (1) {
                if (node->for_range.end) {
                    Value cond = evaluate_expr(node->for_range.end, env);
                    if (cond.type != 3 || !cond.bool_val) break;
                }
                
                for (int i = 0; i < node->for_range.body->count; i++) {
                    int ret = evaluate_statement(node->for_range.body->nodes[i], env, current_file);
                    if (ret == 1) return 1;
                    if (ret == 2) return 0;
                }
                
                // Incrémentation
                if (node->for_range.var) {
                    // L'incrémentation est déjà dans le corps de la boucle
                }
            }
            return 0;
        }
        
case NODE_FOR_IN: {
    Value collection = evaluate_expr(node->for_in.collection, env);
    
    if (collection.type == 8) {  // Tableau
        for (int idx = 0; idx < collection.array_val.count; idx++) {
            Value elem = evaluate_expr(collection.array_val.elements->nodes[idx], env);
            Environment* loop_env = create_env(env);
            env_set(loop_env, node->for_in.var, elem);
            
            int should_break = 0;
            for (int i = 0; i < node->for_in.body->count; i++) {
                int ret = evaluate_statement(node->for_in.body->nodes[i], loop_env, current_file);
                if (ret == 1) { free(loop_env); return 1; }
                if (ret == 2) break;      // continue
                if (ret == 3) { should_break = 1; break; }  // break
            }
            free(loop_env);
            if (should_break) break;
        }
    }
    else if (collection.type == 10) {  // Dictionnaire
        for (int idx = 0; idx < collection.dict_val.count; idx++) {
            Value key = *(collection.dict_val.entries[idx].key);
            Value val = *(collection.dict_val.entries[idx].value);
            
            Environment* loop_env = create_env(env);
            env_set(loop_env, node->for_in.var, key);   // ou une paire key/value
            
            int should_break = 0;
            for (int i = 0; i < node->for_in.body->count; i++) {
                int ret = evaluate_statement(node->for_in.body->nodes[i], loop_env, current_file);
                if (ret == 1) { free(loop_env); return 1; }
                if (ret == 2) break;
                if (ret == 3) { should_break = 1; break; }
            }
            free(loop_env);
            if (should_break) break;
        }
    }
    else if (collection.type == 2) {  // String - itérer sur les caractères
        char* str = collection.string_val;
        for (int idx = 0; str[idx]; idx++) {
            Value char_val;
            char_val.type = 2;
            char_val.string_val = malloc(2);
            char_val.string_val[0] = str[idx];
            char_val.string_val[1] = '\0';
            
            Environment* loop_env = create_env(env);
            env_set(loop_env, node->for_in.var, char_val);
            
            int should_break = 0;
            for (int i = 0; i < node->for_in.body->count; i++) {
                int ret = evaluate_statement(node->for_in.body->nodes[i], loop_env, current_file);
                if (ret == 1) { free(char_val.string_val); free(loop_env); return 1; }
                if (ret == 2) break;
                if (ret == 3) { should_break = 1; break; }
            }
            free(char_val.string_val);
            free(loop_env);
            if (should_break) break;
        }
    }
    return 0;
}
        
case NODE_MATCH: {
    Value target = evaluate_expr(node->match_stmt.value, env);
    for (int i = 0; i < node->match_stmt.cases->count; i++) {
        ASTNode* case_node = node->match_stmt.cases->nodes[i];
        if (case_node->type == NODE_MATCH_CASE) {
            ASTNode* pattern_node = case_node->match_case.pattern;

            // Créer un environnement temporaire pour isoler les variables capturées (ex: lt port)
            Environment* match_env = create_env(env);

            // Appel de notre nouvelle logique de pattern matching
            if (match_pattern(pattern_node, target, match_env)) {
                
                void* action_ptr = case_node->match_case.value;
                ASTNodeList* block = (ASTNodeList*)action_ptr;
                
                // Exécuter chaque ligne du bloc avec l'environnement contenant les variables capturées
                for (int j = 0; j < block->count; j++) {
                    evaluate_statement(block->nodes[j], match_env, current_file);
                }
                
                free(match_env);
                return 0; // On quitte le match après la première correspondance
            }
            
            // Si ça ne matche pas, on détruit l'environnement temporaire
            free(match_env);
        }
    }
    return 0;
}

        
        case NODE_UNSAFE: {
            for (int i = 0; i < node->unsafe_block.body->count; i++) {
                int ret = evaluate_statement(node->unsafe_block.body->nodes[i], env, current_file);
                if (ret == 1) return 1;
                if (ret == 2) return 2;
            }
            return 0;
        }
        
        case NODE_IMPORT: {
            ModuleRegistry* reg = get_module_registry();
            LoadedModule* module = load_module(
                reg,
                env,
                current_file,
                node->import.path,
                node->import.alias,
                node->import.constraints
            );
            
            if (module) {
               // Charger les impl spécifiées si la liste n'est pas vide
               if (node->import.impl_list && node->import.impl_list->count > 0) {
                   for (int i = 0; i < node->import.impl_list->count; i++) {
                       ASTNode* impl_item = node->import.impl_list->nodes[i];
                       if (impl_item && impl_item->type == NODE_IDENTIFIER) {
                           const char* impl_name = impl_item->identifier.name;
                            
                           // Chercher l'impl dans le module chargé
                           ASTNode* impl_node = find_impl(impl_name);
                           if (impl_node) {
                               // L'impl est déjà dans la table globale
                               // Rien à faire, il est automatiquement disponible
                           } else {
                               fprintf(stderr, "Warning: impl %s not found in module %s\n", 
                                   impl_name, node->import.path);
                           }
                       }
                   }
               }
               return 0;
           } else {
               fprintf(stderr, "Failed to load module: %s\n", node->import.path);
               return 0;
           }
        }
        
        case NODE_EXPR_STMT: {
            evaluate_expr(node->expr_stmt.expr, env);
            return 0;
        }
        
        default:
            return 0;
    }
}
struct InterpreterSession {
    Environment* global;
    ASTNode** programs;
    size_t program_count;
    size_t program_capacity;
};

static Environment* create_global_environment(void) {
    Environment* global = create_env(NULL);
    if (!global) return NULL;

    init_interpreter();
    register_native_c_functions(global);
    register_net_functions(global);
    register_gpm_functions(global);

    ModuleRegistry* reg = get_module_registry();
    char* builtin_path = resolve_module_path(NULL, "__builtin__");
    if (!builtin_path) builtin_path = resolve_module_path(NULL, "./lib/__builtin__");

    if (builtin_path) {
        LoadedModule* builtin = load_module(reg, global, builtin_path, "__builtin__", NULL, NULL);
        if (builtin && builtin->env) {
            for (int i = 0; i < builtin->env->var_count; i++) {
                env_set(global, builtin->env->vars[i].name, builtin->env->vars[i].value);
            }
        }
        free(builtin_path);
    }

    Value global_args_val = {0};
    global_args_val.type = 8;
    global_args_val.array_val.count = goscript_argc;
    if (goscript_argc > 0) {
        ASTNodeList* args_list = create_node_list();
        for (int i = 0; i < goscript_argc; i++) {
            add_to_node_list(args_list, create_string_node(goscript_argv[i]));
        }
        global_args_val.array_val.elements = args_list;
    }
    env_set(global, "ARGV", global_args_val);
    return global;
}

InterpreterSession* interpreter_session_create(void) {
    InterpreterSession* session = calloc(1, sizeof(*session));
    if (!session) return NULL;
    session->global = create_global_environment();
    if (!session->global) {
        free(session);
        return NULL;
    }
    return session;
}

static Value execute_goscript_callback(Value callback) {
    Value result = {0};
    Environment* closure = NULL;
    ASTNodeList* body = NULL;

    if (callback.type == 4 && callback.func_val.node) {
        closure = callback.func_val.closure;
        body = callback.func_val.node->function.body;
    } else if (callback.type == 9 && callback.lambda_val.node &&
               callback.lambda_val.node->type == NODE_LAMBDA) {
        closure = callback.lambda_val.closure;
        body = callback.lambda_val.node->lambda.body;
    } else {
        return result;
    }

    Environment* callback_env = create_env(closure);
    if (!callback_env) return result;
    for (int i = 0; body && i < body->count; i++) {
        ASTNode* statement = body->nodes[i];
        if (statement->type == NODE_RETURN) {
            result = evaluate_expr(statement->return_stmt.value, callback_env);
            break;
        }
        int status = evaluate_statement(statement, callback_env, NULL);
        if (status == 1) {
            result = g_return_value;
            break;
        }
        if (status == 2) break;
    }
    free_env(callback_env);
    return result;
}

int invoke_goscript_callback(void* module_context, void* callback) {
    GsCallbackHandle* handle = callback;
    if (!module_context || !handle || handle->owner != module_context) return 0;
    execute_goscript_callback(handle->callback);
    return 1;
}


static void execute_program_in_session(InterpreterSession* session, ASTNode* program,
                                       char* current_file, int invoke_main) {
    Environment* global = session->global;
    ASTNodeList* statements = program->program.statements;

    for (int i = 0; i < statements->count; i++) {
        ASTNode* stmt = statements->nodes[i];
        if (stmt->type == NODE_FUNCTION || stmt->type == NODE_PUBLIC_FUNCTION ||
            stmt->type == NODE_ASYNC_FUNCTION) {
            Value func_val = {0};
            func_val.type = 4;
            func_val.func_val.node = stmt;
            func_val.func_val.closure = global;
            env_set(global, stmt->function.name, func_val);
        }
    }

    for (int i = 0; i < statements->count; i++) {
        ASTNode* stmt = statements->nodes[i];
        if (stmt->type == NODE_STRUCT) {
            Value struct_val = {0};
            struct_val.type = 6;
            struct_val.struct_val.struct_name = strdup(stmt->struct_def.name);
            struct_val.struct_val.fields = NULL;
            struct_val.struct_val.field_count = 0;
            env_set(global, stmt->struct_def.name, struct_val);
        }
    }

    for (int i = 0; i < statements->count; i++) {
        ASTNode* stmt = statements->nodes[i];
        if (stmt->type == NODE_IMPL) register_impl(stmt->impl.name, stmt, global);
    }

    for (int i = 0; i < statements->count; i++) {
        ASTNode* stmt = statements->nodes[i];
        if (stmt->type == NODE_IMPORT) {
            evaluate_statement(stmt, global, current_file);
        }
    }

    ASTNode* main_func = NULL;
    if (invoke_main) {
        for (int i = 0; i < statements->count; i++) {
            ASTNode* stmt = statements->nodes[i];
            if (stmt->type == NODE_FUNCTION && strcmp(stmt->function.name, "main") == 0) {
                main_func = stmt;
                break;
            }
        }
    }

    if (main_func) {
        Environment* main_env = create_env(global);
        for (int i = 0; i < main_func->function.body->count; i++) {
            int ret = evaluate_statement(main_func->function.body->nodes[i], main_env, NULL);
            if (ret) break;
        }
        free_env(main_env);
        return;
    }

    for (int i = 0; i < statements->count; i++) {
        ASTNode* stmt = statements->nodes[i];
        switch (stmt->type) {
            case NODE_FUNCTION:
            case NODE_PUBLIC_FUNCTION:
            case NODE_ASYNC_FUNCTION:
            case NODE_STRUCT:
            case NODE_IMPL:
            case NODE_IMPORT:
                break;
            default:
                evaluate_statement(stmt, global, NULL);
                break;
        }
    }
}

int interpreter_session_execute(InterpreterSession* session, ASTNode* program, char* current_file) {
    if (!session || !session->global || !program || program->type != NODE_PROGRAM) return 1;

    if (session->program_count == session->program_capacity) {
        size_t capacity = session->program_capacity ? session->program_capacity * 2 : 8;
        ASTNode** programs = realloc(session->programs, capacity * sizeof(*programs));
        if (!programs) return 1;
        session->programs = programs;
        session->program_capacity = capacity;
    }
    session->programs[session->program_count++] = program;
    execute_program_in_session(session, program, current_file, 0);
    return 0;
}

static void clear_interpreter_session(InterpreterSession* session) {
    free_env(session->global);
    session->global = NULL;

    free_impl_table();
    free_module_registry(module_registry);
    module_registry = NULL;

    for (size_t i = 0; i < session->program_count; i++) {
        free_ast(session->programs[i]);
    }
    free(session->programs);
    session->programs = NULL;
    session->program_count = 0;
    session->program_capacity = 0;
}

int interpreter_session_reset(InterpreterSession* session) {
    if (!session) return 1;
    clear_interpreter_session(session);
    session->global = create_global_environment();
    return session->global ? 0 : 1;
}

void interpreter_session_destroy(InterpreterSession* session) {
    if (!session) return;
    clear_interpreter_session(session);
    free(session);
}

void init_interpreter(void) {
    init_libc();
}

void interpret_program(ASTNode* program) {
    if (!program || program->type != NODE_PROGRAM) return;
    InterpreterSession* session = interpreter_session_create();
    if (!session) {
        fprintf(stderr, "Error: could not initialize interpreter session\n");
        return;
    }
    execute_program_in_session(session, program, goscript_current_file, 1);
    interpreter_session_destroy(session);
}
// ==================== NETTOYAGE DE LA MÉMOIRE ====================

void free_impl_table() {
    for (int i = 0; i < impl_count; i++) {
        free(impl_table[i].struct_name);
    }
    free(impl_table);
    impl_table = NULL;
    impl_count = 0;
    impl_capacity = 0;
}
