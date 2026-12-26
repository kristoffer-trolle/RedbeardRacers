/* Linear (bump) allocator. All runtime memory comes from a few fixed arenas
 * carved once at startup: no malloc/free during gameplay, no fragmentation,
 * freeing a whole level/cell is a single pointer reset. */
#ifndef BRW_ARENA_H
#define BRW_ARENA_H

#include "base.h"
#include <stdio.h>

typedef struct {
    u8 *base;
    size_t size, used, peak;
    const char *name;
} Arena;

void arena_init(Arena *a, void *mem, size_t size, const char *name);
void *arena_alloc(Arena *a, size_t size, size_t align); /* NULL when full */
static inline size_t arena_mark(const Arena *a) { return a->used; }
static inline void arena_reset_to(Arena *a, size_t mark) { a->used = mark; }

/* Reads a whole file into the arena (32-byte aligned for GX DMA). */
void *arena_load_file(Arena *a, const char *path, size_t *out_size);
void arena_pack_open(Arena *a, const char *root); /* own.bin, music.bin, pack.bin in root, those that exist */
FILE *arena_fopen(const char *path, u32 *base, u32 *size); /* a data file (loose or packed) to read in pieces; base, size: may be NULL */
int arena_file_there(const char *path);
void *arena_load_file_max(Arena *a, const char *path, size_t *out_size, size_t keep);
u32 arena_file_size(const char *path);                       /* 0 = no such file (no read) */
int arena_read_into(const char *path, void *dst, u32 size); /* background-safe read into dst; 1 = ok */
int arena_read_main(const char *path, void *dst, u32 size); /* the same from the main thread */
extern double g_io_time;
extern u32 g_io_files, g_io_kb;

#endif
