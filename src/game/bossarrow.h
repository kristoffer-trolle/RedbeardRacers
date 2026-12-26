/* 19-12 (the player could not find the event bosses): a small arrow at the screen's edge for each boss that is out,
 * pointing to him - Basil-Brine purple, Shadow Redbeard red, the knight army blue, the islanders' chief yellow */
#pragma once
#include "play.h"
void bossarrow_hud(const Play *p, int sw, int sh, f32 sc);
/* Redbeard is in a shop and a boss stands outside waiting for him: one of his lines now and then, so it is heard in there */
void bosswait_update(Play *p, f32 dt);
