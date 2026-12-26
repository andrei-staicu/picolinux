#pragma once
#include <stddef.h>
typedef int time_t; typedef unsigned int clock_t;
#define CLOCKS_PER_SEC 1000
#ifdef __cplusplus
extern "C" {
#endif
time_t time(time_t *); clock_t clock(void);
#ifdef __cplusplus
}
#endif
