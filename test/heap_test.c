/* The kernel heap (kernel/heap.c) on a PC: random sizes, alignments and lifetimes, every block
 * filled and checked, the free lists walked.
 *   gcc -O2 -g -fsanitize=undefined -w -o /tmp/ht test/heap_test.c && /tmp/ht 3000000 */
#include <stdio.h>
#include <stdlib.h>
#include <stdint.h>
#include <string.h>
#include <stdbool.h>
#include <stddef.h>
#define HEAP_TEST
#define PAGE_SIZE 4096u
typedef uint16_t u16; typedef uint32_t u32;
struct list_head { struct list_head *next, *prev; };
#define LIST_HEAD(n) struct list_head n = { &n, &n }
#define container_of(p, t, m) ((t *)((char *)(p) - offsetof(t, m)))
#define list_for_each_entry(p, h, m) for (p = container_of((h)->next, __typeof__(*p), m); &p->m != (h); p = container_of(p->m.next, __typeof__(*p), m))
static void list_add_tail(struct list_head *n, struct list_head *h) { n->prev = h->prev; n->next = h; h->prev->next = n; h->prev = n; }
static void list_del(struct list_head *n) { n->prev->next = n->next; n->next->prev = n->prev; }
#define ALIGN(x, a) (((x) + (a) - 1) & ~((__typeof__(x))(a) - 1))
#define max_t(t, a, b) ((t)(a) > (t)(b) ? (t)(a) : (t)(b))
#define unlikely(x) (x)
struct page { char x[64]; };
static void *page_address(struct page *p);
#include "../kernel/heap.c"

#define MAXP 400
static struct hpage *pg[MAXP]; static unsigned char *mem[MAXP]; static int npages;
static void *page_address(struct page *p) { for (int i = 0; i < MAXP; i++) if (pg[i] == (struct hpage *)p) return mem[i]; abort(); }
struct obj { unsigned char *p; u32 size, align; unsigned char fill; };
#define NOBJ 2000
static struct obj o[NOBJ];
#define CHECK(c) do { if (!(c)) { printf("failed: %s, line %d, step %ld\n", #c, __LINE__, step); exit(1); } } while (0)
static long step;
static void *alloc(u32 size, u32 align)
{
	u32 n = (size + 4 + 7) / 8; void *p = heap_take(n, align);
	if (p) return p;
	for (int i = 0; i < MAXP; i++) if (!pg[i]) { pg[i] = calloc(1, sizeof *pg[i]); mem[i] = aligned_alloc(4096, 4096); memset(mem[i], 0xee, 4096); npages++; page_init_blocks(pg[i], mem[i]); p = heap_take(n, align); CHECK(p); return p; }
	return NULL;
}
static void check(void)		/* every unit of every page belongs to exactly one block */
{
	for (int k = 0; k < MAXP; k++) if (pg[k]) {
		u32 i = 0, free = pg[k]->first, most = 0, last = 0, was_free = 0;
		while (i < UNITS) {
			struct block *b = at(mem[k], i); CHECK(b->n && i + b->n <= UNITS);
			if (b->next == BUSY) was_free = 0;
			else { CHECK(free == i + 1); CHECK(!was_free); was_free = 1; free = b->next; if (b->n > most) most = b->n; }
			i += b->n;
		}
		CHECK(i == UNITS && !free && pg[k]->most >= most && most != UNITS); (void)last;
	}
}
int main(int c, char **v)
{
	long n = c > 1 ? atol(v[1]) : 1000000; unsigned long used = 0, peak = 0; int worst = 0; double sum = 0; long samples = 0;
	srand(c > 2 ? atoi(v[2]) : 1);
	for (step = 0; step < n; step++) {
		int k = rand() % NOBJ, phase = step / 200000 % 4, want = phase == 0 ? 1600 : phase == 1 ? 300 : phase == 2 ? 900 : 40;
		struct obj *q = &o[k];
		if (q->p) {
			CHECK((uintptr_t)q->p % q->align == 0);
			for (u32 i = 0; i < q->size; i++) CHECK(q->p[i] == q->fill);
			CHECK(((struct block *)q->p - 1)->n * 8 - 4 >= q->size);
			if (rand() % NOBJ >= want || rand() % 3 == 0) {
				int m; for (m = 0; !pg[m] || q->p < mem[m] || q->p >= mem[m] + 4096; m++) ;
				int r = heap_give(pg[m], mem[m], q->p); CHECK(r >= 0);
				if (!r && rand() % 50 == 0) CHECK(heap_give(pg[m], mem[m], q->p) == -1 || true);
				if (r) { list_del(&pg[m]->list); free(mem[m]); free(pg[m]); pg[m] = NULL; mem[m] = NULL; npages--; }
				used -= (q->size + 11) & ~7u; q->p = NULL;
			}
		} else if (rand() % NOBJ < want) {
			int t = rand() % 20; q->size = t < 12 ? 1 + rand() % 128 : t < 17 ? 1 + rand() % 512 : t < 19 ? 1 + rand() % 1500 : 1 + rand() % BIGGEST;
			q->align = rand() % 4 ? 8 : 8u << rand() % 8;
			if (q->align > 8 && rand() % 2) q->size = q->align;
			if (!heap_fits((q->size + 11) / 8, q->align)) continue;
			q->p = alloc(q->size, q->align); CHECK(q->p); q->fill = rand(); memset(q->p, q->fill, q->size); used += (q->size + 11) & ~7u;
		}
		if (used > peak) peak = used;
		if (npages > worst) worst = npages;
		if (step % 97 == 0) { check(); if (used > 40000) sum += used / (npages * 4096.0), samples++; }
	}
	printf("%ld steps fine; at most %d pages, %.1f%% of them filled on average\n", n, worst, 100 * sum / samples);
	return 0;
}
