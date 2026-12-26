/* Trains the digit recognizer and writes 8-bit weights to a header.
 *   gcc -O3 -march=native -ffast-math -fopenmp tools/digit_train.c -lm -o /tmp/train
 *   /tmp/train MNIST_DIR EPOCHS > user/digit_net.h
 * Network: 28x28 -> 8 maps 14x14 (5x5, stride 2) -> 16 maps 7x7 (5x5, stride 2) -> 10.
 * Data: MNIST (Y. LeCun, C. Cortes), with random rotation, scale, shear and shift. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <stdint.h>
#include <omp.h>
#define A 8
#define B 16
#define NW (A * 25 + A + B * A * 25 + B + 784 * 10 + 10)
#define K1 w
#define B1 (w + A * 25)
#define K2 (w + A * 26)
#define B2 (K2 + B * A * 25)
#define K3 (B2 + B)
#define B3 (K3 + 7840)
static float W[NW], M[NW], V[NW];
static uint8_t *tx, *ty, *ex, *ey;

static uint8_t *rd(const char *d, const char *f, int skip, int n)
{
	char p[512]; uint8_t *b = malloc(n); snprintf(p, sizeof p, "%s/%s", d, f);
	FILE *h = fopen(p, "rb"); if (!h) { perror(p); exit(1); }
	fseek(h, skip, 0); if (fread(b, 1, n, h) != (size_t)n) exit(1); fclose(h); return b;
}
struct act { float a[A][14 * 14], b[B][7 * 7], o[10]; };
/* padded 5x5 stride-2 convolution of one map into one map */
static void cv(const float *in, int n, const float *k, float *out)
{
	int m = n / 2;
	for (int y = 0; y < m; y++) for (int x = 0; x < m; x++) {
		float s = 0;
		for (int j = 0; j < 5; j++) { int yy = 2 * y + j - 2; if (yy < 0 || yy >= n) continue;
			for (int i = 0; i < 5; i++) { int xx = 2 * x + i - 2; if (xx >= 0 && xx < n) s += in[yy * n + xx] * k[j * 5 + i]; } }
		out[y * m + x] += s;
	}
}
static void cvb(const float *in, int n, const float *k, const float *go, float *gk, float *gi)
{
	int m = n / 2;
	for (int y = 0; y < m; y++) for (int x = 0; x < m; x++) {
		float g = go[y * m + x]; if (g == 0) continue;
		for (int j = 0; j < 5; j++) { int yy = 2 * y + j - 2; if (yy < 0 || yy >= n) continue;
			for (int i = 0; i < 5; i++) { int xx = 2 * x + i - 2; if (xx < 0 || xx >= n) continue;
				gk[j * 5 + i] += g * in[yy * n + xx]; if (gi) gi[yy * n + xx] += g * k[j * 5 + i]; } }
	}
}
static void fwd(const float *w, const float *x, struct act *t)
{
	for (int i = 0; i < A; i++) { for (int j = 0; j < 196; j++) t->a[i][j] = B1[i]; cv(x, 28, K1 + i * 25, t->a[i]); for (int j = 0; j < 196; j++) if (t->a[i][j] < 0) t->a[i][j] = 0; }
	for (int i = 0; i < B; i++) { for (int j = 0; j < 49; j++) t->b[i][j] = B2[i];
		for (int c = 0; c < A; c++) cv(t->a[c], 14, K2 + (i * A + c) * 25, t->b[i]); for (int j = 0; j < 49; j++) if (t->b[i][j] < 0) t->b[i][j] = 0; }
	for (int i = 0; i < 10; i++) { float s = B3[i]; for (int j = 0; j < 784; j++) s += K3[i * 784 + j] * t->b[0][j]; t->o[i] = s; }
}
static float step(const float *w, const float *x, int y, float *g_)
{
	struct act t, d; float p[10], m = -1e9, z = 0; memset(&d, 0, sizeof d); fwd(w, x, &t);
	for (int i = 0; i < 10; i++) if (t.o[i] > m) m = t.o[i];
	for (int i = 0; i < 10; i++) z += p[i] = expf(t.o[i] - m);
	{ float *w = g_, l = -logf(p[y] / z + 1e-9f); const float *q = W;
	for (int i = 0; i < 10; i++) { float g = p[i] / z - (i == y); B3[i] += g;
		for (int j = 0; j < 784; j++) K3[i * 784 + j] += g * t.b[0][j], d.b[0][j] += g * (q + (K3 - w))[i * 784 + j]; }
	for (int i = 0; i < B; i++) { for (int j = 0; j < 49; j++) if (t.b[i][j] <= 0) d.b[i][j] = 0; else B2[i] += d.b[i][j];
		for (int c = 0; c < A; c++) cvb(t.a[c], 14, q + (K2 - w) + (i * A + c) * 25, d.b[i], K2 + (i * A + c) * 25, d.a[c]); }
	for (int i = 0; i < A; i++) { for (int j = 0; j < 196; j++) if (t.a[i][j] <= 0) d.a[i][j] = 0; else B1[i] += d.a[i][j];
		cvb(x, 28, q + i * 25, d.a[i], K1 + i * 25, NULL); }
	return l; }
}
static float U(unsigned *s) { return rand_r(s) / (float)RAND_MAX * 2 - 1; }
static void warp(const uint8_t *in, float *out, unsigned *s, int aug)
{
	if (!aug) { for (int i = 0; i < 784; i++) out[i] = in[i] / 255.f; return; }
	float a = U(s) * .26f, sx = 1 + U(s) * .15f, sy = 1 + U(s) * .15f, sh = U(s) * .2f, dx = U(s) * 2, dy = U(s) * 2, gain = 1 + U(s) * .25f;
	float ca = cosf(a), sa = sinf(a);
	for (int y = 0; y < 28; y++) for (int x = 0; x < 28; x++) {
		float u = (x - 13.5f - dx) * sx, v = (y - 13.5f - dy) * sy, p = ca * u - sa * v + sh * v + 13.5f, q = sa * u + ca * v + 13.5f;
		int i = floorf(p), j = floorf(q); float f = p - i, g = q - j, r = 0;
		if (i >= 0 && j >= 0 && i < 27 && j < 27) r = (1 - g) * ((1 - f) * in[j * 28 + i] + f * in[j * 28 + i + 1]) + g * ((1 - f) * in[j * 28 + 28 + i] + f * in[j * 28 + 29 + i]);
		r = r / 255.f * gain; out[y * 28 + x] = r > 1 ? 1 : r;
	}
}
static double eval(const float *w)
{ int ok = 0;
#pragma omp parallel for reduction(+:ok)
	for (int i = 0; i < 10000; i++) { float x[784]; struct act t; int b = 0; warp(ex + i * 784, x, NULL, 0); fwd(w, x, &t); for (int k = 1; k < 10; k++) if (t.o[k] > t.o[b]) b = k; ok += b == ey[i]; }
	return ok / 100.; }

/* ---- 8-bit version: exactly the arithmetic of user/digit.c ---- */
static int8_t q1[A * 25], q2[B * A * 25], q3[7840]; static int32_t c1[A], c2[B], c3[10]; static int m1, m2;
static void icv(const uint8_t *in, int n, const int8_t *k, int32_t *out)
{ int m = n / 2; for (int y = 0; y < m; y++) for (int x = 0; x < m; x++) { int32_t s = 0;
	for (int j = 0; j < 5; j++) for (int i = 0; i < 5; i++) { int yy = 2 * y + j - 2, xx = 2 * x + i - 2; if (yy >= 0 && yy < n && xx >= 0 && xx < n) s += in[yy * n + xx] * k[j * 5 + i]; }
	out[y * m + x] += s; } }
static int sat(int64_t v) { v = (v + (1 << 19)) >> 20; return v < 0 ? 0 : v > 255 ? 255 : v; }
static int infer(const uint8_t *x)
{
	uint8_t a[A][196], b[B][49]; int best = 0; int32_t top = INT32_MIN, t[196];
	for (int i = 0; i < A; i++) { for (int j = 0; j < 196; j++) t[j] = c1[i]; icv(x, 28, q1 + i * 25, t); for (int j = 0; j < 196; j++) a[i][j] = sat((int64_t)t[j] * m1); }
	for (int i = 0; i < B; i++) { for (int j = 0; j < 49; j++) t[j] = c2[i]; for (int c = 0; c < A; c++) icv(a[c], 14, q2 + (i * A + c) * 25, t); for (int j = 0; j < 49; j++) b[i][j] = sat((int64_t)t[j] * m2); }
	for (int i = 0; i < 10; i++) { int32_t s = c3[i]; for (int j = 0; j < 784; j++) s += q3[i * 784 + j] * b[0][j]; if (s > top) top = s, best = i; }
	return best;
}
static float scale(const float *p, int n, int8_t *q) { float m = 0; for (int i = 0; i < n; i++) m = fmaxf(m, fabsf(p[i])); m /= 127; for (int i = 0; i < n; i++) q[i] = lrintf(p[i] / m); return m; }
static float peak(const float *w, int layer)	/* 99.95th percentile of the activations */
{ static int h[4096]; memset(h, 0, sizeof h); int n = 0; struct act t; float x[784];
	for (int i = 0; i < 3000; i++) { warp(tx + i * 784, x, NULL, 0); fwd(w, x, &t); float *p = layer ? t.b[0] : t.a[0]; int c = layer ? 784 : A * 196; for (int j = 0; j < c; j++, n++) { int v = p[j] * 64; h[v > 4095 ? 4095 : v]++; } }
	int k = 4095, s = 0; while (k && s + h[k] < n * .0005) s += h[k--]; return (k + 1) / 64.f; }
static void arr(const char *t, const char *n, const void *p, int k, int bytes)
{ printf("static const %s %s[%d] = {", t, n, k); for (int i = 0; i < k; i++) printf("%s%d,", i % 32 ? "" : "\n", bytes == 1 ? ((int8_t *)p)[i] : ((int32_t *)p)[i]); printf("\n};\n"); }

int main(int c, char **v)
{
	if (c < 3) return fprintf(stderr, "train MNIST_DIR EPOCHS\n"), 1;
	tx = rd(v[1], "train-images-idx3-ubyte", 16, 60000 * 784); ty = rd(v[1], "train-labels-idx1-ubyte", 8, 60000);
	ex = rd(v[1], "t10k-images-idx3-ubyte", 16, 10000 * 784); ey = rd(v[1], "t10k-labels-idx1-ubyte", 8, 10000);
	unsigned s = 1; float *w = W; int E = atoi(v[2]), T = omp_get_max_threads(), t = 0, *ix = malloc(60000 * 4); enum { BS = 32 };
	for (int i = 0; i < A * 25; i++) K1[i] = U(&s) * .25f; for (int i = 0; i < B * A * 25; i++) K2[i] = U(&s) * .12f; for (int i = 0; i < 7840; i++) K3[i] = U(&s) * .05f;
	float (*G)[NW] = malloc(T * sizeof *G); for (int i = 0; i < 60000; i++) ix[i] = i;
	for (int e = 0; e < E; e++) {
		double L = 0;
		for (int i = 59999; i; i--) { int j = rand_r(&s) % (i + 1), q = ix[i]; ix[i] = ix[j]; ix[j] = q; }
		for (int b = 0; b + BS <= 60000; b += BS) {
			memset(G, 0, T * sizeof *G);
#pragma omp parallel for reduction(+:L)
			for (int i = 0; i < BS; i++) { float x[784]; unsigned r = e * 60013u + b + i + 7; int k = ix[b + i]; rand_r(&r); warp(tx + k * 784, x, &r, e < E - 1 || 1); L += step(W, x, ty[k], G[omp_get_thread_num()]); }
			float lr = .002f * .5f * (1 + cosf(3.14159f * (e * 60000. + b) / (E * 60000.))) + 1e-6f; t++;
			float f1 = 1 - powf(.9f, t), f2 = 1 - powf(.999f, t);
#pragma omp simd
			for (int i = 0; i < NW; i++) { float g = 0; for (int k = 0; k < T; k++) g += G[k][i]; g = g / BS + 1e-5f * W[i]; M[i] = .9f * M[i] + .1f * g; V[i] = .999f * V[i] + .001f * g * g; W[i] -= lr * M[i] / f1 / (sqrtf(V[i] / f2) + 1e-8f); }
		}
		fprintf(stderr, "epoch %d: loss %.4f, test %.2f%%\n", e + 1, L / 60000, eval(W));
	}
	float s1 = scale(K1, A * 25, q1), s2 = scale(K2, B * A * 25, q2), s3 = scale(K3, 7840, q3), pa = peak(W, 0) / 255, pb = peak(W, 1) / 255;
	for (int i = 0; i < A; i++) c1[i] = lrintf(B1[i] / (s1 / 255)); for (int i = 0; i < B; i++) c2[i] = lrintf(B2[i] / (s2 * pa)); for (int i = 0; i < 10; i++) c3[i] = lrintf(B3[i] / (s3 * pb));
	m1 = lrintf(s1 / 255 / pa * (1 << 20)); m2 = lrintf(s2 * pa / pb * (1 << 20));
	int ok = 0;
#pragma omp parallel for reduction(+:ok)
	for (int i = 0; i < 10000; i++) ok += infer(ex + i * 784) == ey[i];
	fprintf(stderr, "8-bit: %.2f%%, multipliers %d %d, score step %g\n", ok / 100., m1, m2, s3 * pb);
	printf("/* Generated by tools/digit_train.c from MNIST; %.2f%% of the 10000 test images right. */\n#define M1 %d\n#define M2 %d\n#define SCORE %d\t/* score units per nat */\n", ok / 100., m1, m2, (int)lrintf(1 / (s3 * pb)));
	arr("signed char", "q1", q1, A * 25, 1); arr("int", "c1", c1, A, 4); arr("signed char", "q2", q2, B * A * 25, 1); arr("int", "c2", c2, B, 4); arr("signed char", "q3", q3, 7840, 1); arr("int", "c3", c3, 10, 4);
	return 0;
}
