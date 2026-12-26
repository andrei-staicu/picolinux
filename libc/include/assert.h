#pragma once
#ifdef __cplusplus
extern "C" {
#endif
void __assert(const char *, int, const char *);
#ifdef __cplusplus
}
#endif
#ifdef NDEBUG
#define assert(x) ((void)0)
#else
#define assert(x) ((x) ? (void)0 : __assert(__FILE__, __LINE__, #x))
#endif
