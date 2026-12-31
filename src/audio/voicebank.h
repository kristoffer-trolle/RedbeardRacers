/* The voice bank (round 69e): spoken lines are no longer all loaded at the start (17 MB on PC, the 3DS could not hold
 * them). Each set ("voices_tts/pir_n%d.bra") keeps ONE ready line in memory (read at the start); the moment it is
 * picked, the next one streams in in the background (one read at a time, a short gap between reads, a low-priority thread). A line that has been picked is "spent": once it can no longer be playing (its
 * length + the speech queue's wait) its memory goes back to the pool and a fresh line - one not said since the set was
 * last gone through - is read in its place. All sets share one pool (first fit over a sorted block list).
 * Only the main thread touches the bank; the background job (plat_bg_run) only reads a file into a block set aside
 * for it. */
#ifndef BRW_VOICEBANK_H
#define BRW_VOICEBANK_H

#include "audio.h"

typedef struct VoiceSet VoiceSet;

/* pool: bytes for all resident lines (from the arena). root: the data folder */
void vb_init(Arena *a, const char *root, size_t pool);
/* registers files fmt % 0 .. max-1 (missing ones skipped); one line is read at once. NULL: no file (or no bank) */
VoiceSet *vb_set(const char *fmt, int max);
int vb_count(const VoiceSet *v); /* files of the set on disk (0 for NULL) */
/* a fresh line (marked spent - it is replaced after it has played), or NULL if none is in memory right now */
const Sound *vb_pick(VoiceSet *v, u32 rnd);
void vb_only(VoiceSet *v, int file); /* from now on only this file of the set (its number): for a line that must be the right one - ask some time before */
void vb_done(const Sound *s); /* the speech queue: this line has finished / was dropped - its memory can go now (any Sound: ignored if not ours) */
void vb_update(double now); /* once a frame: frees spent lines, starts the next background read */
void vb_urgent(VoiceSet *v); /* 17-12: v needs a line soon (a boss is out) - makes room for it if the pool is full (a vb_pick in vain does the same by itself: the line is there next time) */
void vb_stats(int *resident, int *loading, size_t *used, size_t *pool);

#endif
