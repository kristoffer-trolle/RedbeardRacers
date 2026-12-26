/* Basic types and helpers shared by all modules. C99, no dependencies. */
#ifndef BRW_BASE_H
#define BRW_BASE_H

#include <stddef.h>
#include <stdint.h>
#include <stdio.h>

typedef uint8_t u8;
typedef int8_t s8;
typedef uint16_t u16;
typedef int16_t s16;
typedef uint32_t u32;
typedef uint64_t u64;
typedef int32_t s32;
typedef int64_t s64;
typedef float f32;

#define ARRAY_LEN(a) ((int)(sizeof(a) / sizeof((a)[0])))
#undef MIN
#undef MAX
#define MIN(a, b) ((a) < (b) ? (a) : (b))
#define MAX(a, b) ((a) > (b) ? (a) : (b))
#define CLAMP(x, lo, hi) MIN(MAX(x, lo), hi)
#define ALIGN_UP(x, a) (((x) + ((a)-1)) & ~((size_t)(a)-1))

#if defined(__GNUC__)
#define LIKELY(x) __builtin_expect(!!(x), 1)
#define UNLIKELY(x) __builtin_expect(!!(x), 0)
#else
#define LIKELY(x) (x)
#define UNLIKELY(x) (x)
#endif

void log_msg(const char *fmt, ...);
#define LOG(...) log_msg(__VA_ARGS__)
/* 16-12: the small log file every player has (a fault leaves a trace to send us): path gets the lines, at cap bytes
 * it becomes old (the one before is deleted) and a new one starts - at most 2 x cap on the card. A start moves the last game's
 * log to old too (a crash's log survives the next start). Light: while loading (live) flushed every 0.2 s, in the game every 5 s
 * and at most 20 lines a second; a line that looks like a fault is flushed at once. (Tests / BRW_LOG=1: the full log instead.) */
#define LOG_CAP (50 * 1024)
void log_rolling(const char *path, const char *old);
void log_live(int on); /* 1 while loading, 0 in the game */

#endif
