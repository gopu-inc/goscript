#ifndef GOSCRIPT_NATIVE_MODULE_H
#define GOSCRIPT_NATIVE_MODULE_H

#include <stddef.h>
#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

#define GOSCRIPT_MODULE_ABI_VERSION 1u
#define GOSCRIPT_MODULE_INIT_SYMBOL "goscript_module_init"

typedef enum {
    GS_TYPE_INT32 = 0,
    GS_TYPE_FLOAT = 1,
    GS_TYPE_DOUBLE = 2,
    GS_TYPE_STRING = 3,
    GS_TYPE_VOID = 4,
    GS_TYPE_BOOL = 5,
    GS_TYPE_POINTER = 6,
    GS_TYPE_CALLBACK = 7
} GsType;

typedef struct {
    uint32_t abi_version;
    uint32_t struct_size;
    int (*register_function)(void *module_context,
                             const char *name,
                             void *function,
                             GsType return_type,
                             size_t argument_count,
                             const GsType *argument_types);
    int (*invoke_callback)(void *module_context, void *callback);
} GsModuleAPI;

typedef int (*GsModuleInitFn)(const GsModuleAPI *api, void *module_context);

#ifdef __cplusplus
}
#endif

#endif
