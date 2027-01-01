#ifndef YUKUMO_PLATFORM_H
#define YUKUMO_PLATFORM_H

#include <stdint.h>

#ifdef _WIN32
#define WIN32_LEAN_AND_MEAN
#include <windows.h>

static inline uint64_t clock_ms(void){
    return GetTickCount64();
}

static inline void *host_symbol(const char *name){
    return (void *)GetProcAddress(GetModuleHandleW(NULL),name);
}

static inline void *wardrobe_symbol(void){
    HMODULE module=GetModuleHandleW(L"hunter_wardrobe.dll");
    return module?(void *)GetProcAddress(module,"hw_query_v1"):NULL;
}
#else
#include <dlfcn.h>
#include <time.h>

static inline uint64_t clock_ms(void){
    struct timespec now;
    clock_gettime(CLOCK_MONOTONIC,&now);
    return (uint64_t)now.tv_sec*1000u+(uint64_t)now.tv_nsec/1000000u;
}

static inline void *loaded_symbol(const char *library,const char *name){
    void *module=dlopen(library,RTLD_NOW|RTLD_NOLOAD);
    if(!module)return NULL;
    void *address=dlsym(module,name);
    dlclose(module);
    return address;
}

static inline void *host_symbol(const char *name){
#ifdef __ANDROID__
    // SDL loads the Relink host as libmain.so, which may be local to the app.
    void *address=loaded_symbol("libmain.so",name);
    if(address)return address;
#endif
    return dlsym(RTLD_DEFAULT,name);
}

static inline void *wardrobe_symbol(void){
    return loaded_symbol("libhunter_wardrobe.so","hw_query_v1");
}
#endif

#endif
