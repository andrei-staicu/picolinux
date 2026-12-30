/*
 * story: a language model that fits on the board. It goes on with a text, in the way of the short stories for
 * children that it was trained with; it knows nothing else and cannot answer questions.
 *
 *   story                       asks how the story begins, again and again
 *   story Once there was a cat  goes on with that
 *   -t 80   how daring, 0 to 150: at 0 it always takes the most likely word    -n 160   about how many pieces of words
 *   -s 7    the same number tells the same story again                         -m FILE  another model, made by pack.py
 *
 * The model is stories260K by Andrej Karpathy (llama2.c, MIT license): 260 000 numbers, here of 8 bits. They stay in the
 * flash and are read 12 KB at a time, all of them for every piece, because the RAM is needed for what has been said.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <math.h>
#include <unistd.h>
#include <fcntl.h>
#include <pico.h>

#define MODEL "/usr/local/share/story/stories260k.lm"
typedef signed char s8;
typedef unsigned char u8;
static struct {
	char magic[4];
	int dim, hid, layers, heads, kv, vocab, ctx, bits, toklen;
} h;

static u8 *tok, **word, *part;	/* the pieces of words, and a part of the numbers */
static int fd, kd, hd, ctx;
static int words, first;	/* where the vectors of the pieces and the first layer begin in the file */
static int from, have;	/* what is in part now */
#define PART 12272 /* three pages, with what malloc adds; reads that begin with a page of the file are the quick ones */
static void need(void *p, int n) {
	char *q = p;
	while (n > 0) {
		int k = read(fd, q, n);
		if (k <= 0) {
			fprintf(stderr, "story: the model is damaged\n");
			exit(1);
		}
		q += k;
		n -= k;
	}
}
static void *get(int n) {
	void *p = malloc(n);
	if (!p) {
		fprintf(stderr, "story: not enough memory (%d)\n", n);
		exit(1);
	}
	return p;
}
static const u8 *see(int where, int n) /* n bytes of the file, at most PART - 4095 */
{
	if (where < from || where + n > from + have) {
		from = where & ~4095;
		lseek(fd, from, SEEK_SET);
		have = read(fd, part, PART);
		if (where + n > from + have) {
			fprintf(stderr, "story: the model is damaged\n");
			exit(1);
		}
	}
	return part + where - from;
}
static int rowsize(int n, int bits) { return 4 + (bits == 8 ? n : (n + 7) / 8 * 4); }
/* y = M x: x becomes whole numbers of 8 bits first */
static s8 xq[512];
static float small(const float *x, int n) {
	float m = 0, s;
	int i;
	for (i = 0; i < n; i++) {
		float a = x[i] < 0 ? -x[i] : x[i];
		if (a > m)
			m = a;
	}
	if (m == 0)
		m = 1;
	s = 127 / m;
	for (i = 0; i < n; i++)
		xq[i] = x[i] * s + (x[i] < 0 ? -.5f : .5f);
	return m / 127;
}
static int mul(float *y, int where, const float *x, int rows, int n, int bits) {
	float s = small(x, n);
	int r, i, z = rowsize(n, bits), sum8 = 0;
	if (bits == 4) {
		for (i = n; i & 7; i++)
			xq[i] = 0;
		for (i = 0; i < n; i++)
			sum8 += xq[i];
		sum8 *= 8;
	}
	for (r = 0; r < rows; r++, where += z) {
		int a = 0;
		const u8 *m = see(where, z), *w = m + 4;
		if (bits == 8)
			for (i = 0; i < n; i += 4)
				a += (s8)w[i] * xq[i] + (s8)w[i + 1] * xq[i + 1] + (s8)w[i + 2] * xq[i + 2] +
				     (s8)w[i + 3] * xq[i + 3];
		else {
			for (i = 0; i < n; i += 8) {
				unsigned v = *(const unsigned *)(w + i / 2);
				a += (v & 15) * xq[i] + (v >> 4 & 15) * xq[i + 1] +
				     (v >> 8 & 15) * xq[i + 2] + (v >> 12 & 15) * xq[i + 3] +
				     (v >> 16 & 15) * xq[i + 4] + (v >> 20 & 15) * xq[i + 5] +
				     (v >> 24 & 15) * xq[i + 6] + (v >> 28) * xq[i + 7];
			}
			a -= sum8;
		}
		y[r] = a * s * *(const float *)m;
	}
	return where;
}
static int norm(float *y, const float *x, int where) {
	const float *g = (const float *)see(where, h.dim * 4);
	float s = 0;
	int i;
	for (i = 0; i < h.dim; i++)
		s += x[i] * x[i];
	s = 1 / sqrtf(s / h.dim + 1e-5f);
	for (i = 0; i < h.dim; i++)
		y[i] = x[i] * s * g[i];
	return where + h.dim * 4;
}
static s8 **kc, **vc;
static float **ks, **vs; /* what was said before: a vector of 8 bits and its factor for each place */
static float x[256], t[256], q[256], k[256], v[256], a[512], b[512], *logits, *co, *si;
static void rope(float *p, int n) {
	int i, j;
	for (i = 0; i < n; i += hd)
		for (j = 0; j < hd / 2; j++) {
			float r = p[i + 2 * j], m = p[i + 2 * j + 1];
			p[i + 2 * j] = r * co[j] - m * si[j];
			p[i + 2 * j + 1] = r * si[j] + m * co[j];
		}
}
static void step(int token, int pos) {
	const u8 *e = see(words + token * rowsize(h.dim, 8), rowsize(h.dim, 8));
	float s = *(const float *)e;
	int i, l, j, n, rep = h.heads / h.kv, w = first;
	for (i = 0; i < h.dim; i++)
		x[i] = (s8)e[4 + i] * s;
	for (j = 0; j < hd / 2; j++) {
		float f = pos * powf(10000, -2.f * j / hd);
		co[j] = cosf(f);
		si[j] = sinf(f);
	}
	for (l = 0; l < h.layers; l++) {
		w = norm(t, x, w);
		w = mul(q, w, t, h.dim, h.dim, h.bits);
		w = mul(k, w, t, kd, h.dim, h.bits);
		w = mul(v, w, t, kd, h.dim, h.bits);
		rope(q, h.dim);
		rope(k, kd);
		ks[l][pos] = small(k, kd);
		memcpy(kc[l] + pos * kd, xq, kd);
		vs[l][pos] = small(v, kd);
		memcpy(vc[l] + pos * kd, xq, kd);
		for (n = 0; n < h.heads; n++) {
			float *o = t + n * hd, m = -1e9f, sum = 0;
			static float at[512];
			int g = n / rep * hd;
			for (i = 0; i <= pos; i++) {
				const s8 *p = kc[l] + i * kd + g;
				float d = 0;
				for (j = 0; j < hd; j++)
					d += q[n * hd + j] * p[j];
				at[i] = d = d * ks[l][i] / sqrtf(hd);
				if (d > m)
					m = d;
			}
			for (i = 0; i <= pos; i++)
				sum += at[i] = at[i] - m < -12 ? 0 : expf(at[i] - m);
			for (j = 0; j < hd; j++)
				o[j] = 0;
			for (i = 0; i <= pos; i++)
				if (at[i] != 0) {
					const s8 *p = vc[l] + i * kd + g;
					float f = at[i] / sum * vs[l][i];
					for (j = 0; j < hd; j++)
						o[j] += f * p[j];
				}
		}
		w = mul(q, w, t, h.dim, h.dim, h.bits);
		for (i = 0; i < h.dim; i++)
			x[i] += q[i];
		w = norm(t, x, w);
		w = mul(a, w, t, h.hid, h.dim, h.bits);
		n = w;
		w = mul(b, n + h.dim * rowsize(h.hid, h.bits), t, h.hid, h.dim, h.bits);
		for (i = 0; i < h.hid; i++)
			a[i] = a[i] / (1 + expf(-a[i])) * b[i];
		mul(q, n, a, h.dim, h.hid, h.bits);
		for (i = 0; i < h.dim; i++)
			x[i] += q[i];
	}
	norm(t, x, first - h.dim * 4);
	mul(logits, words, t, h.vocab, h.dim, 8);
}
static float score(int i) {
	float f;
	memcpy(&f, word[i], 4);
	return f;
}
static int find(const char *s, int n) {
	int i;
	for (i = 0; i < h.vocab; i++)
		if (word[i][4] == n && !memcmp(word[i] + 5, s, n))
			return i;
	return -1;
}
static int encode(const char *s, int *o, int max) {
	int n = 0, i, j;
	o[n++] = 1;
	if (*s)
		o[n++] = find(" ", 1);
	for (; *s && n < max; s++) {
		j = find(s, 1);
		o[n++] = j < 0 ? (u8)*s + 3 : j;
	}
	for (;;) {
		float best = -1e10f;
		int bi = -1, at = 0;
		char m[128];
		for (i = 1; i < n - 1; i++) {
			int l1 = word[o[i]][4], l2 = word[o[i + 1]][4];
			if (l1 + l2 > 64)
				continue;
			memcpy(m, word[o[i]] + 5, l1);
			memcpy(m + l1, word[o[i + 1]] + 5, l2);
			j = find(m, l1 + l2);
			if (j >= 0 && score(j) > best)
				best = score(j), bi = j, at = i;
		}
		if (bi < 0)
			return n;
		o[at] = bi;
		for (i = at + 1; i < n - 1; i++)
			o[i] = o[i + 1];
		n--;
	}
}
static unsigned seed;
static float chance(void) {
	seed ^= seed << 13;
	seed ^= seed >> 17;
	seed ^= seed << 5;
	return (seed >> 8) / 16777216.f;
}
static int choose(float temp) {
	int i, best = 0;
	float m, sum = 0, r, cut;
	for (i = 1; i < h.vocab; i++)
		if (logits[i] > logits[best])
			best = i;
	if (temp <= 0)
		return best;
	m = logits[best];
	for (i = 0; i < h.vocab; i++)
		sum += logits[i] = expf((logits[i] - m) / temp);
	cut = sum * .002f;
	sum = 0;
	for (i = 0; i < h.vocab; i++)
		if (logits[i] < cut)
			logits[i] = 0;
		else
			sum += logits[i]; /* the very unlikely ones never */
	r = chance() * sum;
	for (i = 0; i < h.vocab; i++)
		if ((r -= logits[i]) < 0)
			return i;
	return best;
}

static void load(const char *file) {
	u8 *z;
	int i;

	if ((fd = open(file, O_RDONLY)) < 0) {
		perror(file);
		exit(1);
	}
	need(&h, sizeof h);
	if (memcmp(h.magic, "LYNM", 4) || h.dim < 8 || h.dim > 256 || h.hid < 1 || h.hid > 512 || h.heads < 1 ||
	    h.kv < 1 || h.dim % h.heads || h.heads % h.kv || h.layers < 1 || h.layers > 64 || h.vocab < 259 ||
	    h.vocab > 32768 || h.toklen < h.vocab * 5 || h.toklen > 200000 || (h.bits != 8 && h.bits != 4)) {
		fprintf(stderr, "story: %s is not a model for this program\n", file);
		exit(1);
	}
	hd = h.dim / h.heads;
	kd = hd * h.kv;
	tok = get(h.toklen);
	need(tok, h.toklen);
	word = get(h.vocab * sizeof *word);
	for (z = tok, i = 0; i < h.vocab; i++) {
		word[i] = z;
		z += 5 + z[4];
		if (z > tok + h.toklen) {
			fprintf(stderr, "story: the model is damaged\n");
			exit(1);
		}
	}
	words = lseek(fd, 0, SEEK_CUR);
	first = words + h.vocab * rowsize(h.dim, 8) + h.dim * 4;
	part = get(PART);
	logits = get(h.vocab * 4);
	co = get(hd * 2);
	si = get(hd * 2);
}

static int layers(int places) /* 0: there is no memory for so many */
{
	int i;

	for (i = 0; i < h.layers; i++) {
		kc[i] = malloc(places * kd);
		vc[i] = malloc(places * kd);
		ks[i] = malloc(places * 4);
		vs[i] = malloc(places * 4);
		if (!kc[i] || !vc[i] || !ks[i] || !vs[i])
			break;
	}
	if (i == h.layers)
		return 1;
	for (; i >= 0; i--) {
		free(kc[i]);
		free(vc[i]);
		free(ks[i]);
		free(vs[i]);
	}
	return 0;
}

static void room(int places) /* for what will have been said */
{
	int pages;

	ctx = places < h.ctx ? places : h.ctx;
	kc = get(h.layers * sizeof *kc);
	vc = get(h.layers * sizeof *vc);
	ks = get(h.layers * sizeof *ks);
	vs = get(h.layers * sizeof *vs);
	/* memory comes in blocks of 4, 8, 16 KB: a little over one of them would cost the next */
	for (pages = 4; pages; pages /= 2) {
		int most = (pages * 4096 - 64) / kd, n = ctx < most ? ctx : most;

		if (pages > 1 && ctx <= (pages / 2 * 4096 - 64) / kd)
			continue;
		if (layers(n)) {
			ctx = n;
			return;
		}
	}
	fprintf(stderr, "story: not enough memory\n");
	exit(1);
}

static int say(int id, int start) /* prints a piece; does a sentence end with it? */
{
	const u8 *w = word[id];
	int n = w[4], skip = start && w[5] == ' ';

	if (n == 6 && w[5] == '<' && w[6] == '0')
		putchar(strtol((const char *)w + 8, NULL, 16));
	else
		fwrite(w + 5 + skip, 1, n - skip, stdout);
	fflush(stdout);
	return n > 0 && strchr(".!?\"", w[4 + n]) != NULL;
}

static void tell(const char *text, int max, float temp) {
	int o[256], n = encode(text, o, 200), pos, id = 1, made = 0;
	unsigned from = micros();

	for (pos = 0; pos < ctx; pos++) {
		if (pos < n)
			id = o[pos];
		else
			made++;
		if (pos && (id == 1 || id == 2)) /* the model says that this is the end */
			break;
		if (pos && say(id, pos == 1) && made >= max) /* long enough, and a sentence is complete */
			break;
		step(id, pos);
		if (pos + 1 >= n)
			id = choose(temp);
		if (pos + 1 == n)
			from = micros();
	}
	from = (micros() - from) / 1000;
	if (made > 1 && from)
		printf("\n\n[%d pieces of words, %d.%d a second]\n", made, made * 1000 / (int)from,
		       made * 10000 / (int)from % 10);
}

int main(int c, char **p) {
	const char *model = MODEL;
	char text[200] = "";
	int i, max = 160;
	float temp = .8f;

	while (c > 2 && p[1][0] == '-' && p[1][1] && !p[1][2]) {
		switch (p[1][1]) {
		case 't':
			temp = atoi(p[2]) / 100.f;
			break;
		case 'n':
			max = atoi(p[2]);
			break;
		case 's':
			seed = atoi(p[2]);
			break;
		case 'm':
			model = p[2];
			break;
		default:
			c = 2;
			continue;
		}
		c -= 2;
		p += 2;
	}
	if (c > 1 && p[1][0] == '-') {
		printf("usage: story [-t 80] [-n 160] [-s NUMBER] [-m MODEL] [HOW IT BEGINS..]\n");
		return 2;
	}
	if (max < 1 || max > 400)
		max = 160;
	if (!seed)
		seed = micros() * 2654435761u | 1;
	for (i = 1; i < c; i++)
		if (strlen(text) + strlen(p[i]) + 2 < sizeof text) {
			if (text[0])
				strcat(text, " ");
			strcat(text, p[i]);
		}
	load(model);
	room(max + 90);
	if (text[0]) {
		tell(text, max, temp);
		return 0;
	}
	printf("A small language model tells stories. It learned from simple ones in English,\n"
	       "so begin like one of them. Enter alone takes \"Once upon a time\", q leaves.\n");
	for (;;) {
		printf("\nThe story begins: ");
		fflush(stdout);
		if (!fgets(text, sizeof text, stdin) || !strcmp(text, "q\n"))
			break;
		text[strcspn(text, "\n")] = 0;
		printf("\n");
		tell(text[0] ? text : "Once upon a time", max, temp);
	}
	return 0;
}
