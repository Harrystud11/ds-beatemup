/* sprites.h - original pixel art drawn as ASCII maps, converted at runtime.
 * Every sprite uses the same letter palette system; each character has its
 * own 128-entry colour table (see sprites.c and sprites_enemies.c).
 */
#ifndef SPRITES_H
#define SPRITES_H
#include "gfx.h"

extern const u16 pal_hero[128];
extern const u16 pal_grunt[128];
extern const u16 pal_bruiser[128];
extern const u16 pal_boss[128];

/* Jax Mercer (player), 32x32 frames, faces right. */
extern const Sprite spr_hero_idle;
extern const Sprite spr_hero_walk1;
extern const Sprite spr_hero_walk2;
extern const Sprite spr_hero_punch;
extern const Sprite spr_hero_kick;
extern const Sprite spr_hero_jump;
extern const Sprite spr_hero_hurt;

/* Rust Rat grunt, 32x32. */
extern const Sprite spr_grunt_idle;
extern const Sprite spr_grunt_walk1;
extern const Sprite spr_grunt_walk2;
extern const Sprite spr_grunt_punch;
extern const Sprite spr_grunt_hurt;

/* Slugger bruiser, 32x32. */
extern const Sprite spr_bruiser_idle;
extern const Sprite spr_bruiser_walk1;
extern const Sprite spr_bruiser_punch;
extern const Sprite spr_bruiser_hurt;

/* Baron Vex (boss), 32x32. */
extern const Sprite spr_boss_idle;
extern const Sprite spr_boss_walk1;
extern const Sprite spr_boss_walk2;
extern const Sprite spr_boss_punch;
extern const Sprite spr_boss_hurt;

#endif
