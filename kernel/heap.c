// SPDX-License-Identifier: GPL-2.0
/*
 * PicoLinux: the kernel's heap, in place of SLUB.
 *
 * SLUB rounds sizes up and keeps separate pages for every kind of object, which wastes 60 KB on a
 * machine with 472. Here all objects share pages. A page is cut into blocks of 8-byte units; a block
 * starts with its size in units (2 bytes) and, when free, the place of the next free block of the
 * page. Free blocks are sorted by address and join their neighbours. The tightest fit is taken.
 * test/heap_test.c runs the same code on a PC.
 */
#ifndef HEAP_TEST
#include <linux/slab.h>
#include <linux/mm.h>
#include <linux/rcupdate.h>
#include <linux/vmstat.h>
#endif

#define UNITS	(PAGE_SIZE / 8 - 1)	/* the first 4 bytes and the last 4 are not used */
#define BIGGEST	(UNITS * 8 - 4)
#define BUSY	0xffff

struct block { u16 n, next; };	/* next: number + 1 of the next free block, 0 at the end */
struct hpage {			/* lies over struct page */
	unsigned long flags;
	unsigned long head;	/* 0: compound_head() looks here */
	struct list_head list;
	u32 first;		/* first free block, number + 1 */
	u32 most;		/* no free block is larger than this */
	u32 type, refs;
};
#ifndef HEAP_TEST
static_assert(offsetof(struct hpage, head) == offsetof(struct page, compound_head));
static_assert(offsetof(struct hpage, type) == offsetof(struct page, page_type));
static_assert(offsetof(struct hpage, refs) == offsetof(struct page, _refcount));
#endif

static LIST_HEAD(heap);		/* oldest first: long-lived objects gather there */

/* Can an empty page hold n units with this alignment? If not, the object gets pages of its own. */
static bool heap_fits(u32 n, u32 align) { return ALIGN(8u, align) / 8 - 1 + n <= UNITS; }
static inline struct block *at(void *base, u32 i) { return base + 4 + 8 * i; }

static void page_init_blocks(struct hpage *p, void *base)
{
	*at(base, 0) = (struct block){ UNITS, 0 };
	p->first = 1;
	p->most = UNITS;
	list_add_tail(&p->list, &heap);
}

/* Finds n units whose object starts at a multiple of `align`; NULL when no page has them. */
static void *heap_take(u32 n, u32 align)
{
	struct hpage *p, *bp = NULL;
	struct block *b, *q;
	void *base;
	u32 i, prev, best = ~0u, bi = 0, bprev = 0, blead = 0;

	list_for_each_entry(p, &heap, list) {
		u32 most = 0;

		if (p->most < n)
			continue;
		base = page_address((struct page *)p);
		for (i = p->first, prev = 0; i; prev = i, i = b->next) {
			unsigned long o = 8 * i;	/* the object's place in the page */
			u32 lead = (ALIGN(o, align) - o) / 8;

			b = at(base, i - 1);
			most = max_t(u32, most, b->n);
			if (b->n >= lead + n && b->n < best) {
				best = b->n;
				bp = p; bi = i; bprev = prev; blead = lead;
				if (best == n)
					goto found;
			}
		}
		p->most = most;
	}
	if (!bp)
		return NULL;
found:
	base = page_address((struct page *)bp);
	b = at(base, bi - 1);
	i = b->next;
	if (best > blead + n) {				/* what is left behind the object */
		u32 rest = bi - 1 + blead + n;

		*at(base, rest) = (struct block){ best - blead - n, i };
		i = rest + 1;
	}
	if (blead) {					/* and in front of it */
		b->n = blead;
		b->next = i;
	} else if (bprev) {
		at(base, bprev - 1)->next = i;
	} else {
		bp->first = i;
	}
	q = at(base, bi - 1 + blead);
	*q = (struct block){ n, BUSY };
	return q + 1;
}

/* Returns 1 when the whole page is free now, -1 when `obj` is not an object. */
static int heap_give(struct hpage *p, void *base, void *obj)
{
	u32 o = obj - base, i = o / 8 - 1, prev = 0, next;
	struct block *b = obj - 4, *q;

	if (o & 7 || !o || b->next != BUSY || !b->n || i + b->n > UNITS)
		return -1;
	for (next = p->first; next && next - 1 < i; next = at(base, next - 1)->next)
		prev = next;
	if (next && i + b->n == next - 1) {		/* join the block behind */
		q = at(base, next - 1);
		b->n += q->n;
		next = q->next;
	}
	b->next = next;
	if (prev && prev - 1 + at(base, prev - 1)->n == i) {	/* and the one in front */
		q = at(base, prev - 1);
		q->n += b->n;
		q->next = next;
		b = q;
	} else if (prev) {
		at(base, prev - 1)->next = i + 1;
	} else {
		p->first = i + 1;
	}
	p->most = max_t(u32, p->most, b->n);
	return b->n == UNITS;
}

#ifndef HEAP_TEST
/* Objects of these caches may still be looked at for a while after they are freed. */
struct late { struct rcu_head head; unsigned int size; };	/* at the end of the object */

struct kmem_cache {
	unsigned int size, align;
	slab_flags_t flags;
	void (*ctor)(void *);
};
kmem_buckets kmalloc_caches[NR_KMALLOC_TYPES];	/* the inline part of kmalloc() names it, nobody uses it */
static bool ready;

static void count(struct page *page, int pages)
{
	mod_node_page_state(page_pgdat(page), NR_SLAB_UNRECLAIMABLE_B, pages * (int)PAGE_SIZE);
}

static void *large(size_t size, gfp_t gfp)
{
	struct page *page = alloc_pages_noprof(gfp | __GFP_COMP, get_order(size));

	if (!page)
		return NULL;
	count(page, 1 << compound_order(page));
	return page_address(page);
}

static void *get(size_t size, gfp_t gfp, u32 align)
{
	u32 n = DIV_ROUND_UP(size + 4, 8);
	unsigned long flags;
	void *obj;

	if (unlikely(!size))
		return ZERO_SIZE_PTR;
	gfp &= gfp_allowed_mask;
	if (size > BIGGEST || !heap_fits(n, align))
		return large(size, gfp);
	local_irq_save(flags);
	obj = heap_take(n, align);
	if (!obj) {
		struct page *page;

		local_irq_restore(flags);
		page = alloc_page(gfp & ~__GFP_ZERO);
		if (!page)
			return NULL;
		__folio_set_slab(page_folio(page));
		((struct hpage *)page)->head = 0;
		count(page, 1);
		local_irq_save(flags);
		page_init_blocks((struct hpage *)page, page_address(page));
		obj = heap_take(n, align);
	}
	local_irq_restore(flags);
	if (obj && (gfp & __GFP_ZERO))
		memset(obj, 0, size);
	return obj;
}

void kfree(const void *obj)
{
	struct page *page;
	unsigned long flags;
	int r;

	if (ZERO_OR_NULL_PTR(obj))
		return;
	page = virt_to_head_page(obj);
	if (!PageSlab(page)) {
		count(page, -(1 << compound_order(page)));
		__free_pages(page, compound_order(page));
		return;
	}
	local_irq_save(flags);
	r = heap_give((struct hpage *)page, page_address(page), (void *)obj);
	if (r > 0)
		list_del(&((struct hpage *)page)->list);
	local_irq_restore(flags);
	if (r > 0) {
		count(page, -1);
		page->mapping = NULL;
		__folio_clear_slab(page_folio(page));
		__free_page(page);
	}
	WARN(r < 0, "kfree: %px is not an object\n", obj);
}

size_t ksize(const void *obj)
{
	struct page *page;

	if (ZERO_OR_NULL_PTR(obj))
		return 0;
	page = virt_to_head_page(obj);
	return PageSlab(page) ? ((struct block *)obj - 1)->n * 8 - 4 : page_size(page);
}

size_t kmalloc_size_roundup(size_t size)
{
	return !size ? 0 : size <= BIGGEST ? round_up(size + 4, 8) - 4 : PAGE_SIZE << get_order(size);
}

/* kmalloc() promises to align powers of two to their size. Only DMA to disks and the like needs that beyond 256 bytes. */
void *__kmalloc_noprof(size_t size, gfp_t gfp) { return get(size, gfp, is_power_of_2(size) ? clamp_t(u32, size, 8, 256) : 8); }
void *__kmalloc_node_noprof(size_t size, gfp_t gfp, int node) { return __kmalloc_noprof(size, gfp); }
void *__kmalloc_node_track_caller_noprof(size_t size, gfp_t gfp, int node, unsigned long caller) { return __kmalloc_noprof(size, gfp); }
void *__kmalloc_cache_noprof(struct kmem_cache *s, gfp_t gfp, size_t size) { return __kmalloc_noprof(size, gfp); }
void *__kmalloc_cache_node_noprof(struct kmem_cache *s, gfp_t gfp, int node, size_t size) { return __kmalloc_noprof(size, gfp); }
void *__kmalloc_large_noprof(size_t size, gfp_t gfp) { return large(size, gfp); }
void *__kmalloc_large_node_noprof(size_t size, gfp_t gfp, int node) { return large(size, gfp); }

void *krealloc_noprof(const void *p, size_t size, gfp_t gfp)
{
	size_t old = ksize(p);
	void *n;

	if (!size) {
		kfree(p);
		return ZERO_SIZE_PTR;
	}
	if (old >= size)
		return (void *)p;
	n = __kmalloc_noprof(size, gfp);
	if (n && old) {
		memcpy(n, p, old);
		kfree(p);
	}
	return n;
}

void kfree_sensitive(const void *p)
{
	if (ksize(p))
		memzero_explicit((void *)p, ksize(p));
	kfree(p);
}

struct kmem_cache *__kmem_cache_create_args(const char *name, unsigned int size, struct kmem_cache_args *args, slab_flags_t flags)
{
	struct kmem_cache *s = get(sizeof(*s), GFP_KERNEL, 8);

	if (!s) {
		if (flags & SLAB_PANIC)
			panic("no memory for %s\n", name);
		return NULL;
	}
	if (flags & SLAB_TYPESAFE_BY_RCU)	/* room to queue it for freeing */
		size = ALIGN(size, 4) + sizeof(struct late);
	*s = (struct kmem_cache){ .size = size, .align = max(args->align, 8u), .flags = flags, .ctor = args->ctor };
	return s;
}

void *kmem_cache_alloc_noprof(struct kmem_cache *s, gfp_t gfp)
{
	void *obj = get(s->size, gfp, s->align);

	if (obj && s->ctor)
		s->ctor(obj);
	return obj;
}
void *kmem_cache_alloc_lru_noprof(struct kmem_cache *s, struct list_lru *lru, gfp_t gfp) { return kmem_cache_alloc_noprof(s, gfp); }
void *kmem_cache_alloc_node_noprof(struct kmem_cache *s, gfp_t gfp, int node) { return kmem_cache_alloc_noprof(s, gfp); }

static void later(struct rcu_head *r)
{
	struct late *l = container_of(r, struct late, head);

	kfree((void *)(l + 1) - l->size);
}

void kmem_cache_free(struct kmem_cache *s, void *obj)
{
	if (s && s->flags & SLAB_TYPESAFE_BY_RCU) {
		struct late *l = obj + s->size - sizeof(*l);

		l->size = s->size;
		call_rcu(&l->head, later);
	} else {
		kfree(obj);
	}
}

void kmem_cache_free_bulk(struct kmem_cache *s, size_t n, void **p)
{
	while (n--)
		kmem_cache_free(s, p[n]);
}

int kmem_cache_alloc_bulk_noprof(struct kmem_cache *s, gfp_t gfp, size_t n, void **p)
{
	size_t i;

	for (i = 0; i < n; i++)
		if (!(p[i] = kmem_cache_alloc_noprof(s, gfp))) {
			kmem_cache_free_bulk(s, i, p);
			return 0;
		}
	return n;
}

void kmem_cache_destroy(struct kmem_cache *s)
{
	if (s && s->flags & SLAB_TYPESAFE_BY_RCU)
		rcu_barrier();
	kfree(s);
}
int kmem_cache_shrink(struct kmem_cache *s) { return 0; }
unsigned int kmem_cache_size(struct kmem_cache *s) { return s->size; }
bool kmem_cache_charge(void *obj, gfp_t gfp) { return true; }
kmem_buckets *kmem_buckets_create(const char *name, slab_flags_t flags, unsigned int useroffset, unsigned int usersize, void (*ctor)(void *)) { return ZERO_SIZE_PTR; }
bool kmem_dump_obj(void *obj) { return false; }
bool slab_is_available(void) { return ready; }
void kmem_cache_init(void);
void __init kmem_cache_init(void) { ready = true; }
void __init kmem_cache_init_late(void) { }
#endif
