/* A malloc and free that live inside one block of memory you hand them. */
#ifndef HEAP_H
#define HEAP_H
#include <stdbool.h>
#include <stddef.h>

typedef enum { FIRST_FIT, BEST_FIT, SIZE_CLASSES } policy;
enum { CLASSES = 128 };

typedef struct block block;
typedef struct {
    policy how;
    char *base, *top, *end; /* blocks fill [base, top); [top, end) is untouched */
    char *peak;             /* the furthest top has ever been */
    block *free[CLASSES];   /* one list per size class; FIRST_FIT and BEST_FIT use only free[0] */
} heap;

void heap_init(heap *h, void *memory, size_t bytes, policy how);
void *heap_alloc(heap *h, size_t bytes);      /* NULL when nothing fits */
bool heap_free(heap *h, void *p);             /* false for a double free or a pointer that is not ours */
bool heap_check(const heap *h);               /* walks every block, true when the heap is consistent */
#endif
