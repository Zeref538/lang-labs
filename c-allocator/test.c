#include "heap.h"
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#define CHECK(x) do { if (!(x)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #x); exit(1); } } while (0)
static _Alignas(16) char memory[1 << 20];
static const char *NAME[] = {"first fit", "best fit", "size classes"};

static void by_hand(policy how) {
    heap h;
    heap_init(&h, memory, sizeof memory, how);
    char *a = heap_alloc(&h, 100), *b = heap_alloc(&h, 100), *c = heap_alloc(&h, 100);
    CHECK(a && b && c && b - a == 128 && c - b == 128); /* 100 + 16 rounded up to 128 */
    CHECK((uintptr_t)a % 16 == 0);
    CHECK(heap_free(&h, b));
    CHECK(heap_alloc(&h, 100) == b);  /* the hole is used again */
    CHECK(heap_free(&h, a) && heap_free(&h, b));
    CHECK(heap_alloc(&h, 230) == a);  /* two neighbours merged into one hole */
    CHECK(heap_free(&h, a) && heap_free(&h, c));
    CHECK(h.top == h.base && heap_check(&h)); /* everything freed: back to empty */
}

static void misuse(policy how) {
    heap h;
    int not_ours;
    heap_init(&h, memory, 4096, how);
    char *a = heap_alloc(&h, 50), *b = heap_alloc(&h, 50);
    CHECK(heap_free(&h, NULL));
    CHECK(!heap_free(&h, &not_ours) && !heap_free(&h, a + 1) && !heap_free(&h, a + 16));
    CHECK(heap_free(&h, a) && !heap_free(&h, a)); /* double free, in the middle */
    CHECK(heap_free(&h, b) && !heap_free(&h, b)); /* double free, at the top */
    CHECK(!heap_alloc(&h, 5000) && !heap_alloc(&h, SIZE_MAX) && !heap_alloc(&h, SIZE_MAX - 20));
    CHECK(heap_alloc(&h, 0));
    int n = 0;
    while (heap_alloc(&h, 48)) n++;
    CHECK(n == 63 || n == 62); /* 4096 / 64, less the first small block */
    CHECK(heap_check(&h));
}

static void best_picks_the_tightest(void) {
    heap h;
    heap_init(&h, memory, sizeof memory, BEST_FIT);
    char *tight = heap_alloc(&h, 200);
    heap_alloc(&h, 1);
    char *roomy = heap_alloc(&h, 900);
    heap_alloc(&h, 1);
    heap_free(&h, tight);
    heap_free(&h, roomy); /* newest hole, so first fit would take this one */
    CHECK(heap_alloc(&h, 190) == tight);
}

static void small_rest_is_reused(policy how) {
    heap h;
    heap_init(&h, memory, sizeof memory, how);
    char *a = heap_alloc(&h, 48);
    heap_alloc(&h, 48);                  /* keeps the hole from joining the top */
    CHECK(heap_free(&h, a));
    CHECK(heap_alloc(&h, 16) == a);      /* 64-byte hole, 32 bytes are needed */
    CHECK(heap_alloc(&h, 16) == a + 32); /* the 32 bytes left over were split off */
    CHECK(heap_check(&h));
}

static void fills_to_the_last_byte(policy how) {
    heap h;
    heap_init(&h, memory, 4104, how);    /* 4096 bytes after the first word */
    CHECK(heap_alloc(&h, 4080));         /* exactly the rest of the arena */
    CHECK(!heap_alloc(&h, 1));
    CHECK(heap_check(&h));
}

/* Two holes of equal size: best fit takes the one freed last (this pins the tie rule). */
static void best_ties_take_the_newest(void) {
    heap h;
    heap_init(&h, memory, sizeof memory, BEST_FIT);
    char *x = heap_alloc(&h, 200);
    heap_alloc(&h, 1);
    char *y = heap_alloc(&h, 200);
    heap_alloc(&h, 1);
    heap_free(&h, x);
    heap_free(&h, y);
    CHECK(heap_alloc(&h, 100) == y);
}

/* Random work. Each live block is filled with its own byte, so any overlap shows up. */
static void random_work(policy how, unsigned seed) {
    enum { SLOTS = 300 };
    char *p[SLOTS] = {0};
    size_t n[SLOTS] = {0};
    heap h;
    heap_init(&h, memory, sizeof memory, how);
    srand(seed);
    for (int step = 0; step < 20000; step++) {
        int i = rand() % SLOTS;
        if (p[i]) {
            for (size_t k = 0; k < n[i]; k++) CHECK(p[i][k] == (char)i);
            CHECK(heap_free(&h, p[i]));
            p[i] = NULL;
        } else {
            n[i] = rand() % (rand() % 8 ? 200 : 9000);
            p[i] = heap_alloc(&h, n[i]);
            if (p[i]) memset(p[i], i, n[i]);
        }
        if (step % 16 == 0) CHECK(heap_check(&h));
    }
    for (int i = 0; i < SLOTS; i++) CHECK(heap_free(&h, p[i]));
    CHECK(h.top == h.base && heap_check(&h));
}

int main(void) {
    best_picks_the_tightest();
    best_ties_take_the_newest();
    for (policy how = FIRST_FIT; how <= SIZE_CLASSES; how++) {
        by_hand(how);
        misuse(how);
        small_rest_is_reused(how);
        fills_to_the_last_byte(how);
        for (unsigned seed = 1; seed <= 5; seed++) random_work(how, seed);
        printf("ok %s\n", NAME[how]);
    }
}
