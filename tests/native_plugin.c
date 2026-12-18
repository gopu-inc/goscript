#include "cgoscript.h"

#include <stdbool.h>

static int32_t add(int32_t left, int32_t right) {
    return left + right;
}

static const char* greeting(void) {
    return "bonjour depuis C";
}

static int32_t token = 42;
static const GsModuleAPI* saved_api;
static void* saved_context;

static void* create_token(void) {
    return &token;
}

static int32_t read_token(void* value) {
    return value ? *(int32_t*)value : 0;
}

static bool is_even(int32_t value) {
    return value % 2 == 0;
}

static void trigger_callback(void* callback) {
    if (saved_api && saved_api->invoke_callback) {
        saved_api->invoke_callback(saved_context, callback);
    }
}

int goscript_module_init(const GsModuleAPI *api, void *module_context) {
    if (!api || api->abi_version != GOSCRIPT_MODULE_ABI_VERSION ||
        api->struct_size < sizeof(GsModuleAPI) || !api->register_function) {
        return 1;
    }
    saved_api = api;
    saved_context = module_context;

    const GsType argument_types[] = {GS_TYPE_INT32, GS_TYPE_INT32};
    if (!api->register_function(module_context, "add", (void*)add,
                                GS_TYPE_INT32, 2, argument_types)) return 1;
    if (!api->register_function(module_context, "greeting", (void*)greeting,
                                GS_TYPE_STRING, 0, NULL)) return 1;
    if (!api->register_function(module_context, "create_token", (void*)create_token,
                                GS_TYPE_POINTER, 0, NULL)) return 1;
    if (!api->register_function(module_context, "is_even", (void*)is_even,
                                GS_TYPE_BOOL, 1, argument_types)) return 1;
    const GsType callback_argument[] = {GS_TYPE_CALLBACK};
    if (!api->register_function(module_context, "trigger_callback",
                                (void*)trigger_callback, GS_TYPE_VOID, 1,
                                callback_argument)) return 1;

    const GsType pointer_argument[] = {GS_TYPE_POINTER};
    return api->register_function(module_context, "read_token", (void*)read_token,
                                  GS_TYPE_INT32, 1, pointer_argument) ? 0 : 1;
}
