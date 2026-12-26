/* 19-12 (the player's fifth boss, a different kind): the Blacktron mutant. He lives only on the Ice Planet, at the Blacktron base
 * (World.bt_gate), and never leaves it: he comes for Redbeard only when he is close (MUT_SEE in peds.c), slowly, and never more than
 * MUT_LEASH from home - walk away and he goes home. Only his fist, but one blow and Redbeard is down. Lots of health (MUTANT_HP),
 * 10 gold coins when beaten, back MUT_RESPAWN later. Green: only a green glow round him (no beam, no edge arrow).
 * Memory: as the chief - far off only numbers, a figure (Ped.shadow = 4, peds.c mutant_walk) near. */
#ifndef BRW_MUTANT_H
#define BRW_MUTANT_H

#include "play.h"

void mutant_update(Play *p, f32 dt);
void mutant_glow(const Play *p); /* his green glow (after the tint) */
void mutant_hud(const Play *p, int sw, int sh, f32 sc); /* his green health bar near */

#endif
