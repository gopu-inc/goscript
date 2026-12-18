#include "interpreter.h"

ffi_type* get_ffi_type(char* type_name) {
    if (strcmp(type_name, "int") == 0 || strcmp(type_name, "i32") == 0) {
        return &ffi_type_sint32;
    } else if (strcmp(type_name, "float") == 0 || strcmp(type_name, "f32") == 0) {
        return &ffi_type_float;
    } else if (strcmp(type_name, "double") == 0 || strcmp(type_name, "f64") == 0) {
        return &ffi_type_double;
    } else if (strcmp(type_name, "string") == 0 || strcmp(type_name, "char*") == 0 ||
               strcmp(type_name, "pointer") == 0 || strcmp(type_name, "void*") == 0) {
        return &ffi_type_pointer;
    } else if (strcmp(type_name, "callback") == 0) {
        return &ffi_type_pointer;
    } else if (strcmp(type_name, "void") == 0) {
        return &ffi_type_void;
    } else if (strcmp(type_name, "bool") == 0) {
        return &ffi_type_sint8;
    }
    return &ffi_type_pointer;
}

int register_c_function_signature(Environment* env, const char* name, void* func_ptr,
                                  const char* ret_type, int arg_count,
                                  const char* const* arg_types) {
    if (!env || !name || !func_ptr || !ret_type || arg_count < 0 ||
        (arg_count > 0 && !arg_types)) {
        return 0;
    }

    Value func_val;
    memset(&func_val, 0, sizeof(func_val));
    func_val.type = 5;
    func_val.cfunc_val.func_ptr = func_ptr;
    func_val.cfunc_val.ret_is_string =
        strcmp(ret_type, "string") == 0 || strcmp(ret_type, "char*") == 0;
    func_val.cfunc_val.ret_type = get_ffi_type((char*)ret_type);
    func_val.cfunc_val.arg_count = arg_count;
    func_val.cfunc_val.name = strdup(name);
    func_val.cfunc_val.module_context = env;

    if (!func_val.cfunc_val.name) return 0;
    func_val.cfunc_val.arg_types = arg_count > 0
        ? malloc((size_t)arg_count * sizeof(ffi_type*))
        : NULL;
    func_val.cfunc_val.arg_is_callback = arg_count > 0
        ? calloc((size_t)arg_count, sizeof(unsigned char))
        : NULL;
    if (arg_count > 0 &&
        (!func_val.cfunc_val.arg_types || !func_val.cfunc_val.arg_is_callback)) {
        free(func_val.cfunc_val.arg_types);
        free(func_val.cfunc_val.arg_is_callback);
        free(func_val.cfunc_val.name);
        return 0;
    }

    for (int i = 0; i < arg_count; i++) {
        if (!arg_types[i]) {
            free(func_val.cfunc_val.arg_types);
            free(func_val.cfunc_val.name);
            return 0;
        }
        func_val.cfunc_val.arg_types[i] = get_ffi_type((char*)arg_types[i]);
        func_val.cfunc_val.arg_is_callback[i] =
            strcmp(arg_types[i], "callback") == 0;
    }

    int result = ffi_prep_cif(&func_val.cfunc_val.cif, FFI_DEFAULT_ABI, arg_count,
                 func_val.cfunc_val.ret_type, func_val.cfunc_val.arg_types);
    
    if (result != FFI_OK) {
        fprintf(stderr, "Error preparing CIF for function %s\n", name);
        free(func_val.cfunc_val.arg_types);
        free(func_val.cfunc_val.arg_is_callback);
        free(func_val.cfunc_val.name);
        return 0;
    }

    env_set(env, (char*)name, func_val);
    return 1;
}

void register_c_function(Environment* env, char* name, void* func_ptr, char* ret_type, int arg_count, ...) {
    if (arg_count < 0) {
        fprintf(stderr, "Warning: variadic function %s not supported via FFI\n", name);
        return;
    }

    const char** arg_types = arg_count > 0
        ? malloc((size_t)arg_count * sizeof(*arg_types))
        : NULL;
    if (arg_count > 0 && !arg_types) {
        fprintf(stderr, "Error allocating argument types for function %s\n", name);
        return;
    }

    va_list args;
    va_start(args, arg_count);
    for (int i = 0; i < arg_count; i++) {
        arg_types[i] = va_arg(args, const char*);
    }
    va_end(args);

    if (!register_c_function_signature(env, name, func_ptr, ret_type,
                                       arg_count, arg_types)) {
        fprintf(stderr, "Error registering C function %s\n", name);
    }
    free(arg_types);
}

void* load_c_library(char* path) {
    void* handle = dlopen(path, RTLD_LAZY);
    if (!handle) {
        fprintf(stderr, "Error loading library %s: %s\n", path, dlerror());
        return NULL;
    }
    return handle;
}

typedef union {
    int32_t int32_value;
    float float_value;
    double double_value;
    int8_t bool_value;
    void* pointer_value;
} FfiArgumentStorage;

static int prepare_ffi_argument(Value* argument, ffi_type* expected_type,
                                FfiArgumentStorage* storage, void** ffi_value) {
    if (expected_type == &ffi_type_sint32 || expected_type == &ffi_type_sint) {
        if (argument->type == 0) storage->int32_value = (int32_t)argument->int_val;
        else if (argument->type == 1) storage->int32_value = (int32_t)argument->float_val;
        else if (argument->type == 3) storage->int32_value = argument->bool_val != 0;
        else return 0;
        *ffi_value = &storage->int32_value;
        return 1;
    }
    if (expected_type == &ffi_type_float) {
        if (argument->type == 0) storage->float_value = (float)argument->int_val;
        else if (argument->type == 1) storage->float_value = (float)argument->float_val;
        else if (argument->type == 3) storage->float_value = argument->bool_val ? 1.0f : 0.0f;
        else return 0;
        *ffi_value = &storage->float_value;
        return 1;
    }
    if (expected_type == &ffi_type_double) {
        if (argument->type == 0) storage->double_value = (double)argument->int_val;
        else if (argument->type == 1) storage->double_value = argument->float_val;
        else if (argument->type == 3) storage->double_value = argument->bool_val ? 1.0 : 0.0;
        else return 0;
        *ffi_value = &storage->double_value;
        return 1;
    }
    if (expected_type == &ffi_type_sint8) {
        if (argument->type == 3) storage->bool_value = argument->bool_val != 0;
        else if (argument->type == 0) storage->bool_value = argument->int_val != 0;
        else if (argument->type == 1) storage->bool_value = argument->float_val != 0.0;
        else return 0;
        *ffi_value = &storage->bool_value;
        return 1;
    }
    if (expected_type == &ffi_type_pointer) {
        if (argument->type == 2) storage->pointer_value = argument->string_val;
        else if (argument->type == VALUE_TYPE_POINTER)
            storage->pointer_value = argument->ptr_val;
        else if (argument->type == 0 && argument->int_val == 0)
            storage->pointer_value = NULL;
        else if (argument->type == -1)
            storage->pointer_value = NULL;
        else return 0;
        *ffi_value = &storage->pointer_value;
        return 1;
    }
    if (expected_type == &ffi_type_void) {
        *ffi_value = NULL;
        return 0;
    }
    return 0;
}

void call_c_function(Value* cfunc, Value* args, int arg_count, Value* result) {
    if (cfunc->type != 5) {
        fprintf(stderr, "Not a C function\n");
        return;
    }
    
    if (arg_count != cfunc->cfunc_val.arg_count) {
        fprintf(stderr, "Error: function %s expects %d argument(s), got %d\n",
                cfunc->cfunc_val.name ? cfunc->cfunc_val.name : "(unknown)",
                cfunc->cfunc_val.arg_count, arg_count);
        return;
    }

    void** values = arg_count > 0 ? calloc((size_t)arg_count, sizeof(void*)) : NULL;
    FfiArgumentStorage* argument_storage = arg_count > 0
        ? calloc((size_t)arg_count, sizeof(*argument_storage))
        : NULL;
    void* ret_val = malloc(32);
    if ((arg_count > 0 && (!values || !argument_storage)) || !ret_val) {
        fprintf(stderr, "Error allocating FFI call storage\n");
        free(values);
        free(argument_storage);
        free(ret_val);
        return;
    }
    
    for (int i = 0; i < arg_count; i++) {
        if (cfunc->cfunc_val.arg_is_callback &&
            cfunc->cfunc_val.arg_is_callback[i]) {
            argument_storage[i].pointer_value = retain_goscript_callback(
                cfunc->cfunc_val.module_context, args[i]);
            if (!argument_storage[i].pointer_value) {
                fprintf(stderr, "Error: expected a Goscript function for callback argument %d\n",
                        i + 1);
                free(values);
                free(argument_storage);
                free(ret_val);
                return;
            }
            values[i] = &argument_storage[i].pointer_value;
        } else if (!prepare_ffi_argument(
                       &args[i], cfunc->cfunc_val.arg_types[i],
                       &argument_storage[i], &values[i])) {
            fprintf(stderr, "Error: argument %d has an incompatible FFI type\n",
                    i + 1);
            free(values);
            free(argument_storage);
            free(ret_val);
            return;
        }
    }
    
    ffi_call(&cfunc->cfunc_val.cif, FFI_FN(cfunc->cfunc_val.func_ptr), ret_val, values);
    
    if (cfunc->cfunc_val.ret_type == &ffi_type_sint32) {
        result->type = 0;
        result->int_val = *(int*)ret_val;
    } else if (cfunc->cfunc_val.ret_type == &ffi_type_float) {
        result->type = 1;
        result->float_val = *(float*)ret_val;
    } else if (cfunc->cfunc_val.ret_type == &ffi_type_double) {
        result->type = 1;
        result->float_val = *(double*)ret_val;
    } else if (cfunc->cfunc_val.ret_type == &ffi_type_pointer) {
        char* pointer_value = *(char**)ret_val;
        if (cfunc->cfunc_val.ret_is_string) {
            result->type = 2;
            result->string_val = pointer_value ? strdup(pointer_value) : strdup("");
        } else {
            result->type = VALUE_TYPE_POINTER;
            result->ptr_val = pointer_value;
        }
    } else if (cfunc->cfunc_val.ret_type == &ffi_type_sint8) {
        result->type = 3;
        result->bool_val = *(int8_t*)ret_val;
    } else {
        result->type = 0;
        result->int_val = 0;
    }
    
    free(values);
    free(argument_storage);
    free(ret_val);
}

Value call_c_function_ffi(Value* cfunc, Value* args, int arg_count) {
    Value result = {0};
    call_c_function(cfunc, args, arg_count, &result);
    return result;
}
