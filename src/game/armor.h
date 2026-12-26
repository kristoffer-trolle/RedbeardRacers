/* The armour smith (16-12): a forge outside the knights' castle (world: knights.c armor_smith). In front of the anvil
 * X buys a knight's armour for ARMOR_PRICE gold: a silver breastplate over his chest (actor_armor_model), a silver bar under his
 * health bar. It takes every hit (combat_damage) until it is gone - ARMOR_HP - then he gets hurt again. Bought again: as good as new. */
#ifndef BRW_ARMOR_H
#define BRW_ARMOR_H

#include "play.h"

void armor_init(Actor *hero, Arena *a);  /* the breastplate fitted to his figure */
int armor_near(const World *w, Vec3 p);  /* at the anvil (on foot) */
int armor_buy(Play *p);                  /* X at the anvil: 1 = bought */
void armor_update(Play *p, f32 dt);      /* on him or not; the clank when it breaks */
void armor_set_sounds(Sound *const s[4]); /* 16-12: metal clangs when it is hit (Kenney Impact Sounds, impactPlate_medium) */

#endif
