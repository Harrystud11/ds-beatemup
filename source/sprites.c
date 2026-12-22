/* sprites.c - original pixel art for NEON ALLEY RUMBLE.
 *
 * Each frame is a grid of characters. A character picks a colour from the
 * frame's palette ('.' and ' ' are transparent).
 *
 * Shared letters:
 *   K outline, S skin, s skin shade, e eye, E eye glint
 *   H hair, h hair highlight, J jacket, j jacket shade, L jacket light
 *   W shirt, w shirt shade, P trousers, p trousers light, q trousers dark
 *   B shoe, b shoe accent, g sole, Y glove, y glove shade
 */
#include "sprites.h"

#define C(r, g, b) RGB(r, g, b)

/* ------------------------------------------------------------ palettes --- */

const u16 pal_hero[128] = {
	['K'] = C(18, 14, 28),
	['H'] = C(38, 30, 58), ['h'] = C(78, 62, 112),
	['S'] = C(250, 202, 156), ['s'] = C(208, 144, 100),
	['e'] = C(28, 22, 48), ['E'] = C(255, 255, 255),
	['J'] = C(228, 72, 46), ['j'] = C(168, 42, 32), ['L'] = C(255, 148, 64),
	['W'] = C(240, 244, 250), ['w'] = C(180, 188, 208),
	['P'] = C(58, 92, 176), ['p'] = C(98, 136, 216), ['q'] = C(36, 60, 124),
	['B'] = C(244, 244, 244), ['b'] = C(216, 48, 40), ['g'] = C(136, 144, 160),
	['Y'] = C(255, 210, 74), ['y'] = C(204, 144, 32),
};

/* ---------------------------------------------------------------- JAX ---- */

static const char *const hero_idle_rows[] = {
	"................................", /* 0 */
	"................................", /* 1 */
	"...........KK..KK..KK...........", /* 2 */
	"..........KHHKKHHKKHHK..........", /* 3 */
	".........KHHHHHHHHHHHHK.........", /* 4 */
	".........KHHhhHHHHhhHHK.........", /* 5 */
	"........KHHHHHHHHHHHHHHK........", /* 6 */
	"........KHHSSSSSSSSSSHHK........", /* 7 */
	".........KSSSSSSSSSSSSK.........", /* 8 */
	".........KSSSSSSSSSSSSK.........", /* 9 */
	".........KSSSeESSSSeESK.........", /* 10 */
	".........KSSSeeSSSeeSSK.........", /* 11 */
	".........KSSSSSSSSSSsSK.........", /* 12 */
	".........KSSSSSSSSssSSK.........", /* 13 */
	"..........KSSSSSSSSSSK..........", /* 14 */
	"............KSSSSK..............", /* 15 */
	"..........KLWWWWWWWWLK..........", /* 16 */
	"......KJjKKJJJWWWWJJJKJjK.......", /* 17 */
	"......KJjKKJjJWWWWJjJKJjK.......", /* 18 */
	"......KJjKKJjJWWwWJjJKJjK.......", /* 19 */
	"......KJjKKJJJYYYYJJJKJjK.......", /* 20 */
	".....KYYYKKJJJJJJJJJJKYYYK......", /* 21 */
	".....KYyYKKPPPPPPPPPPKYyYK......", /* 22 */
	".....KYyYKKPpPPKKPPpPKYyYK......", /* 23 */
	"......KKK.KPpPPKKPPpPK.KKK......", /* 24 */
	"..........KPPpPKKPPpPK..........", /* 25 */
	"..........KPqPPKKPPqPK..........", /* 26 */
	"..........KqPPKKKPPqPK..........", /* 27 */
	"..........KBBBBKKBBBBBK.........", /* 28 */
	".........KBbBBBKKbBBBBbK........", /* 29 */
	".........KgggggKKggggggK........", /* 30 */
	"................................", /* 31 */
};
const Sprite spr_hero_idle = { hero_idle_rows, 32, 32 };

/* Walk 1: legs stride apart, arms swing up. */
static const char *const hero_walk1_rows[] = {
	"................................",
	"................................",
	"...........KK..KK..KK...........",
	"..........KHHKKHHKKHHK..........",
	".........KHHHHHHHHHHHHK.........",
	".........KHHhhHHHHhhHHK.........",
	"........KHHHHHHHHHHHHHHK........",
	"........KHHSSSSSSSSSSHHK........",
	".........KSSSSSSSSSSSSK.........",
	".........KSSSSSSSSSSSSK.........",
	".........KSSSeESSSSeESK.........",
	".........KSSSeeSSSeeSSK.........",
	".........KSSSSSSSSSSsSK.........",
	".........KSSSSSSSSssSSK.........",
	"..........KSSSSSSSSSSK..........",
	"............KSSSSK..............",
	"..........KLWWWWWWWWLK..........",
	"......KJjKKJJJWWWWJJJKJjK.......",
	"......KJjKKJjJWWWWJjJKJjK.......",
	"......KJjKKJjJWWwWJjJKJjK.......",
	"......KJjKKJJJYYYYJJJKJjK.......",
	".....KYYYKKJJJJJJJJJJKYYYK......",
	".....KYyYKKPPPPPPPPPPKYyYK......",
	"..........KPpPK..KPpPK..........",
	".........KPpPK....KPpPK.........",
	".........KPpPK....KPpPK.........",
	"........KPqPK......KPqPK........",
	"........KPqPK......KPqPK........",
	"........KPqPK......KPqPK........",
	".......KbBBBBK.....KBBBBBK......",
	".......KgggggK.....KgggggK......",
	"................................",
};
const Sprite spr_hero_walk1 = { hero_walk1_rows, 32, 32 };

/* Walk 2: legs pass each other, arms down. */
static const char *const hero_walk2_rows[] = {
	"................................",
	"................................",
	"...........KK..KK..KK...........",
	"..........KHHKKHHKKHHK..........",
	".........KHHHHHHHHHHHHK.........",
	".........KHHhhHHHHhhHHK.........",
	"........KHHHHHHHHHHHHHHK........",
	"........KHHSSSSSSSSSSHHK........",
	".........KSSSSSSSSSSSSK.........",
	".........KSSSSSSSSSSSSK.........",
	".........KSSSeESSSSeESK.........",
	".........KSSSeeSSSeeSSK.........",
	".........KSSSSSSSSSSsSK.........",
	".........KSSSSSSSSssSSK.........",
	"..........KSSSSSSSSSSK..........",
	"............KSSSSK..............",
	"..........KLWWWWWWWWLK..........",
	"......KJjKKJJJWWWWJJJKJjK.......",
	"......KJjKKJjJWWWWJjJKJjK.......",
	"......KJjKKJjJWWwWJjJKJjK.......",
	"......KJjKKJJJYYYYJJJKJjK.......",
	".....KYYYKKJJJJJJJJJJKYYYK......",
	".....KYyYKKPPPPPPPPPPKYyYK......",
	"..........KPpPK.KPpPK...........",
	"..........KPpPK.KPpPK...........",
	"..........KPpPK.KPpPK...........",
	"..........KPqPK.KPqPK...........",
	"..........KPqPK.KPqPK...........",
	"..........KPqPK.KPqPK...........",
	"..........KBBBBKKBBBBK..........",
	"..........KggggKKggggK..........",
	"................................",
};
const Sprite spr_hero_walk2 = { hero_walk2_rows, 32, 32 };

/* Punch: right arm and gold glove shoot forward. */
static const char *const hero_punch_rows[] = {
	"................................",
	"................................",
	"...........KK..KK..KK...........",
	"..........KHHKKHHKKHHK..........",
	".........KHHHHHHHHHHHHK.........",
	".........KHHhhHHHHhhHHK.........",
	"........KHHHHHHHHHHHHHHK........",
	"........KHHSSSSSSSSSSHHK........",
	".........KSSSSSSSSSSSSK.........",
	".........KSSSSSSSSSSSSK.........",
	".........KSSSeESSSSeESK.........",
	".........KSSSeeSSSeeSSK.........",
	".........KSSSSSSSSSSsSK.........",
	".........KSSSSSSSSssSSK.........",
	"..........KSSSSSSSSSSK..........",
	"............KSSSSK..............",
	"..........KLWWWWWWWWLK......KKKK",
	"......KJjKKJJJWWWWJJJKKJJKYYYYYK",
	"......KJjKKJjJWWWWJjJKKJjKYYyYYK",
	"......KJjKKJjJWWwWJjJKKjjKYYyyYK",
	"......KJjKKJJJYYYYJJJK....KYYYYK",
	".....KYYYKKJJJJJJJJJJK....KKKKK.",
	".....KYyYKKPPPPPPPPPPK..........",
	"......KKK.KPpPPKKPPpPK..........",
	"..........KPPpPKKPPpPK..........",
	"..........KPqPPKKPPqPK..........",
	"..........KqPPKKKPPqPK..........",
	"..........KBBBBKKBBBBBK.........",
	".........KBbBBBKKbBBBBbK........",
	".........KgggggKKggggggK........",
	"................................",
	"................................",
};
const Sprite spr_hero_punch = { hero_punch_rows, 32, 32 };

/* Kick: front leg shoots out, back arm tucked. */
static const char *const hero_kick_rows[] = {
	"................................",
	"................................",
	"...........KK..KK..KK...........",
	"..........KHHKKHHKKHHK..........",
	".........KHHHHHHHHHHHHK.........",
	".........KHHhhHHHHhhHHK.........",
	"........KHHHHHHHHHHHHHHK........",
	"........KHHSSSSSSSSSSHHK........",
	".........KSSSSSSSSSSSSK.........",
	".........KSSSSSSSSSSSSK.........",
	".........KSSSeESSSSeESK.........",
	".........KSSSeeSSSeeSSK.........",
	".........KSSSSSSSSSSsSK.........",
	".........KSSSSSSSSssSSK.........",
	"..........KSSSSSSSSSSK..........",
	"............KSSSSK..............",
	"..........KLWWWWWWWWLK..........",
	"......KJjKKJJJWWWWJJJK..........",
	"......KJjKKJjJWWWWJjJK..........",
	"......KJjKKJjJWWwWJjJK..........",
	"......KJjKKJJJYYYYJJJK.....KKK..",
	".....KYYYKKJJJJJJJJJJKKPPPPKBBBK",
	".....KYyYKKPPPPPPPPPPKKPppPKBBBK",
	"......KKK.KPpPK.......KPppPKbbBK",
	"..........KPpPK.......KqqqqKgggK",
	"..........KPpPK............KKK..",
	"..........KPqPK.................",
	"..........KPqPK.................",
	"..........KPqPK.................",
	".........KBbBBBK................",
	".........KgggggK................",
	"................................",
};
const Sprite spr_hero_kick = { hero_kick_rows, 32, 32 };

/* Jump: arms raised, knees tucked. The game lifts the whole frame. */
static const char *const hero_jump_rows[] = {
	"................................",
	"................................",
	"...........KK..KK..KK...........",
	"..........KHHKKHHKKHHK..........",
	".........KHHHHHHHHHHHHK.........",
	".........KHHhhHHHHhhHHK.........",
	"........KHHHHHHHHHHHHHHK........",
	"........KHHSSSSSSSSSSHHK........",
	".........KSSSSSSSSSSSSK.........",
	".........KSSSSSSSSSSSSK.........",
	"....KYYYKKSSSeESSSSeESKKYYYK....",
	"....KYYYKKSSSeeSSSeeSSKKYYYK....",
	"....KyyYKKSSSSSSSSSSsSKKyyYK....",
	".....KJjKKSSSSSSSSssSSKKJjK.....",
	".....KJjK.KSSSSSSSSSSK.KJjK.....",
	".....KJjK...KSSSSK.....KJjK.....",
	".....KJjK.KLWWWWWWWWLK.KJjK.....",
	".....KJjK.KJJJWWWWJJJK.KJjK.....",
	".....KJjK.KJjJWWWWJjJK.KJjK.....",
	".....KJjK.KJjJWWwWJjJK.KjjK.....",
	"..........KJJJYYYYJJJK..........",
	"..........KJJJJJJJJJJK..........",
	"..........KPPPPPPPPPPK..........",
	"........KPpPK......KPpPK........",
	".......KBBBBBK....KBBBBBBK......",
	".......KgggggK....KggggggK......",
	"................................",
	"................................",
	"................................",
	"................................",
	"................................",
	"................................",
};
const Sprite spr_hero_jump = { hero_jump_rows, 32, 32 };

/* Hurt: arms fly up, eyes shut, mouth open. */
static const char *const hero_hurt_rows[] = {
	"................................",
	"................................",
	"...........KK..KK..KK...........",
	"..........KHHKKHHKKHHK..........",
	".........KHHHHHHHHHHHHK.........",
	".........KHHhhHHHHhhHHK.........",
	"........KHHHHHHHHHHHHHHK........",
	"........KHHSSSSSSSSSSHHK........",
	".........KSSSSSSSSSSSSK.........",
	".........KSSSSSSSSSSSSK.........",
	"....KYYYKKSSSssSSSSssSKKYYYK....",
	"....KYYYKKSSSSSSSSSSSSKKYYYK....",
	"....KyyYKKSSSSSSSSeeSSKKyyYK....",
	".....KJjKKSSSSSSSSssSSKKJjK.....",
	".....KJjK.KSSSSSSSSSSK.KJjK.....",
	".....KJjK...KSSSSK.....KJjK.....",
	".....KJjK.KLWWWWWWWWLK.KJjK.....",
	".....KJjK.KJJJWWWWJJJK.KJjK.....",
	".....KJjK.KJjJWWWWJjJK.KJjK.....",
	".....KJjK.KJjJWWwWJjJK.KjjK.....",
	"..........KJJJYYYYJJJK..........",
	"..........KJJJJJJJJJJK..........",
	"..........KPPPPPPPPPPK..........",
	"..........KPpPPKKPPpPK..........",
	"..........KPPpPKKPPpPK..........",
	"..........KPPpPKKPPpPK..........",
	"..........KPqPPKKPPqPK..........",
	"..........KqPPKKKPPqPK..........",
	"..........KBBBBKKBBBBBK.........",
	".........KBbBBBKKbBBBBbK........",
	".........KgggggKKggggggK........",
	"................................",
};
const Sprite spr_hero_hurt = { hero_hurt_rows, 32, 32 };
