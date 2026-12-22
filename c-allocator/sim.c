/* Replays a recorded program through one allocator: sim <trace> <0..3>. Prints memory and time per call. */
#define _GNU_SOURCE
#include "heap.h"
#include <malloc.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <sys/mman.h>
#include <time.h>
#include <unistd.h>

typedef struct { int32_t slot, bytes; } call; /* bytes is -1 for a free */
static const char *NAME[] = {"first fit", "best fit", "size classes", "glibc malloc"};
enum { GLIBC = 3 };
static const size_t ARENA = (size_t)1 << 30;
static char *heap_start;

static void *pages(size_t n) { /* straight from the kernel, so our own needs do not disturb glibc's heap */
    void *p = mmap(NULL, n, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS | MAP_NORESERVE, -1, 0);
    if (p == MAP_FAILED) { perror("mmap"); exit(1); }
    return p;
}

/* One full replay. Returns nanoseconds. With grown set, it also tracks how far glibc's heap grew. */
static double replay(const call *c, size_t n, char **live, int which, heap *h, size_t *grown) {
    struct timespec a, b;
    clock_gettime(CLOCK_MONOTONIC, &a);
    for (size_t i = 0; i < n; i++) {
        if (c[i].bytes < 0) {
            if (which == GLIBC) free(live[c[i].slot]);
            else heap_free(h, live[c[i].slot]);
            live[c[i].slot] = NULL;
        } else {
            char *p = which == GLIBC ? malloc(c[i].bytes) : heap_alloc(h, c[i].bytes);
            if (!p) { fputs("out of memory\n", stderr); exit(1); }
            *p = 1; /* touch it, as the real program would */
            live[c[i].slot] = p;
            if (grown && (size_t)((char *)sbrk(0) - heap_start) > *grown) *grown = (char *)sbrk(0) - heap_start;
        }
    }
    clock_gettime(CLOCK_MONOTONIC, &b);
    return (b.tv_sec - a.tv_sec) * 1e9 + (b.tv_nsec - a.tv_nsec);
}

int main(int argc, char **argv) {
    if (argc != 3 || argv[2][0] < '0' || argv[2][0] > '3') { fputs("usage: sim trace 0..3\n", stderr); return 2; }
    int which = argv[2][0] - '0';
    heap_start = sbrk(0); /* before the first malloc, or glibc's first chunk goes uncounted */
    mallopt(M_MMAP_THRESHOLD, 32 << 20); /* keep all of glibc's blocks in one heap we can measure */
    mallopt(M_TOP_PAD, 0);
    FILE *f = fopen(argv[1], "rb");
    if (!f) { perror(argv[1]); return 1; }
    fseek(f, 0, SEEK_END);
    size_t n = ftell(f) / sizeof(call);
    rewind(f);
    setvbuf(f, NULL, _IONBF, 0);
    call *c = pages(n * sizeof *c);
    if (fread(c, sizeof *c, n, f) != n) return 1;
    fclose(f);

    int slots = 0;
    for (size_t i = 0; i < n; i++) if (c[i].slot >= slots) slots = c[i].slot + 1;
    int32_t *held = pages(slots * sizeof *held);
    size_t now = 0, most = 0;
    for (size_t i = 0; i < n; i++) {
        if (c[i].bytes < 0) now -= held[c[i].slot];
        else now += held[c[i].slot] = c[i].bytes;
        if (now > most) most = now;
    }

    char **live = pages(slots * sizeof *live), *arena = pages(ARENA);
    heap h;
    size_t used = 0;
    enum { RUNS = 9 };
    double best = 1e18;
    for (int run = 0; run < RUNS; run++) { /* the first run measures memory, the rest measure time */
        heap_init(&h, arena, ARENA, which == GLIBC ? FIRST_FIT : (policy)which);
        double ns = replay(c, n, live, which, &h, !run && which == GLIBC ? &used : NULL);
        if (!run && which != GLIBC) used = h.peak - h.base;
        if (run && ns < best) best = ns;
        for (int s = 0; s < slots; s++) {
            if (which == GLIBC) free(live[s]);
            live[s] = NULL;
        }
    }
    printf("| %s | %.2f MB | %.2f MB | %.0f%% | %.0f ns |\n", NAME[which], most / 1e6, used / 1e6,
           100.0 * used / most - 100, best / n);
}
