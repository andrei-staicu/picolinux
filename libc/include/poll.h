#pragma once
struct pollfd { int fd; short events, revents; };
#define POLLIN 1
#define POLLOUT 4
#define POLLHUP 16
#ifdef __cplusplus
extern "C" {
#endif
int poll(void *, unsigned int, int);
#ifdef __cplusplus
}
#endif
