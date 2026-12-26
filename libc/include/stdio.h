#pragma once
#include <stddef.h>
#include <stdarg.h>
#ifdef __GNUC__	/* a real compiler passes 64-bit doubles */
#define printf printf64
#define fprintf fprintf64
#define sprintf sprintf64
#define snprintf snprintf64
#define vprintf vprintf64
#define vfprintf vfprintf64
#define vsprintf vsprintf64
#define vsnprintf vsnprintf64
#define sscanf sscanf64
#define scanf scanf64
#define fscanf fscanf64
#endif
typedef struct __stream FILE;
#define EOF (-1)
#define BUFSIZ 256
#define SEEK_SET 0
#define SEEK_CUR 1
#define SEEK_END 2
#define _IOFBF 0
#define _IOLBF 1
#define _IONBF 2
#define stdin __file(0)
#define stdout __file(1)
#define stderr __file(2)
#ifdef __cplusplus
extern "C" {
#endif
FILE *__file(int);
int printf(const char *, ...);
int fprintf(FILE *, const char *, ...);
int sprintf(char *, const char *, ...);
int snprintf(char *, size_t, const char *, ...);
int vprintf(const char *, va_list);
int vfprintf(FILE *, const char *, va_list);
int vsprintf(char *, const char *, va_list);
int vsnprintf(char *, size_t, const char *, va_list);
int sscanf(const char *, const char *, ...);
int scanf(const char *, ...);
int fscanf(FILE *, const char *, ...);
FILE *fopen(const char *, const char *); FILE *fdopen(int, const char *); int fclose(FILE *), fflush(FILE *);
size_t fread(void *, size_t, size_t, FILE *), fwrite(const void *, size_t, size_t, FILE *);
int fgetc(FILE *), fputc(int, FILE *), fputs(const char *, FILE *), puts(const char *), putchar(int), getchar(void), ungetc(int, FILE *); char *fgets(char *, int, FILE *);
int fseek(FILE *, int, int), ftell(FILE *), feof(FILE *), ferror(FILE *), fileno(FILE *), setvbuf(FILE *, char *, int, size_t); void rewind(FILE *), clearerr(FILE *), perror(const char *);
int remove(const char *), rename(const char *, const char *);
#define getc(f) fgetc(f)
#define putc(c, f) fputc(c, f)
#define setbuf(f, b) setvbuf(f, b, (b) ? _IOFBF : _IONBF, BUFSIZ)
#ifdef __cplusplus
}
#endif
