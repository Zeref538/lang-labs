/* Loaded into a real program with LD_PRELOAD. Writes every malloc, realloc and free to RECORD.<pid>. */
#define _GNU_SOURCE
#include <fcntl.h>
#include <stddef.h>
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>

extern void *__libc_malloc(size_t), *__libc_calloc(size_t, size_t), *__libc_realloc(void *, size_t);
extern void __libc_free(void *);
static struct { void *freed, *got; size_t bytes; } row[4096];
static int rows, fd = -1;

static void flush(void) {
    if (fd < 0) {
        char name[200];
        snprintf(name, sizeof name, "%s.%d", getenv("RECORD"), getpid());
        fd = open(name, O_CREAT | O_WRONLY | O_TRUNC, 0644);
    }
    if (write(fd, row, rows * sizeof *row) < 0) _exit(9);
    rows = 0;
}
static void note(void *freed, void *got, size_t bytes) { /* one thread only: fine for cc1, python and sqlite */
    row[rows].freed = freed, row[rows].got = got, row[rows].bytes = bytes;
    if (++rows == 4096) flush();
}
__attribute__((destructor)) static void done(void) { flush(); }

void *malloc(size_t n) { void *p = __libc_malloc(n); note(NULL, p, n); return p; }
void *calloc(size_t a, size_t b) { void *p = __libc_calloc(a, b); note(NULL, p, a * b); return p; }
void *realloc(void *old, size_t n) { void *p = __libc_realloc(old, n); note(old, p, n); return p; }
void free(void *p) { if (p) note(p, NULL, 0); __libc_free(p); }
