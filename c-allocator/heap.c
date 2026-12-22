/* Every block is: size | payload | size. The last bit of each size says "in use".
 * Having the size at both ends lets free() look at the block before it and merge.
 * Free blocks keep their list links inside the payload, so they cost nothing extra. */
#include "heap.h"
#include <stdint.h>

struct block {
    size_t size; /* whole block, a multiple of 16, plus the in-use bit */
    block *next, *prev;
};

enum { WORD = sizeof(size_t), ALIGN = 16, SMALLEST = 32 };

static size_t size_of(const block *b) { return b->size & ~(size_t)1; }
static bool used(const block *b) { return b->size & 1; }
static block *after(const block *b) { return (block *)((char *)b + size_of(b)); }

static void mark(block *b, size_t size, bool in_use) {
    b->size = size | in_use;
    *(size_t *)((char *)b + size - WORD) = size | in_use;
}

static int class_of(const heap *h, size_t size) {
    if (h->how != SIZE_CLASSES) return 0;
    if (size < 1024) return size / ALIGN;      /* one class per size, so any block in it fits */
    return 63 - __builtin_clzll(size) + 64 - 10; /* then one per power of two, up to 2^63 in class 117 */
}

static void push(heap *h, block *b) {
    block **head = &h->free[class_of(h, size_of(b))];
    b->prev = NULL;
    b->next = *head;
    if (*head) (*head)->prev = b;
    *head = b;
}

static void unlink_block(heap *h, block *b) {
    if (b->prev) b->prev->next = b->next;
    else h->free[class_of(h, size_of(b))] = b->next;
    if (b->next) b->next->prev = b->prev;
}

void heap_init(heap *h, void *memory, size_t bytes, policy how) {
    *h = (heap){.how = how, .end = (char *)memory + bytes};
    /* leave a word for a fake "in use" size, then start where payloads land on 16 */
    uintptr_t first_payload = ((uintptr_t)memory + 2 * WORD + ALIGN - 1) & ~(uintptr_t)(ALIGN - 1);
    h->base = h->top = h->peak = (char *)first_payload - WORD;
    *(size_t *)(h->base - WORD) = 1;
}

static block *find(const heap *h, size_t need) {
    block *best = NULL;
    for (int c = class_of(h, need); c < CLASSES; c++) {
        for (block *b = h->free[c]; b; b = b->next) {
            if (size_of(b) < need) continue;
            if (h->how != BEST_FIT || size_of(b) == need) return b;
            if (!best || size_of(b) < size_of(best)) best = b;
        }
        if (h->how != SIZE_CLASSES) break;
    }
    return best;
}

void *heap_alloc(heap *h, size_t bytes) {
    if (bytes > PTRDIFF_MAX) return NULL; /* the rounding below would wrap around */
    size_t need = (bytes + 2 * WORD + ALIGN - 1) & ~(size_t)(ALIGN - 1);
    if (need < SMALLEST) need = SMALLEST;

    block *b = find(h, need);
    if (b) {
        size_t have = size_of(b);
        unlink_block(h, b);
        if (have - need >= SMALLEST) {
            block *rest = (block *)((char *)b + need);
            mark(rest, have - need, false);
            push(h, rest);
        } else {
            need = have;
        }
    } else {
        if (need > (size_t)(h->end - h->top)) return NULL;
        b = (block *)h->top;
        h->top += need;
        if (h->top > h->peak) h->peak = h->top;
    }
    mark(b, need, true);
    return (char *)b + WORD;
}

bool heap_free(heap *h, void *p) {
    if (!p) return true;
    char *at = (char *)p - WORD;
    if (at < h->base || at >= h->top || (uintptr_t)p % ALIGN) return false;
    block *b = (block *)at;
    size_t size = size_of(b);
    /* both ends must agree and say "in use" */
    if (!used(b) || size < SMALLEST || size % ALIGN || size > (size_t)(h->top - at)) return false;
    if (*(size_t *)(at + size - WORD) != b->size) return false;

    block *next = after(b);
    if ((char *)next < h->top && !used(next)) {
        unlink_block(h, next);
        size += size_of(next);
    }
    size_t before = *(size_t *)(at - WORD);
    if (!(before & 1)) {
        b = (block *)(at - before);
        unlink_block(h, b);
        size += before;
    }
    mark(b, size, false); /* also when it joins the top, so a second free of p is caught */
    if ((char *)b + size == h->top) h->top = (char *)b;
    else push(h, b);
    return true;
}

bool heap_check(const heap *h) {
    size_t loose = 0, listed = 0;
    bool last_was_free = false;
    char *at = h->base;
    while (at < h->top) {
        const block *b = (const block *)at;
        size_t size = size_of(b);
        if (size < SMALLEST || size % ALIGN || size > (size_t)(h->top - at)) return false;
        if (*(size_t *)(at + size - WORD) != b->size) return false;
        if (!used(b) && last_was_free) return false; /* two free neighbours should have merged */
        last_was_free = !used(b);
        loose += !used(b);
        at += size;
    }
    for (int c = 0; c < CLASSES; c++)
        for (const block *b = h->free[c]; b; b = b->next, listed++)
            if (used(b) || class_of(h, size_of(b)) != c || listed > loose) return false;
    return at == h->top && !last_was_free && loose == listed;
}
