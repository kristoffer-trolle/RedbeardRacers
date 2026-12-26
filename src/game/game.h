/* Game modes. Each runs its own loop until quit. */
#ifndef BRW_GAME_H
#define BRW_GAME_H

#include "../core/arena.h"

typedef struct {
    Arena *mem;
    const char *root;
    const char *shot;   /* test hook: screenshot path */
    int shot_frame;     /* frame to take it on */
} GameCtx;

int viewer_run(GameCtx *g);
int drive_run(GameCtx *g);

#endif
