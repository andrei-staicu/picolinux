#pragma once
struct stat { unsigned int st_mode, st_size, st_mtime, st_ino, st_nlink; };
#define S_ISREG(m) (((m) & 0170000) == 0100000)
#define S_ISDIR(m) (((m) & 0170000) == 0040000)
#define S_ISCHR(m) (((m) & 0170000) == 0020000)
#ifdef __cplusplus
extern "C" {
#endif
int stat(const char *, struct stat *), mkdir(const char *, int);
#ifdef __cplusplus
}
#endif
