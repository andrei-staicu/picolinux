#pragma once
#define SIGINT 2
#define SIGKILL 9
#define SIGTERM 15
#define SIG_DFL ((void (*)(int))0)
#define SIG_IGN ((void (*)(int))1)
/* only SIG_DFL and SIG_IGN are possible here */
#ifdef __cplusplus
extern "C" {
#endif
void (*signal(int, void (*)(int)))(int); int kill(int, int);
#ifdef __cplusplus
}
#endif
