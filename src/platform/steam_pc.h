/* Our pictures for the game's place in the player's Steam library (Windows only) */
#ifndef BRW_STEAM_PC_H
#define BRW_STEAM_PC_H
#include "../core/base.h"
void steam_pictures(void); /* once at the start */
int steam_shortcuts(const u8 *d, int n, u32 *ids, int max); /* this game's shortcuts in a shortcuts.vdf: their numbers */
#endif
