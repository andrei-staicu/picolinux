#pragma once
#ifdef __GNUC__
typedef __builtin_va_list va_list;
#define va_start(a, l) __builtin_va_start(a, l)
#define va_arg(a, t) __builtin_va_arg(a, t)
#define va_end(a) __builtin_va_end(a)
#define va_copy(a, b) __builtin_va_copy(a, b)
#else
typedef char *va_list;
#define va_start(a, l) ((a) = (char *)&(l) + 4)
#define va_arg(a, t) (*(t *)(((a) += 4) - 4))
#define va_end(a) ((void)0)
#define va_copy(a, b) ((a) = (b))
#endif
