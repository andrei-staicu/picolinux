#pragma once
#include <stddef.h>
#define STDIN_FILENO 0
#define STDOUT_FILENO 1
#define STDERR_FILENO 2
typedef int ssize_t, pid_t, off_t;
#ifdef __cplusplus
extern "C" {
#endif
int close(int), read(int, void *, size_t), write(int, const void *, size_t), lseek(int, int, int), unlink(const char *), rmdir(const char *), chdir(const char *), isatty(int), getpid(void), usleep(unsigned int); unsigned int sleep(unsigned int); char *getcwd(char *, size_t);
long syscall(long, long, long, long, long, long, long);
#ifdef __cplusplus
}
#endif
