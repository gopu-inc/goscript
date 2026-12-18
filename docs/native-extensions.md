# Modules natifs C

Goscript peut charger des modules C partagés exportant
`goscript_module_init`. Le module est découvert dans `GOSCRIPT_NATIVE_PATH`
(répertoires séparés par `:`), puis dans `./modules`, `./lib` et les
répertoires d'installation Goscript. L'import d'un fichier `.gjs` existant
reste prioritaire.

Un module inclut `src/ffi/cgoscript.h`, vérifie la version de l'ABI, puis
enregistre ses fonctions pendant son initialisation :

```c
#include "cgoscript.h"

static int32_t add(int32_t a, int32_t b) {
    return a + b;
}

int goscript_module_init(const GsModuleAPI *api, void *module_context) {
    if (api->abi_version != GOSCRIPT_MODULE_ABI_VERSION) return 1;
    const GsType args[] = {GS_TYPE_INT32, GS_TYPE_INT32};
    return api->register_function(module_context, "add", (void *)add,
                                  GS_TYPE_INT32, 2, args) ? 0 : 1;
}
```

Compiler le module sous `native_test.so` dans un des répertoires de recherche.
Depuis le dépôt, utiliser `-Isrc/ffi` ; après installation, utiliser
`-I$PREFIX/include/goscript` :

```sh
cc -fPIC -shared -Isrc/ffi native_test.c -o native_test.so
```

Puis l'appeler depuis Goscript :

```gjs
import native_test as native
let total = native::add(20, 22)
```

Les types ABI disponibles sont `GS_TYPE_INT32`, `GS_TYPE_FLOAT`,
`GS_TYPE_DOUBLE`, `GS_TYPE_STRING`, `GS_TYPE_VOID`, `GS_TYPE_BOOL`,
`GS_TYPE_POINTER` et `GS_TYPE_CALLBACK`. Un argument callback reçoit une
fonction GoScript sans argument ; le module peut ensuite l'appeler via
`api->invoke_callback(module_context, callback)`. Le handle reste valide
jusqu'à la destruction de l'environnement du module.

Un module natif exécute du code machine avec les droits du processus Goscript :
ne charger que des bibliothèques de confiance.
