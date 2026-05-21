#include "fastclaw/fastclaw.h"
#include <stdlib.h>
#include <string.h>
#include <stdio.h>

#if defined(_WIN32)
#  include <windows.h>
#else
#  include <dlfcn.h>
#endif

void* ex_plugin_load(const char* path) {
    if (!path) return NULL;
#if defined(_WIN32)
    HMODULE mod = LoadLibraryA(path);
    return (void*)mod;
#else
    void* handle = dlopen(path, RTLD_NOW | RTLD_LOCAL);
    if (!handle) {
        ex_log(EX_LOG_ERROR, "plugin load failed: %s", dlerror());
    }
    return handle;
#endif
}

void ex_plugin_unload(void* handle) {
    if (!handle) return;
#if defined(_WIN32)
    FreeLibrary((HMODULE)handle);
#else
    dlclose(handle);
#endif
}

int (*ex_plugin_symbol(void* handle, const char* name))(void) {
    if (!handle || !name) return NULL;
#if defined(_WIN32)
    FARPROC proc = GetProcAddress((HMODULE)handle, name);
    return (int (*)(void))proc;
#else
    /* dlsym returns void*, but POSIX guarantees it can hold function pointers.
     * Use memcpy to avoid ISO C pedantic warnings about object->func ptr cast. */
    union { void* obj; int (*func)(void); } u;
    u.obj = dlsym(handle, name);
    return u.func;
#endif
}
