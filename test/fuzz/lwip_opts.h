/* the board's settings, with every packet in memory of its own, so that a step beside it is seen */
#include "../../boot/lwipopts.h"
#undef MEM_ALIGNMENT
#define MEM_ALIGNMENT 8
#define MEM_LIBC_MALLOC 1
#define MEMP_MEM_MALLOC 1
void *fz_malloc(size_t n); void *fz_calloc(size_t a, size_t b);
#define mem_clib_malloc fz_malloc
#define mem_clib_calloc fz_calloc
#define mem_clib_free free
#define CHECKSUM_CHECK_IP 0
#define CHECKSUM_CHECK_UDP 0
#define CHECKSUM_CHECK_TCP 0
#define CHECKSUM_CHECK_ICMP 0
#define LWIP_PLATFORM_ASSERT(x) do { fprintf(stderr, "lwIP: %s\n", x); abort(); } while (0)
#include <stdio.h>
#include <stdlib.h>
