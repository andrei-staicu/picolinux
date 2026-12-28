/* A small fuzzer: changes inputs at random and keeps those that reach new places in the code (gcc -fsanitize-coverage=trace-pc).
 *   PROGRAM SECONDS [SEED] [FILE]     FILE: only this input, one that broke something: it is in crash.SEED then */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#include <time.h>
#include <unistd.h>
#include <fcntl.h>
int LLVMFuzzerInitialize(int *c, char ***v); int LLVMFuzzerTestOneInput(const uint8_t *d, size_t n);
extern const char *const seeds[]; extern const int seedlen[];
#define MAX 40000
static uint8_t seen[65536], now[65536]; static uintptr_t last; static uint32_t rnd = 1; static uint8_t cur[MAX]; static size_t curn; static char name[32]; static int busy;
#define NOSAN __attribute__((no_sanitize_address, no_sanitize_undefined, no_sanitize_coverage))
NOSAN void __sanitizer_cov_trace_pc(void) { uintptr_t p = (uintptr_t)__builtin_return_address(0); now[(p ^ last) & 65535] = 1; last = (p << 3) & 65535; }
static uint32_t r(uint32_t n) { rnd ^= rnd << 13; rnd ^= rnd >> 17; rnd ^= rnd << 5; return n ? rnd % n : 0; }
static void save(void) { int fd; if (!busy) return; fd = open(name, O_WRONLY | O_CREAT | O_TRUNC, 0644); if (write(fd, cur, curn) < 0) return; close(fd); fprintf(stderr, "the input is in %s\n", name); }
void __sanitizer_set_death_callback(void (*)(void));
static int one(void) { int i, hit = 0; memset(now, 0, sizeof now); last = 0; busy = 1; alarm(20); LLVMFuzzerTestOneInput(cur, curn); alarm(0); busy = 0; for (i = 0; i < 65536; i++) if (now[i] && !seen[i]) seen[i] = 1, hit++; return hit; }
static void late(int s) { fprintf(stderr, "FAIL it does not end\n"); save(); _exit(1); }
#include <signal.h>
int main(int c, char **v)
{
	static uint8_t *pool[20000]; static size_t len[20000]; int np = 0, i, k, places = 0; long n = 0; time_t end = time(NULL) + (c > 1 ? atoi(v[1]) : 10); static const uint32_t odd[] = { 0, 1, 2, 3, 4, 0x7f, 0x80, 0xff, 0x100, 0x7fff, 0x8000, 0xffff, 0x10000, 0x7fffffff, 0x80000000, 0xfffffff0, 0xffffffff };
	signal(SIGALRM, late); __sanitizer_set_death_callback(save); rnd = c > 2 ? atoi(v[2]) * 2654435761u | 1 : 1; snprintf(name, sizeof name, "crash.%s", c > 2 ? v[2] : "1"); LLVMFuzzerInitialize(&c, &v);
	if (c > 3) { FILE *f = fopen(v[3], "rb"); curn = fread(cur, 1, MAX, f); one(); fprintf(stderr, "ok    it came back\n"); return 0; }
	for (i = 0; seeds[i]; i++) { curn = seedlen[i] ? seedlen[i] : strlen(seeds[i]); memcpy(cur, seeds[i], curn); one(); pool[np] = malloc(curn + 1); memcpy(pool[np], cur, curn); len[np++] = curn; }
	while (time(NULL) < end) {
		k = r(np); curn = len[k]; memcpy(cur, pool[k], curn);
		for (i = 1 << r(5); i; i--) {
			size_t p = r(curn + 1), l = 1 + r(r(4) ? 8 : 64), q; uint32_t w = odd[r(sizeof odd / 4)];
			switch (r(9)) {
			case 0: if (p < curn) cur[p] ^= 1 << r(8); break;
			case 1: if (p < curn) cur[p] = r(256); break;
			case 2: l = 1 << r(3); if (p + l <= curn) memcpy(cur + p, &w, l); break;
			case 3: if (p + l <= curn) memmove(cur + p, cur + p + l, curn - p - l), curn -= l; break;
			case 4: case 5: if (curn + l < MAX) { memmove(cur + p + l, cur + p, curn - p); for (q = 0; q < l; q++) cur[p + q] = r(2) ? r(256) : p ? cur[p - 1] : 0; curn += l; } break;
			case 6: if (curn + l < MAX && curn > l) { static uint8_t t[64]; memcpy(t, cur + r(curn - l), l); memmove(cur + p + l, cur + p, curn - p); memcpy(cur + p, t, l); curn += l; } break;
			case 7: { int o = r(np); size_t a = r(len[o] + 1); q = len[o] - a; if (p + q < MAX) memcpy(cur + p, pool[o] + a, q), curn = p + q; break; }
			default: if (p < curn) cur[p] += r(2) ? 1 : -1;
			}
		}
		n++; if ((k = one())) { places += k; if (np < 20000) pool[np] = malloc(curn + 1), memcpy(pool[np], cur, curn), len[np++] = curn; }
	}
	printf("ok    %ld inputs, %d of them reached something new\n", n, np); return 0;
}
