#pragma once
struct dirent { unsigned int d_ino; unsigned char d_type; char d_name[63]; }; typedef struct __dir DIR;
#define DT_DIR 4
#define DT_REG 8
#ifdef __cplusplus
extern "C" {
#endif
DIR *opendir(const char *); struct dirent *readdir(DIR *); int closedir(DIR *);
#ifdef __cplusplus
}
#endif
