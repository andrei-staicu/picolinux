#pragma once
#include <stddef.h>
#define EXIT_SUCCESS 0
#define EXIT_FAILURE 1
#define RAND_MAX 0x7fffffff
#ifdef __GNUC__
#define atof atof64
#define strtod strtod64
#endif
#ifdef __cplusplus
extern "C" {
#endif
void *malloc(size_t), *calloc(size_t, size_t), *realloc(void *, size_t); void free(void *);
void exit(int), abort(void); int atexit(void (*)(void)), system(const char *); char *getenv(const char *);
int atoi(const char *), abs(int), rand(void); void srand(unsigned int); double atof(const char *), strtod(const char *, char **); float strtof(const char *, char **);
long strtol(const char *, char **, int); unsigned long strtoul(const char *, char **, int);
void qsort(void *, size_t, size_t, int (*)(const void *, const void *)), *bsearch(const void *, const void *, size_t, size_t, int (*)(const void *, const void *));
#define atol(s) atoi(s)
#define labs(x) abs(x)
#ifdef __cplusplus
}
#endif
