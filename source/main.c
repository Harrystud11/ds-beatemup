/* ============================================================================
 *  NEON ALLEY RUMBLE  -  a small side-scrolling beat-'em-up for Nintendo DS
 *  Original story, characters and art. Written in C with libnds.
 *
 *  Screen 1 (top):    256x192 16-bit bitmap game view, drawn in software.
 *  Screen 2 (bottom): 256x192 16-bit bitmap HUD with touch buttons.
 *  Both buffers live in main RAM and are copied to VRAM during VBlank.
 * ========================================================================== */
#include <nds.h>
#include <nds/arm9/cache.h>
#include <nds/touch.h>
#include <nds/arm9/sound.h>
#include <stdlib.h>
#include "gfx.h"
#include "sprites.h"
#include "sfx.h"
#include "music.h"

#define FB_BYTES (SCREEN_W * SCREEN_H * 2)

/* ------------------------------------------------------------ constants --- */
#define FP        16          /* fixed point: 16 sub-pixels per pixel */
#define STAGE_W   1600        /* stage length in pixels */
#define CAM_MAX   (STAGE_W - SCREEN_W)
#define FLOOR_Y   148         /* feet y on screen at depth 0 */
#define Z_MAX     36          /* depth range in pixels (feet y 148..184) */
#define MAX_ENT   10          /* player + up to 8 enemies + spare */
#define WAVE_COUNT 5
#define HERO_MAX_HP 100

enum { K_HERO = 0, K_GRUNT, K_BRUISER, K_BOSS };
enum { ST_IDLE = 0, ST_WALK, ST_ATTACK, ST_JUMP, ST_HURT, ST_DOWN, ST_SPECIAL };
enum { GS_TITLE = 0, GS_PLAY, GS_PAUSE, GS_WIN, GS_LOSE };
enum { WS_WALK = 0, WS_FIGHT };

/* ---------------------------------------------------------------- types --- */
typedef struct {
	int active;
	int kind;
	int x, z;             /* world x and depth z, in 1/16 pixel */
	int vx, vz;           /* knockback velocity, in 1/16 pixel per frame */
	int facing;           /* +1 faces right, -1 faces left */
	int hp, maxhp;
	int state;
	int timer;            /* frames spent in the current state */
	int anim;             /* walk / idle animation counter */
	int atk;              /* attack id */
	int hitDone;          /* hit already applied for this attack */
	int flash;            /* white hit flash frames */
	int invuln;           /* invulnerable frames */
	int cooldown;         /* AI attack cooldown */
	int side;             /* AI preferred side of the hero: -1 left, +1 right */
	int zoff;             /* AI preferred depth offset, in pixels */
	int delay;            /* spawn delay before this enemy starts moving */
	int lieFlip;          /* direction the body lies in when knocked out */
} Ent;

typedef struct { unsigned char kind, count; } SpawnGroup;
typedef struct { short lockX; unsigned char ngroups; SpawnGroup groups[4]; } Wave;

typedef struct { int active; int x, z, y; int life, maxLife, type; u16 col; } Fx;

/* ------------------------------------------------------------ wave table --- */
static const Wave waves[WAVE_COUNT] = {
	{ 150, 1, { { K_GRUNT, 3 } } },
	{ 430, 2, { { K_GRUNT, 2 }, { K_GRUNT, 2 } } },
	{ 720, 2, { { K_GRUNT, 2 }, { K_GRUNT, 2 }, { K_BRUISER, 1 } } },
	{ 1010, 3, { { K_GRUNT, 2 }, { K_BRUISER, 1 }, { K_GRUNT, 2 } } },
	{ 1344, 2, { { K_GRUNT, 2 }, { K_BOSS, 1 } } },
};

/* player attacks: duration, hit frame, reach, damage, knockback, knockdown */
typedef struct { int dur, hit, reach, dmg, knock, down; } AtkDef;
static const AtkDef hero_atk[4] = {
	{ 14, 4, 28, 8, 46, 0 },      /* jab          */
	{ 14, 5, 30, 8, 56, 0 },      /* cross        */
	{ 22, 8, 36, 14, 120, 1 },    /* roundhouse   */
	{ 28, 6, 34, 16, 130, 1 },    /* jump kick    */
};
#define ATK_SPECIAL 4
#define SPECIAL_DUR 34
#define SPECIAL_HIT 10
#define SPECIAL_RADIUS 86
#define SPECIAL_DMG 30

/* enemy stats: hp, walk x, walk z, reach, damage, hit frame, duration, cooldown, score, weight, stun */
/* walk x and walk z are 1.5 times the base values (in 1/16 pixel per frame). */
typedef struct { int hp, sx, sz, reach, dmg, hit, dur, cd, score, weight, stun; } EnemyDef;
static const EnemyDef enemy_def[4] = {
	{ 100, 36, 22, 0, 0, 0, 0, 0, 0, 1, 0 },          /* hero placeholder */
	{ 22, 23, 18, 32, 8, 8, 22, 55, 100, 1, 14 },     /* grunt   */
	{ 60, 15, 12, 36, 14, 10, 30, 70, 250, 2, 8 },     /* bruiser */
	{ 150, 20, 14, 40, 20, 10, 34, 46, 1000, 3, 5 },   /* boss    */
};

/* ---------------------------------------------------------------- state --- */
static u16 fbMain[SCREEN_W * SCREEN_H];
static u16 fbSub[SCREEN_W * SCREEN_H];

static Ent ents[MAX_ENT];
static Ent *hero;
static Fx fx[16];

static int gameState = GS_TITLE;
static int frameCount;
static int stageFrames;
static int camX;
static int score;
static int ownedScore;        /* score banked at wave clears, for retry */
static int specialMeter;      /* 0..100 */
static int comboStage, comboTimer;
static int waveIndex, waveState, groupIndex, groupTimer;
static int shake, whiteFlash;
static int bannerTimer, bannerTimer2;
static char bannerLine[40];
static char bannerSub[40];
static int goArrow;
static int resultDelay;
static int winBonus;
static int loseAnim;

/* touch buttons (also drawn on the bottom screen) */
#define PAD_CX 58
#define PAD_CY 130
#define PAD_HALF 14
#define BTN_A_X 208
#define BTN_A_Y 128
#define BTN_A_R 19
#define BTN_B_X 160
#define BTN_B_Y 148
#define BTN_B_R 14
#define BTN_R_X 210
#define BTN_R_Y 88
#define BTN_R_R 14
#define BTN_ST_X 108
#define BTN_ST_Y 72
#define BTN_ST_W 40
#define BTN_ST_H 14
static int touchPadDir;       /* bit 0 up, 1 right, 2 down, 3 left */
static int touchA, touchB, touchR, touchStart;
static int uiPadDir, uiA, uiB, uiR, uiStart;   /* for highlighting */

/* -------------------------------------------------------------- utility --- */
static u32 hash32(u32 n)
{
	n = (n << 13) ^ n;
	return (n * (n * n * 15731u + 789221u) + 1376312589u) & 0x7fffffffu;
}

static int clamp(int v, int lo, int hi) { return v < lo ? lo : (v > hi ? hi : v); }
static int iabs(int v) { return v < 0 ? -v : v; }

static void play_sfx(const s8 *data, int len, int vol)
{
	soundPlaySample(data, SoundFormat_8Bit, len, 11025, vol, 64, false, 0);
}

/* Music runs on its own sound channel (0) as a looping sample. The sound
 * effects ask libnds for a free channel, so they never stop the music. */
#define MUS_CH   0
#define MUS_VOL  74
enum { MUS_TITLE = 0, MUS_STAGE, MUS_BOSS };

static int musicTrack = -1;   /* track now playing, -1 = silence */

static void music_stop(void)
{
	soundStop(1u << MUS_CH);
	musicTrack = -1;
}

static void music_play(int track)
{
	static const s8 *const data[3] = { mus_title, mus_stage, mus_boss };
	static const unsigned lens[3] = { sizeof(mus_title), sizeof(mus_stage), sizeof(mus_boss) };
	if (track == musicTrack) return;
	music_stop();
	if (track < 0) return;
	soundPreparePcm(MUS_CH | SOUND_START, MUS_VOL << 4, 64, soundTimerFromHz(11025),
	                SoundMode_Repeat, SoundFmt_Pcm8, data[track], 0, (unsigned)lens[track] >> 2);
	musicTrack = track;
}

/* Pause keeps the loop running but silent, so it resumes in place. */
static void music_mute(int mute)
{
	if (musicTrack < 0) return;
	soundChSetVolume(MUS_CH, (unsigned)((mute ? 0 : MUS_VOL) << 4));
}

/* Tiny fixed-width number formatting (iprintf in libnds ignores width flags). */
static char *put_str(char *d, const char *t)
{
	while (*t) *d++ = *t++;
	return d;
}

static char *put_num(char *d, int v, int digits)
{
	char t[12];
	int n = 0, i;
	if (v < 0) { *d++ = '-'; v = -v; }
	do { t[n++] = (char)('0' + v % 10); v /= 10; } while (v > 0 && n < 10);
	while (n < digits) t[n++] = '0';
	for (i = n - 1; i >= 0; i--) *d++ = t[i];
	return d;
}

static void fmt_label_num(char *b, const char *label, int v, int digits)
{
	char *d = put_str(b, label);
	d = put_num(d, v, digits);
	*d = 0;
}

static void set_banner(const char *line, const char *sub, int frames)
{
	int i;
	for (i = 0; line[i] && i < 39; i++) bannerLine[i] = line[i];
	bannerLine[i] = 0;
	for (i = 0; sub && sub[i] && i < 39; i++) bannerSub[i] = sub[i];
	bannerSub[i] = 0;
	bannerTimer = frames;
	bannerTimer2 = frames;
}

static const u16 *kind_pal(int kind)
{
	switch (kind) {
	case K_GRUNT: return pal_grunt;
	case K_BRUISER: return pal_bruiser;
	case K_BOSS: return pal_boss;
	default: return pal_hero;
	}
}

/* --------------------------------------------------------- sprite frames --- */
static const Sprite *hero_frame(const Ent *e)
{
	switch (e->state) {
	case ST_ATTACK:
		return (e->atk == 2 || e->atk == 3) ? &spr_hero_kick : &spr_hero_punch;
	case ST_JUMP: return &spr_hero_jump;
	case ST_SPECIAL: return &spr_hero_punch;
	case ST_HURT: return &spr_hero_hurt;
	case ST_WALK: return ((e->anim / 6) & 1) ? &spr_hero_walk1 : &spr_hero_walk2;
	default: return &spr_hero_idle;
	}
}

static const Sprite *enemy_frame(const Ent *e)
{
	int step = (e->anim / 7) & 1;
	if (e->state == ST_HURT || e->state == ST_DOWN) {
		switch (e->kind) {
		case K_BRUISER: return &spr_bruiser_hurt;
		case K_BOSS: return &spr_boss_hurt;
		default: return &spr_grunt_hurt;
		}
	}
	if (e->state == ST_ATTACK) {
		switch (e->kind) {
		case K_BRUISER: return &spr_bruiser_punch;
		case K_BOSS: return &spr_boss_punch;
		default: return &spr_grunt_punch;
		}
	}
	if (e->state == ST_WALK) {
		switch (e->kind) {
		case K_BRUISER: return &spr_bruiser_walk1;
		case K_BOSS: return step ? &spr_boss_walk1 : &spr_boss_walk2;
		default: return step ? &spr_grunt_walk1 : &spr_grunt_walk2;
		}
	}
	switch (e->kind) {
	case K_BRUISER: return &spr_bruiser_idle;
	case K_BOSS: return &spr_boss_idle;
	default: return &spr_grunt_idle;
	}
}

/* ------------------------------------------------------------- effects ----- */
static void add_fx(int type, int wx, int z, int y, int life, u16 col)
{
	int i;
	for (i = 0; i < 16; i++) {
		if (!fx[i].active) {
			fx[i].active = 1;
			fx[i].type = type;
			fx[i].x = wx;
			fx[i].z = z;
			fx[i].y = y;
			fx[i].life = life;
			fx[i].maxLife = life;
			fx[i].col = col;
			return;
		}
	}
}

static int count_enemies(void)
{
	int i, n = 0;
	for (i = 0; i < MAX_ENT; i++)
		if (ents[i].active && ents[i].kind != K_HERO) n++;
	return n;
}

static Ent *nearest_enemy(int wx, int z)
{
	int i, best = -1, bestD = 0x7fffffff;
	for (i = 0; i < MAX_ENT; i++) {
		Ent *e = &ents[i];
		int d;
		if (!e->active || e->kind == K_HERO || e->state == ST_DOWN) continue;
		d = iabs(e->x - wx) + iabs(e->z - z) * 2;
		if (d < bestD) { bestD = d; best = i; }
	}
	return best < 0 ? 0 : &ents[best];
}

/* ------------------------------------------------------------- spawning ---- */
static Ent *spawn_ent(int kind, int worldXpx, int zpx, int facing, int delay)
{
	int i;
	for (i = 0; i < MAX_ENT; i++) {
		Ent *e = &ents[i];
		if (!e->active) {
			const EnemyDef *d = &enemy_def[kind];
			e->active = 1;
			e->kind = kind;
			e->x = worldXpx * FP;
			e->z = clamp(zpx, 0, Z_MAX) * FP;
			e->vx = e->vz = 0;
			e->facing = facing >= 0 ? 1 : -1;
			e->hp = e->maxhp = kind == K_HERO ? HERO_MAX_HP : d->hp;
			e->state = ST_IDLE;
			e->timer = 0;
			e->anim = (int)(hash32((u32)(worldXpx * 31 + kind * 7)) % 64);
			e->atk = 0;
			e->hitDone = 0;
			e->flash = 0;
			e->invuln = 0;
			e->cooldown = 20 + (int)(hash32((u32)(worldXpx + kind)) % 40);
			e->side = (i & 1) ? 1 : -1;
			e->zoff = (int)(hash32((u32)(worldXpx * 13 + i)) % 15) - 7;
			e->delay = delay;
			e->lieFlip = 0;
			return e;
		}
	}
	return 0;
}

static void spawn_group(int index)
{
	const Wave *w = &waves[waveIndex];
	int g, n, k = 0;
	if (index >= w->ngroups) return;
	g = index;
	for (n = 0; n < w->groups[g].count; n++) {
		int kind = w->groups[g].kind;
		int rightSide = ((k + waveIndex + n) & 1) == 0;
		int wx, z, delay;
		if (kind == K_BOSS) {
			wx = camX + 262;
			z = 18;
			delay = 30;
		} else if (rightSide) {
			wx = camX + 262 + n * 18;
			z = 6 + (int)(hash32((u32)(waveIndex * 17 + index * 5 + n * 3 + 1)) % 26);
			delay = 8 + n * 22;
		} else {
			wx = camX - 10 - n * 18;
			z = 6 + (int)(hash32((u32)(waveIndex * 23 + index * 7 + n * 5 + 2)) % 26);
			delay = 12 + n * 22;
		}
		spawn_ent(kind, wx, z, rightSide ? -1 : 1, delay);
		k++;
	}
}

/* ------------------------------------------------------------- game reset -- */
static void start_game(void)
{
	int i;
	for (i = 0; i < MAX_ENT; i++) ents[i].active = 0;
	for (i = 0; i < 16; i++) fx[i].active = 0;
	hero = &ents[0];
	spawn_ent(K_HERO, 40, 20, 1, 0);
	camX = 0;
	score = 0;
	ownedScore = 0;
	specialMeter = 0;
	comboStage = 0;
	comboTimer = 0;
	stageFrames = 0;
	waveIndex = 0;
	waveState = WS_WALK;
	groupIndex = 0;
	groupTimer = 0;
	shake = 0;
	whiteFlash = 0;
	goArrow = 0;
	resultDelay = 0;
	winBonus = 0;
	loseAnim = 0;
	bannerTimer = 0;
	set_banner("NEON ALLEY", "STAGE 1", 90);
	music_play(MUS_STAGE);
	gameState = GS_PLAY;
}

/* -------------------------------------------------------- combat helpers --- */
static void damage_enemy(Ent *e, Ent *from, int dmg, int knock, int down)
{
	const EnemyDef *d = &enemy_def[e->kind];
	int dir = (e->x >= from->x) ? 1 : -1;
	int k = knock * 16 / d->weight;
	if (e->kind == K_BOSS) k = (knock * FP) / 6;
	e->hp -= dmg;
	e->flash = 4;
	if (from->kind == K_HERO) {
		specialMeter += 7;
		if (specialMeter > 100) specialMeter = 100;
	}
	add_fx(0, e->x, e->z, -20, 7, COL_WHITE);
	if (e->hp <= 0) {
		e->hp = 0;
		e->state = ST_DOWN;
		e->timer = 0;
		e->vx = dir * k * 3 / 2;
		e->lieFlip = dir < 0 ? 1 : 0;
		score += d->score;
		add_fx(0, e->x, e->z, -26, 10, RGB(255, 224, 96));
		play_sfx(sfx_ko, sfx_ko_len, 100);
		if (e->kind == K_BOSS) {
			shake = 14;
			set_banner("K.O.!", "BARON VEX IS DOWN", 110);
		}
	} else if (down) {
		e->state = ST_DOWN;
		e->timer = 0;
		e->vx = dir * k * 3 / 2;
		e->lieFlip = dir < 0 ? 1 : 0;
		play_sfx(sfx_heavy, sfx_heavy_len, 116);
	} else {
		e->state = ST_HURT;
		e->timer = d->stun;
		e->vx = dir * k;
		play_sfx(sfx_hit, sfx_hit_len, 108);
	}
}

static void hurt_hero(Ent *from, int dmg, int knock)
{
	int dir = (hero->x >= from->x) ? 1 : -1;
	if (hero->invuln > 0 || hero->state == ST_SPECIAL) return;
	hero->hp -= dmg;
	hero->flash = 4;
	hero->state = ST_HURT;
	hero->timer = 16;
	hero->invuln = 46;
	hero->vx = dir * knock;
	specialMeter += 5;
	if (specialMeter > 100) specialMeter = 100;
	shake = dmg >= 14 ? 8 : 5;
	comboStage = 0;
	add_fx(0, hero->x, hero->z, -20, 7, RGB(255, 120, 120));
	play_sfx(sfx_hurt, sfx_hurt_len, 112);
	if (hero->hp <= 0) {
		hero->hp = 0;
		loseAnim = 1;
	}
}

/* Player attack hits every enemy in reach in front. */
static void hero_attack_hit(Ent *p)
{
	int i;
	const AtkDef *a;
	int reach;
	if (p->atk == ATK_SPECIAL) {
		int r = SPECIAL_RADIUS * FP;
		shake = 12;
		whiteFlash = 3;
		add_fx(1, p->x, p->z, 0, 16, RGB(120, 240, 255));
		add_fx(1, p->x, p->z, 0, 20, RGB(255, 255, 255));
		play_sfx(sfx_special, sfx_special_len, 120);
		for (i = 0; i < MAX_ENT; i++) {
			Ent *e = &ents[i];
			int dx, dz;
			if (!e->active || e->kind == K_HERO || e->state == ST_DOWN) continue;
			dx = iabs(e->x - p->x);
			dz = iabs(e->z - p->z);
			if (dx <= r && dz <= 26 * FP) damage_enemy(e, p, SPECIAL_DMG, 120, 1);
		}
		return;
	}
	a = &hero_atk[p->atk];
	reach = a->reach;
	play_sfx(sfx_swing, sfx_swing_len, 80);
	for (i = 0; i < MAX_ENT; i++) {
		Ent *e = &ents[i];
		int dx, dz, inFront;
		if (!e->active || e->kind == K_HERO || e->state == ST_DOWN) continue;
		dx = e->x - p->x;
		dz = iabs(e->z - p->z);
		if (dz > 11 * FP) continue;
		inFront = (p->facing > 0) ? (dx >= -6 * FP && dx <= reach * FP) : (dx <= 6 * FP && dx >= -reach * FP);
		if (inFront) {
			damage_enemy(e, p, a->dmg, a->knock, a->down);
			if (a->down) { shake = 7; whiteFlash = 1; }
		}
	}
}

/* ------------------------------------------------------------ hero update -- */
static void update_hero(Ent *p, u32 held, u32 down)
{
	const EnemyDef *d = &enemy_def[K_HERO];
	int minX = (camX + 14) * FP;
	int maxX;
	int moving = 0;
	(void)d;

	/* knockback drift */
	p->x += p->vx; p->z += p->vz;
	if (p->vx > 0) p->vx -= p->vx / 5 + 1; else if (p->vx < 0) p->vx -= p->vx / 5 - 1;
	if (p->vz > 0) p->vz -= p->vz / 5 + 1; else if (p->vz < 0) p->vz -= p->vz / 5 - 1;

	if (p->flash > 0) p->flash--;
	if (p->invuln > 0) p->invuln--;
	if (comboTimer > 0) { comboTimer--; if (comboTimer == 0) comboStage = 0; }

	if (waveState == WS_FIGHT) maxX = (camX + SCREEN_W - 18) * FP;
	else maxX = (STAGE_W - 18) * FP;

	switch (p->state) {
	case ST_IDLE:
	case ST_WALK:
		/* movement (2 times the base speed) */
		if (held & (KEY_LEFT | KEY_LEFT)) {
			p->x -= 72; p->facing = -1; moving = 1;
		} else if (held & (KEY_RIGHT | KEY_RIGHT)) {
			p->x += 72; p->facing = 1; moving = 1;
		}
		if (held & (KEY_UP | KEY_UP)) { p->z -= 44; moving = 1; }
		else if (held & (KEY_DOWN | KEY_DOWN)) { p->z += 44; moving = 1; }

		/* attack */
		if (down & (KEY_A | KEY_A)) {
			p->state = ST_ATTACK;
			p->atk = comboStage;
			p->timer = 0;
			p->hitDone = 0;
			p->vx = p->vz = 0;
			if (!(held & (KEY_LEFT | KEY_RIGHT))) {
				Ent *n = nearest_enemy(p->x, p->z);
				if (n) p->facing = (n->x >= p->x) ? 1 : -1;
			}
		} else if (down & (KEY_B | KEY_B)) {
			p->state = ST_JUMP;
			p->timer = 0;
			play_sfx(sfx_jump, sfx_jump_len, 80);
		} else if ((down & (KEY_R | KEY_R)) && specialMeter >= 100) {
			p->state = ST_SPECIAL;
			p->atk = ATK_SPECIAL;
			p->timer = 0;
			p->hitDone = 0;
			p->invuln = SPECIAL_DUR + 12;
			specialMeter = 0;
			p->vx = p->vz = 0;
		}
		if (p->state == ST_IDLE || p->state == ST_WALK) {
			p->state = moving ? ST_WALK : ST_IDLE;
			if (moving) p->anim++; else p->anim = 0;
		}
		break;

	case ST_ATTACK: {
		const AtkDef *a = &hero_atk[p->atk];
		p->timer++;
		if (!p->hitDone && p->timer >= a->hit) { p->hitDone = 1; hero_attack_hit(p); }
		if (p->timer >= a->dur) {
			p->state = ST_IDLE;
			p->timer = 0;
			comboStage = (p->atk < 2) ? p->atk + 1 : 0;
			comboTimer = 24;
		}
		break;
	}

	case ST_JUMP:
		p->timer++;
		if (held & (KEY_LEFT | KEY_LEFT)) { p->x -= 40; p->facing = -1; }
		else if (held & (KEY_RIGHT | KEY_RIGHT)) { p->x += 40; p->facing = 1; }
		if (held & (KEY_UP | KEY_UP)) p->z -= 24;
		else if (held & (KEY_DOWN | KEY_DOWN)) p->z += 24;
		if ((down & (KEY_A | KEY_A)) && p->timer >= 3) {
			p->state = ST_ATTACK;
			p->atk = 3;
			p->timer = 0;
			p->hitDone = 0;
		} else if (p->timer >= 34) {
			p->state = ST_IDLE;
			p->timer = 0;
		}
		break;

	case ST_HURT:
		if (p->timer > 0) p->timer--;
		if (p->timer == 0) { p->state = ST_IDLE; p->vx = p->vz = 0; }
		break;

	case ST_SPECIAL:
		p->timer++;
		if (!p->hitDone && p->timer >= SPECIAL_HIT) { p->hitDone = 1; hero_attack_hit(p); }
		if (p->timer >= SPECIAL_DUR) { p->state = ST_IDLE; p->timer = 0; }
		break;

	default:
		p->state = ST_IDLE;
		break;
	}

	p->x = clamp(p->x, minX, maxX);
	p->z = clamp(p->z, 0, Z_MAX * FP);
	p->anim &= 0x3fffffff;
}

/* ----------------------------------------------------------- enemy update -- */
static int ai_attack_ready(Ent *e, Ent *p)
{
	const EnemyDef *d = &enemy_def[e->kind];
	int dx = (p->x - e->x) / FP;
	int dz = iabs((p->z - e->z) / FP);
	int adx = iabs(dx);
	if (e->kind == K_BOSS) return adx <= d->reach - 4 && dz <= 12;
	return adx <= d->reach - 6 && dz <= 10;
}

static void update_enemy(Ent *e, Ent *p)
{
	const EnemyDef *d = &enemy_def[e->kind];
	int px = e->x / FP, pz = e->z / FP;
	int ppx = p->x / FP, ppz = p->z / FP;
	int dx, dz, adz;
	int targetX, targetZ;
	int moving = 0;

	/* knockback drift */
	e->x += e->vx; e->z += e->vz;
	if (e->vx > 0) e->vx -= e->vx / 5 + 1; else if (e->vx < 0) e->vx -= e->vx / 5 - 1;
	if (e->vz > 0) e->vz -= e->vz / 5 + 1; else if (e->vz < 0) e->vz -= e->vz / 5 - 1;

	if (e->flash > 0) e->flash--;
	if (e->invuln > 0) e->invuln--;
	if (e->cooldown > 0) e->cooldown--;

	if (e->state == ST_DOWN) {
		e->timer++;
		e->x = clamp(e->x, -40 * FP, (STAGE_W + 40) * FP);
		e->z = clamp(e->z, 0, Z_MAX * FP);
		if (e->timer >= (e->hp <= 0 ? 54 : 64)) {
			if (e->hp <= 0) {
				e->active = 0;
			} else {
				e->state = ST_IDLE;
				e->timer = 0;
				e->invuln = 26;
				e->vx = e->vz = 0;
				e->cooldown = 26;
			}
		}
		return;
	}

	if (e->state == ST_HURT) {
		if (e->timer > 0) e->timer--;
		e->x = clamp(e->x, -40 * FP, (STAGE_W + 40) * FP);
		e->z = clamp(e->z, 0, Z_MAX * FP);
		if (e->timer == 0) { e->state = ST_IDLE; e->vx = e->vz = 0; }
		return;
	}

	if (e->state == ST_ATTACK) {
		e->timer++;
		if (!e->hitDone && e->timer >= d->hit) {
			int hx = (p->x - e->x) / FP;
			int hz = iabs((p->z - e->z) / FP);
			int front = (e->facing > 0) ? (hx >= -8 && hx <= d->reach + 4) : (hx <= 8 && hx >= -(d->reach + 4));
			e->hitDone = 1;
			play_sfx(sfx_swing, sfx_swing_len, 64);
			if (front && hz <= 12) {
				hurt_hero(e, d->dmg, e->kind == K_BOSS ? 110 : (e->kind == K_BRUISER ? 84 : 56));
			}
		}
		if (e->timer >= d->dur) {
			e->state = ST_IDLE;
			e->timer = 0;
			e->cooldown = d->cd + (int)(hash32((u32)(frameCount + e->x)) % 34);
		}
		return;
	}

	/* idle / walk: chase the hero */
	if (e->delay > 0) { e->delay--; e->state = ST_IDLE; return; }

	dx = ppx - px;
	dz = ppz - pz;
	adz = iabs(dz);
	e->facing = dx >= 0 ? 1 : -1;

	if (e->kind == K_BOSS) {
		/* the boss walks straight at the hero */
		targetX = ppx + (e->side < 0 ? -1 : 1) * (d->reach - 14);
		targetZ = ppz + e->zoff / 3;
	} else {
		targetX = ppx + e->side * (d->reach - 14);
		targetZ = ppz + e->zoff;
	}
	targetZ = clamp(targetZ, 0, Z_MAX);

	if (px < targetX - 1) { e->x += d->sx; moving = 1; }
	else if (px > targetX + 1) { e->x -= d->sx; moving = 1; }
	if (pz < targetZ - 1) { e->z += d->sz; moving = 1; }
	else if (pz > targetZ + 1) { e->z -= d->sz; moving = 1; }

	e->x = clamp(e->x, -40 * FP, (STAGE_W + 40) * FP);
	e->z = clamp(e->z, 0, Z_MAX * FP);

	/* do not crowd the hero if the hero is not there yet */
	if (e->delay == 0 && e->cooldown <= 0 && !loseAnim && ai_attack_ready(e, p) && adz <= 12 && e->invuln <= 0) {
		e->state = ST_ATTACK;
		e->timer = 0;
		e->hitDone = 0;
		e->vx = e->vz = 0;
		e->anim = 0;
		return;
	}

	e->state = moving ? ST_WALK : ST_IDLE;
	if (moving) e->anim++;
}

/* keep enemies from standing inside each other (depth nudge) */
static void separate_enemies(void)
{
	int i, j;
	for (i = 1; i < MAX_ENT; i++) {
		Ent *a = &ents[i];
		if (!a->active || a->state == ST_DOWN) continue;
		for (j = i + 1; j < MAX_ENT; j++) {
			Ent *b = &ents[j];
			int dx, dz;
			if (!b->active || b->state == ST_DOWN) continue;
			dx = iabs(a->x - b->x) / FP;
			dz = iabs(a->z - b->z) / FP;
			if (dx < 12 && dz < 7) {
				int dir = (b->z >= a->z) ? 1 : -1;
				b->z = clamp(b->z + dir * 12, 0, Z_MAX * FP);
				a->z = clamp(a->z - dir * 6, 0, Z_MAX * FP);
			}
		}
	}
}

/* ------------------------------------------------------------ wave update -- */
static void update_waves(void)
{
	const Wave *w = &waves[waveIndex];
	int alive = count_enemies();
	int target;
	int i;

	if (waveState == WS_WALK) {
		target = clamp((hero->x / FP) - 108, 0, CAM_MAX);
		if (camX < target) camX += (target - camX) < 3 ? (target - camX) : 3;
		else if (camX > target) camX -= (camX - target) < 3 ? (camX - target) : 3;
		if (camX >= w->lockX) {
			char line[24];
			camX = w->lockX;
			waveState = WS_FIGHT;
			groupIndex = 1;
			groupTimer = 0;
			goArrow = 0;
			spawn_group(0);
			/* "WAVE n" banner */
			line[0] = 'W'; line[1] = 'A'; line[2] = 'V'; line[3] = 'E'; line[4] = ' ';
			line[5] = (char)('1' + waveIndex); line[6] = 0;
			if (waveIndex == WAVE_COUNT - 1) {
				/* final wave: banner is set when the boss walks in */
				bannerTimer = 0;
			} else {
				set_banner(line, "", 70);
			}
		}
	} else {
		camX = w->lockX;
		if (groupTimer < 1000) groupTimer++;
		if (groupIndex < w->ngroups) {
			int pendingBoss = w->groups[groupIndex].kind == K_BOSS;
			int need = pendingBoss ? 0 : 1;
			if (alive <= need && groupTimer > 34) {
				if (pendingBoss) {
					set_banner("BARON VEX", "BOSS OF THE CHROME SYNDICATE", 110);
					music_play(MUS_BOSS);
					play_sfx(sfx_boss, sfx_boss_len, 120);
				}
				spawn_group(groupIndex);
				groupIndex++;
				groupTimer = 0;
			}
		} else if (alive == 0) {
			/* wave cleared */
			if (waveIndex >= WAVE_COUNT - 1) {
				gameState = GS_WIN;
				winBonus = (300 - stageFrames / 60) * 10;
				if (winBonus < 0) winBonus = 0;
				score += winBonus + 500;
				resultDelay = 0;
				music_stop();
				play_sfx(sfx_win, sfx_win_len, 120);
				set_banner("", "", 0);
			} else {
				score += 200;
				hero->hp += 20;
				if (hero->hp > HERO_MAX_HP) hero->hp = HERO_MAX_HP;
				waveIndex++;
				waveState = WS_WALK;
				goArrow = 110;
				set_banner("GO!", "WAVE CLEAR   HP +20", 70);
				play_sfx(sfx_clear, sfx_clear_len, 110);
			}
		}
	}

	for (i = 0; i < 16; i++) {
		if (fx[i].active) { if (--fx[i].life <= 0) fx[i].active = 0; }
	}
	if (bannerTimer > 0) bannerTimer--;
	if (bannerTimer2 > 0) bannerTimer2--;
	if (goArrow > 0) goArrow--;
	if (shake > 0) shake--;
	if (whiteFlash > 0) whiteFlash--;
}

/* ====================================================================== */
/*                              RENDERING                                 */
/* ====================================================================== */

static const int mid_spacing = 84;
static const char *const sign_names[] = { "NOODLES", "ARCADE", "24H", "MOTEL", "DOJO", "RAMEN", "KARAOKE" };
static const u16 sign_cols[4] = { RGB(255, 84, 168), RGB(72, 224, 255), RGB(255, 224, 72), RGB(120, 255, 128) };

static void draw_sky(u16 *fb)
{
	int x, y;
	for (y = 0; y < 140; y++) {
		int r, g, b, t;
		u16 c;
		u16 *row = fb + y * SCREEN_W;
		if (y < 92) {
			t = y * 256 / 92;
			r = 10 + (72 - 10) * t / 256;
			g = 8 + (24 - 8) * t / 256;
			b = 38 + (98 - 38) * t / 256;
		} else {
			t = (y - 92) * 256 / 40;
			if (t > 256) t = 256;
			r = 72 + (212 - 72) * t / 256;
			g = 24 + (98 - 24) * t / 256;
			b = 98 + (110 - 98) * t / 256;
		}
		c = RGB(r, g, b);
		for (x = 0; x < SCREEN_W; x++) row[x] = c;
	}
}

static void draw_moon_stars(u16 *fb, int camX, int frame)
{
	int i;
	int sun = 32;
	for (i = 0; i < 52; i++) {
		u32 h = hash32((u32)(i * 131 + 7));
		int sx = (int)((h % 256) + 256 - (camX / 10) % 256) % 256;
		int sy = (int)((h >> 8) % 84);
		int tw = (int)((h >> 16) % 40);
		if (((frame / 8 + (int)(h >> 20)) % 20) > 17) continue;
		gfx_pixel(fb, sx, sy, tw < 20 ? RGB(180, 180, 220) : RGB(250, 244, 255));
	}
	/* moon with a soft glow */
	sun = 150 - camX / 40;
	gfx_circle(fb, sun, 22, 19, RGB(120, 86, 140));
	gfx_circle(fb, sun, 22, 16, RGB(246, 232, 184));
	gfx_circle(fb, sun, 22, 13, RGB(255, 244, 206));
	gfx_circle(fb, sun - 5, 18, 3, RGB(236, 216, 164));
	gfx_circle(fb, sun + 4, 28, 2, RGB(236, 216, 164));
}

static void draw_skyline(u16 *fb, int camX)
{
	int scroll = camX / 4;
	int i, i0 = scroll / 30 - 1, i1 = (scroll + SCREEN_W) / 30 + 1;
	for (i = i0; i <= i1; i++) {
		u32 h = hash32((u32)(i * 7 + 11));
		int bw = 18 + (int)(h % 12);
		int bh = 28 + (int)((h >> 8) % 48);
		int bx = i * 30 + (int)((h >> 4) % 6) - scroll;
		int top = 128 - bh;
		int wx, wy;
		u16 body = ((h >> 12) & 1) ? RGB(44, 28, 78) : RGB(34, 22, 62);
		gfx_rect(fb, bx, top, bw, bh + 2, body);
		gfx_hline(fb, bx, top, bw, RGB(74, 48, 118));
		if ((h >> 16) & 1) gfx_vline(fb, bx + bw / 2, top - 9, 9, RGB(56, 38, 90));
		for (wy = top + 5; wy < 120; wy += 7) {
			for (wx = bx + 3; wx < bx + bw - 3; wx += 5) {
				u32 wh = hash32((u32)(i * 131 + wy * 17 + wx));
				if ((wh % 5) < 2) {
					u16 c = ((wh >> 4) & 3) ? RGB(236, 190, 110) : RGB(120, 210, 236);
					gfx_rect(fb, wx, wy, 2, 3, c);
				}
			}
		}
	}
}

static void draw_street(u16 *fb, int camX)
{
	int scroll = camX / 2;
	int i, i0 = scroll / mid_spacing - 1, i1 = (scroll + SCREEN_W) / mid_spacing + 1;
	int signIdx = 0;
	for (i = i0; i <= i1; i++) {
		u32 h = hash32((u32)(i * 53 + 101));
		int bw = 62 + (int)(h % 12);
		int bh = 50 + (int)((h >> 4) % 26);
		int bx = i * mid_spacing + (int)((h >> 8) % 8) - scroll;
		int top = 132 - bh;
		int k;
		u16 wall = ((h >> 12) & 1) ? RGB(28, 18, 52) : RGB(36, 22, 60);
		gfx_rect(fb, bx, top, bw, bh + 4, wall);
		gfx_rect(fb, bx, top, bw, 3, RGB(64, 42, 104));
		gfx_rect(fb, bx + bw - 4, top + 3, 4, bh, RGB(20, 12, 40));
		/* roof clutter */
		gfx_rect(fb, bx + 8, top - 6, 12, 6, RGB(30, 20, 54));
		gfx_rect(fb, bx + bw - 22, top - 9, 8, 9, RGB(26, 16, 48));
		/* upper windows */
		for (k = 0; k < 5; k++) {
			int wx2 = bx + 7 + k * 11;
			u32 wh = hash32((u32)(i * 71 + k * 13 + 5));
			if (wx2 + 7 < bx + bw - 6) {
				gfx_rect(fb, wx2, top + 8, 7, 9, (wh & 1) ? RGB(120, 104, 70) : RGB(48, 34, 76));
				if ((wh & 3) == 0) gfx_rect(fb, wx2, top + 8, 7, 9, RGB(236, 190, 110));
			}
		}
		/* neon sign */
		if ((h >> 15) & 1) {
			int si = signIdx % 7;
			int n = 0;
			const char *nm = sign_names[si];
			u16 col = sign_cols[signIdx & 3];
			int tw, tx;
			while (nm[n]) n++;
			tw = (n * 6 - 1);
			tx = bx + (bw - tw) / 2;
			gfx_rect(fb, tx - 4, top + 21, tw + 8, 11, RGB(16, 10, 32));
			gfx_frame(fb, tx - 4, top + 21, tw + 8, 11, col);
			gfx_text(fb, tx + 1, top + 24, nm, RGB(20, 12, 40), 1);
			gfx_text(fb, tx, top + 23, nm, col, 1);
			signIdx++;
		}
		/* shop front with warm light */
		gfx_rect(fb, bx + 6, 106, bw - 16, 22, RGB(30, 18, 44));
		gfx_rect(fb, bx + 8, 108, bw - 22, 18, ((h >> 17) & 1) ? RGB(244, 190, 104) : RGB(120, 206, 232));
		gfx_rect(fb, bx + 8, 108, bw - 22, 5, ((h >> 17) & 1) ? RGB(255, 224, 150) : RGB(170, 232, 250));
		/* door */
		gfx_rect(fb, bx + bw - 16, 110, 10, 22, RGB(22, 14, 38));
		gfx_rect(fb, bx + bw - 14, 113, 6, 8, RGB(250, 220, 150));
		/* awning stripes */
		for (k = 0; k < 6; k++) {
			if (bx + 4 + k * 9 < bx + bw - 8)
				gfx_rect(fb, bx + 4 + k * 9, 101, 5, 4, (k & 1) ? RGB(210, 60, 90) : RGB(240, 236, 226));
		}
	}
}

static void draw_lamps(u16 *fb, int camX)
{
	int i, spacing = 172;
	int i0 = camX / spacing - 1, i1 = (camX + SCREEN_W) / spacing + 1;
	for (i = i0; i <= i1; i++) {
		int x = i * spacing + 40 - camX;
		int h = (int)(hash32((u32)(i * 19 + 3)) % 10);
		int top = 84 + h;
		int wx = x + (i & 1 ? -14 : 14);
		/* pole, arm, lamp head, glow */
		gfx_vline(fb, x, top, 132 - top, RGB(16, 12, 30));
		gfx_vline(fb, x + 1, top, 132 - top, RGB(52, 44, 86));
		gfx_hline(fb, i & 1 ? wx : x, top, 15, RGB(16, 12, 30));
		gfx_rect(fb, i & 1 ? wx - 1 : x + 13, top + 1, 5, 3, RGB(255, 232, 150));
		gfx_circle(fb, i & 1 ? wx + 1 : x + 15, top + 6, 6, RGB(120, 96, 92));
		gfx_circle(fb, i & 1 ? wx + 1 : x + 15, top + 6, 3, RGB(190, 150, 100));
	}
}

static void draw_floor(u16 *fb, int camX, int frame)
{
	int x, y;
	/* sidewalk */
	gfx_rect(fb, 0, 128, SCREEN_W, 14, RGB(64, 56, 96));
	gfx_hline(fb, 0, 128, SCREEN_W, RGB(88, 78, 128));
	gfx_hline(fb, 0, 129, SCREEN_W, RGB(52, 44, 80));
	for (x = -(camX % 32); x < SCREEN_W; x += 32) gfx_vline(fb, x, 131, 11, RGB(50, 42, 78));
	/* curb */
	gfx_rect(fb, 0, 142, SCREEN_W, 4, RGB(20, 14, 36));
	gfx_hline(fb, 0, 142, SCREEN_W, RGB(96, 84, 136));
	/* road with depth bands */
	gfx_rect(fb, 0, 146, SCREEN_W, 14, RGB(34, 28, 58));
	gfx_rect(fb, 0, 160, SCREEN_W, 16, RGB(38, 32, 64));
	gfx_rect(fb, 0, 176, SCREEN_W, 16, RGB(44, 36, 72));
	/* lane dashes */
	for (x = 16 - (camX % 56); x < SCREEN_W; x += 56)
		gfx_rect(fb, x, 167, 26, 3, RGB(148, 132, 108));
	/* neon puddles */
	for (x = 90 - (camX % 240); x < SCREEN_W + 40; x += 240) {
		int idx = (x + camX) / 240;
		gfx_ellipse(fb, x, 158, 26, 5, RGB(62, 44, 100));
		gfx_ellipse(fb, x, 158, 20, 3, RGB(88, 60, 132));
		gfx_hline(fb, x - 12 + ((frame / 6 + idx) & 3), 157, 10, RGB(255, 110, 180));
		gfx_hline(fb, x - 2, 160, 12, RGB(90, 220, 250));
	}
	/* manhole cover */
	{
		int mx = 430 - camX;
		if (mx > -30 && mx < SCREEN_W + 30) {
			gfx_ellipse(fb, mx, 170, 20, 6, RGB(22, 16, 38));
			gfx_ellipse(fb, mx, 170, 16, 4, RGB(56, 48, 84));
			gfx_hline(fb, mx - 10, 169, 20, RGB(92, 82, 124));
		}
	}
	/* reflection streaks of the neon signs on the wet road */
	for (y = 146; y < 164; y += 2) {
		int sx = ((y * 37 + (camX / 2) * 3) % 190) - 20;
		gfx_rect(fb, sx, y, 18, 1, RGB(120, 44, 104));
		gfx_rect(fb, sx + 130, y + 1, 14, 1, RGB(40, 104, 130));
	}
	(void)y;
}

/* draw one fighter sprite at its world position */
static int ent_feet_y(const Ent *e)
{
	return FLOOR_Y + (e->z / FP);
}

static int hero_jump_offset(const Ent *e)
{
	if (e->state == ST_JUMP) {
		int t = e->timer;
		if (t < 17) return t * 26 / 17;
		return (33 - t) * 26 / 16;
	}
	if (e->state == ST_ATTACK && e->atk == 3) {
		int t = e->timer;
		int y = 22 - t * 22 / 22;
		return y < 0 ? 0 : y;
	}
	return 0;
}

static void draw_entity_shadow(u16 *fb, const Ent *e, int sx)
{
	int fy = ent_feet_y(e);
	int lift = (e->kind == K_HERO) ? hero_jump_offset(e) : 0;
	u16 c = RGB(20, 14, 38);
	if (lift > 0) fy -= 1;
	gfx_ellipse(fb, sx, fy + 1, 12 - (lift > 12 ? 2 : 0), 4, c);
}

static void draw_entity(u16 *fb, const Ent *e, int sx)
{
	const u16 *pal = kind_pal(e->kind);
	const Sprite *s;
	int fy = ent_feet_y(e);
	int yoff = 0;
	int flip = (e->facing < 0);

	/* blink while invulnerable after a hit (not during the special move) */
	if (e->kind == K_HERO && e->invuln > 0 && e->state != ST_SPECIAL && e->state != ST_HURT && ((frameCount / 3) & 1))
		return;

	if (e->kind == K_HERO) {
		s = hero_frame(e);
		yoff = hero_jump_offset(e);
	} else {
		s = enemy_frame(e);
	}

	if (e->state == ST_DOWN) {
		/* lying on the floor, rotated 90 degrees */
		int top = fy - 22;
		int lx = sx - 16;
		if (e->lieFlip) gfx_sprite_lying(fb, lx, top + 22, s, pal, 1, e->flash > 0);
		else gfx_sprite_lying(fb, lx - 4, top + 22, s, pal, 0, e->flash > 0);
		return;
	}

	gfx_sprite(fb, sx - 16, fy - 30 - yoff, s, pal, flip, e->flash > 0);

	if (e->kind == K_HERO && e->state == ST_SPECIAL) {
		/* charging glow around the hero */
		int r = 18 + (e->timer * 3);
		if (r < 60) gfx_ring(fb, sx, fy - 16, r, RGB(100, 230, 255));
	}
}

static void draw_fx(u16 *fb, int camX)
{
	int i;
	for (i = 0; i < 16; i++) {
		Fx *f = &fx[i];
		int sx, sy, t;
		if (!f->active) continue;
		t = f->maxLife - f->life;
		sx = (f->x / FP) - camX;
		sy = (FLOOR_Y + f->z / FP) + f->y;
		if (f->type == 0) {
			/* hit spark: shrinking cross of pixels */
			int r = 2 + (t * 7) / (f->maxLife > 0 ? f->maxLife : 1);
			int len = 2 + (f->maxLife - t);
			u16 c = (t < 2) ? COL_WHITE : f->col;
			gfx_hline(fb, sx - len, sy, len, c);
			gfx_hline(fb, sx + 1, sy, len, c);
			gfx_vline(fb, sx, sy - len, len, c);
			gfx_vline(fb, sx, sy + 1, len, c);
			gfx_rect(fb, sx - 1, sy - 1, 3, 3, COL_WHITE);
			(void)r;
		} else if (f->type == 1) {
			/* expanding shockwave ring */
			int r = 8 + t * (SPECIAL_RADIUS - 8) / (f->maxLife > 0 ? f->maxLife : 1);
			gfx_ring(fb, sx, FLOOR_Y + (f->z / FP) - 12, r, f->col);
		}
	}
}

/* ------------------------------------------------------------ HUD & text --- */
static void draw_bar(u16 *fb, int x, int y, int w, int h, int pct, u16 fill, u16 hi, u16 empty, u16 frame)
{
	int fw;
	if (pct < 0) pct = 0;
	if (pct > 100) pct = 100;
	gfx_rect(fb, x - 1, y - 1, w + 2, h + 2, frame);
	gfx_rect(fb, x, y, w, h, empty);
	fw = w * pct / 100;
	if (fw > 0) {
		gfx_rect(fb, x, y, fw, h, fill);
		gfx_hline(fb, x, y, fw, hi);
	}
}

static void draw_banner(u16 *fb)
{
	int w, sc = 2;
	if (bannerTimer <= 0 && bannerTimer2 <= 0) return;
	if (bannerTimer > 0 && bannerLine[0]) {
		w = gfx_text_width(bannerLine, sc);
		gfx_text_shadow(fb, (SCREEN_W - w) / 2, 56, bannerLine, RGB(255, 232, 110), RGB(60, 16, 70), sc);
	}
	if (bannerTimer2 > 0 && bannerSub[0]) {
		w = gfx_text_width(bannerSub, 1);
		gfx_text_shadow(fb, (SCREEN_W - w) / 2, 76, bannerSub, RGB(120, 240, 255), RGB(20, 10, 40), 1);
	}
}

static void draw_play_hud(u16 *fb)
{
	char buf[32];
	int pct, sp;
	/* hero health */
	gfx_text_shadow(fb, 8, 5, "JAX", RGB(255, 232, 110), RGB(20, 10, 36), 1);
	pct = hero->hp * 100 / HERO_MAX_HP;
	draw_bar(fb, 34, 6, 78, 7, pct, pct > 50 ? RGB(88, 224, 120) : (pct > 25 ? RGB(250, 208, 72) : RGB(240, 72, 72)),
		pct > 50 ? RGB(170, 255, 190) : (pct > 25 ? RGB(255, 240, 160) : RGB(255, 150, 150)), RGB(52, 24, 60), RGB(12, 8, 24));
	/* special meter */
	sp = specialMeter;
	if (sp >= 100 && ((frameCount / 5) & 1)) {
		draw_bar(fb, 34, 17, 56, 4, 100, RGB(255, 255, 255), COL_WHITE, RGB(30, 40, 60), RGB(12, 8, 24));
	} else {
		draw_bar(fb, 34, 17, 56, 4, sp, RGB(72, 220, 244), RGB(170, 245, 255), RGB(30, 40, 60), RGB(12, 8, 24));
	}
	/* score */
	fmt_label_num(buf, "SCORE ", score, 6);
	{
		int w = gfx_text_width(buf, 1);
		gfx_text_shadow(fb, SCREEN_W - 8 - w, 5, buf, COL_WHITE, RGB(20, 10, 36), 1);
	}
	{
		char *d = put_str(buf, "WAVE ");
		d = put_num(d, waveIndex + 1, 1);
		d = put_str(d, "/");
		d = put_num(d, WAVE_COUNT, 1);
		*d = 0;
	}
	{
		int w = gfx_text_width(buf, 1);
		gfx_text_shadow(fb, SCREEN_W - 8 - w, 17, buf, RGB(170, 220, 255), RGB(20, 10, 36), 1);
	}
	/* boss health bar */
	{
		Ent *boss = 0;
		int i;
		for (i = 0; i < MAX_ENT; i++)
			if (ents[i].active && ents[i].kind == K_BOSS && ents[i].state != ST_DOWN) boss = &ents[i];
		if (boss) {
			const char *nm = "BARON VEX";
			int w = gfx_text_width(nm, 1);
			gfx_text_shadow(fb, (SCREEN_W - w) / 2, 30, nm, RGB(255, 96, 120), RGB(20, 10, 36), 1);
			draw_bar(fb, 68, 41, 120, 7, boss->hp * 100 / boss->maxhp, RGB(226, 52, 96), RGB(255, 130, 160), RGB(52, 20, 44), RGB(12, 8, 24));
		}
	}
	/* "GO" arrow while walking to the next wave */
	if (goArrow > 0 && waveState == WS_WALK && ((frameCount / 8) & 1)) {
		int ax = 222 + ((frameCount / 4) & 3);
		gfx_text_shadow(fb, ax - 26, 96, "GO", RGB(255, 232, 110), RGB(20, 10, 36), 2);
		gfx_tri(fb, ax + 10, 102, 7, 1, RGB(20, 10, 36));
		gfx_tri(fb, ax + 8, 102, 6, 1, RGB(255, 232, 110));
	}
	draw_banner(fb);
}

/* ------------------------------------------------------------ backgrounds -- */
static void draw_world_bg(u16 *fb, int cx)
{
	draw_sky(fb);
	draw_moon_stars(fb, cx, frameCount);
	draw_skyline(fb, cx);
	draw_street(fb, cx);
	draw_lamps(fb, cx);
	draw_floor(fb, cx, frameCount);
}

/* ------------------------------------------------------------- play view --- */
static void render_play(u16 *fb)
{
	int order[MAX_ENT];
	int n = 0, i, j;
	int shx = 0, shy = 0;
	u16 *wfb = fb;

	if (shake > 0) {
		shx = (int)(hash32((u32)(frameCount * 13 + 5)) % 5) - 2;
		shy = (int)(hash32((u32)(frameCount * 7 + 3)) % 3) - 1;
		shx = shx * (shake > 6 ? 2 : 1);
	}

	/* background first (no offset when no shake) */
	draw_sky(fb);
	draw_moon_stars(fb, camX + shx, frameCount);

	/* When the screen shakes, shift the world by drawing into fb with a
	 * scroll offset for the layers that use camX.  The skyline and street
	 * take camX, the floor takes camX too. */
	draw_skyline(fb, camX + shx);
	draw_street(fb, camX + shx);
	draw_lamps(fb, camX + shx);
	draw_floor(fb, camX + shx, frameCount);
	(void)shy;
	(void)wfb;

	/* collect drawable entities, painter-sorted by depth */
	for (i = 0; i < MAX_ENT; i++) {
		Ent *e = &ents[i];
		if (!e->active) continue;
		if (e->kind != K_HERO) {
			int sx = (e->x / FP) - camX;
			if (sx < -40 || sx > SCREEN_W + 40) continue;
		}
		order[n++] = i;
	}
	for (i = 1; i < n; i++) {
		int k = order[i];
		for (j = i - 1; j >= 0 && ents[order[j]].z > ents[k].z; j--) order[j + 1] = order[j];
		order[j + 1] = k;
	}

	/* shadows underneath everyone */
	for (i = 0; i < n; i++) {
		Ent *e = &ents[order[i]];
		draw_entity_shadow(fb, e, (e->x / FP) - camX);
	}
	for (i = 0; i < n; i++) {
		Ent *e = &ents[order[i]];
		draw_entity(fb, e, (e->x / FP) - camX);
	}
	draw_fx(fb, camX);

	/* white impact flash */
	if (whiteFlash > 0) {
		u16 c = whiteFlash > 1 ? RGB(200, 240, 255) : RGB(110, 150, 190);
		for (i = 0; i < 64; i += 2) gfx_frame(fb, i / 2, i / 2, SCREEN_W - i, SCREEN_H - i, c);
	}

	draw_play_hud(fb);

	if (gameState == GS_PAUSE) {
		gfx_rect(fb, 48, 62, 160, 62, RGB(14, 10, 32));
		gfx_frame(fb, 48, 62, 160, 62, RGB(120, 240, 255));
		gfx_frame(fb, 51, 65, 154, 56, RGB(40, 80, 120));
		gfx_text_center(fb, 76, "PAUSED", RGB(255, 232, 110), 3);
		{
			const char *s = "PRESS START TO RESUME";
			gfx_text_center(fb, 104, s, RGB(180, 230, 255), 1);
		}
	}
}

/* ------------------------------------------------------- bottom screen ----- */
static void draw_sub_title(u16 *fb)
{
	int y;
	for (y = 0; y < SCREEN_H; y++) {
		int t = y * 256 / SCREEN_H;
		u16 c = RGB(10 + 14 * t / 256, 8 + 8 * t / 256, 30 + 26 * t / 256);
		gfx_hline(fb, 0, y, SCREEN_W, c);
	}
	gfx_frame(fb, 3, 3, SCREEN_W - 6, SCREEN_H - 6, RGB(92, 74, 160));
	gfx_frame(fb, 5, 5, SCREEN_W - 10, SCREEN_H - 10, RGB(40, 30, 84));
	gfx_text_center(fb, 16, "HOW TO PLAY", RGB(255, 232, 110), 2);
	gfx_text_center(fb, 40, "D-PAD  MOVE", COL_WHITE, 1);
	gfx_text_center(fb, 52, "A  ATTACK  (TAP 3 TIMES FOR A KICK)", COL_WHITE, 1);
	gfx_text_center(fb, 64, "B  JUMP     A IN THE AIR  JUMP KICK", COL_WHITE, 1);
	gfx_text_center(fb, 76, "R  SPECIAL  (WHEN THE CYAN METER IS FULL)", RGB(120, 240, 255), 1);
	gfx_text_center(fb, 88, "START  PAUSE", COL_WHITE, 1);
	gfx_text_center(fb, 104, "YOU CAN ALSO USE THE TOUCH BUTTONS", RGB(255, 180, 220), 1);
	gfx_text_center(fb, 116, "DURING THE FIGHT", RGB(255, 180, 220), 1);
	gfx_text_center(fb, 140, "TAP HERE TO START", ((frameCount / 20) & 1) ? RGB(255, 232, 110) : RGB(160, 120, 60), 2);
	gfx_text_center(fb, 176, "2026 ORIGINAL HOMEBREW MADE WITH LIBNDS", RGB(110, 100, 160), 1);
}

static void sub_button(u16 *fb, int cx, int cy, int r, const char *label, int pressed, u16 base, u16 hi)
{
	gfx_circle(fb, cx, cy + 2, r + 1, RGB(10, 8, 24));
	gfx_circle(fb, cx, cy, r, pressed ? hi : base);
	gfx_ring(fb, cx, cy, r, pressed ? COL_WHITE : RGB(236, 232, 255));
	if (r > 15) gfx_ring(fb, cx, cy, r - 4, pressed ? COL_WHITE : RGB(20, 14, 40));
	gfx_text(fb, cx - 3, cy - 4, label, pressed ? RGB(20, 14, 40) : COL_WHITE, 1);
}

static void draw_sub_pad(u16 *fb, int dir)
{
	int cx = PAD_CX, cy = PAD_CY, h = PAD_HALF, g = 3;
	u16 base = RGB(44, 38, 84), hi = RGB(120, 200, 255), edge = RGB(112, 100, 190), arr = RGB(206, 198, 255);
	u16 bg = RGB(14, 12, 30);
	/* background block */
	gfx_rect(fb, cx - h - 2, cy - h - 2, h * 2 + 4, h * 2 + 4, bg);
	/* up */
	gfx_rect(fb, cx - h, cy - h, h * 2, h - g, (dir & 1) ? hi : base);
	gfx_frame(fb, cx - h, cy - h, h * 2, h - g, edge);
	gfx_tri(fb, cx, cy - h / 2 - 1, 5, 0, (dir & 1) ? RGB(20, 30, 60) : arr);
	/* down */
	gfx_rect(fb, cx - h, cy + g, h * 2, h - g, (dir & 4) ? hi : base);
	gfx_frame(fb, cx - h, cy + g, h * 2, h - g, edge);
	gfx_tri(fb, cx, cy + g + h / 2, 5, 2, (dir & 4) ? RGB(20, 30, 60) : arr);
	/* left */
	gfx_rect(fb, cx - h, cy - h + g, h - g, (h - g) * 2, (dir & 8) ? hi : base);
	gfx_frame(fb, cx - h, cy - h + g, h - g, (h - g) * 2, edge);
	gfx_tri(fb, cx - h + (h - g) / 2, cy, 5, 3, (dir & 8) ? RGB(20, 30, 60) : arr);
	/* right */
	gfx_rect(fb, cx + g, cy - h + g, h - g, (h - g) * 2, (dir & 2) ? hi : base);
	gfx_frame(fb, cx + g, cy - h + g, h - g, (h - g) * 2, edge);
	gfx_tri(fb, cx + g + (h - g) / 2, cy, 5, 1, (dir & 2) ? RGB(20, 30, 60) : arr);
	/* centre */
	gfx_rect(fb, cx - g, cy - g, g * 2, g * 2, bg);
	gfx_circle(fb, cx, cy, 2, edge);
}

static void draw_sub_play(u16 *fb)
{
	char buf[40];
	int pct, sp, i;
	/* panel background */
	gfx_rect(fb, 0, 0, SCREEN_W, SCREEN_H, RGB(14, 12, 30));
	gfx_rect(fb, 3, 3, SCREEN_W - 6, 62, RGB(22, 18, 46));
	gfx_frame(fb, 3, 3, SCREEN_W - 6, 62, RGB(84, 68, 150));

	gfx_text(fb, 10, 8, "JAX MERCER", RGB(255, 232, 110), 1);
	pct = hero->hp * 100 / HERO_MAX_HP;
	draw_bar(fb, 10, 19, 130, 8, pct, pct > 50 ? RGB(88, 224, 120) : (pct > 25 ? RGB(250, 208, 72) : RGB(240, 72, 72)),
		pct > 50 ? RGB(170, 255, 190) : (pct > 25 ? RGB(255, 240, 160) : RGB(255, 150, 150)), RGB(52, 24, 60), RGB(8, 6, 20));
	fmt_label_num(buf, "", hero->hp, 1);
	gfx_text(fb, 146, 19, buf, COL_WHITE, 1);

	sp = specialMeter;
	gfx_text(fb, 10, 34, "SPECIAL", sp >= 100 ? (((frameCount / 6) & 1) ? RGB(255, 240, 120) : RGB(120, 240, 255)) : RGB(120, 220, 244), 1);
	draw_bar(fb, 10, 45, 130, 8, sp, sp >= 100 && ((frameCount / 6) & 1) ? RGB(255, 240, 120) : RGB(72, 220, 244),
		RGB(190, 250, 255), RGB(26, 36, 58), RGB(8, 6, 20));
	if (sp >= 100) gfx_text(fb, 146, 45, "READY", RGB(255, 240, 120), 1);

	/* right column: score, wave, foes, time */
	gfx_text(fb, 182, 7, "SCORE", RGB(150, 146, 200), 1);
	fmt_label_num(buf, "", score, 6);
	gfx_text(fb, 182, 16, buf, COL_WHITE, 1);
	{
		char *d = put_str(buf, "WAVE ");
		d = put_num(d, waveIndex + 1, 1);
		d = put_str(d, "/");
		d = put_num(d, WAVE_COUNT, 1);
		*d = 0;
		gfx_text(fb, 182, 27, buf, RGB(170, 220, 255), 1);
		fmt_label_num(buf, "FOES ", count_enemies(), 1);
		gfx_text(fb, 182, 36, buf, RGB(255, 180, 220), 1);
		d = put_str(buf, "TIME ");
		d = put_num(d, (stageFrames / 60) / 60, 2);
		d = put_str(d, ":");
		d = put_num(d, (stageFrames / 60) % 60, 2);
		*d = 0;
		gfx_text(fb, 182, 45, buf, RGB(200, 200, 220), 1);
	}

	/* controls */
	draw_sub_pad(fb, uiPadDir);
	/* START button */
	gfx_rect(fb, BTN_ST_X, BTN_ST_Y, BTN_ST_W, BTN_ST_H, uiStart ? RGB(255, 232, 110) : RGB(52, 46, 96));
	gfx_frame(fb, BTN_ST_X, BTN_ST_Y, BTN_ST_W, BTN_ST_H, RGB(140, 126, 210));
	gfx_text(fb, BTN_ST_X + 6, BTN_ST_Y + 4, "START", uiStart ? RGB(20, 14, 40) : RGB(220, 214, 255), 1);

	sub_button(fb, BTN_R_X, BTN_R_Y, BTN_R_R, "R", uiR, RGB(180, 56, 200), RGB(255, 150, 255));
	sub_button(fb, BTN_B_X, BTN_B_Y, BTN_B_R, "B", uiB, RGB(52, 112, 220), RGB(130, 190, 255));
	sub_button(fb, BTN_A_X, BTN_A_Y, BTN_A_R, "A", uiA, RGB(216, 72, 52), RGB(255, 150, 100));

	(void)i;
}

/* --------------------------------------------------------- title screen ---- */
static void render_title(u16 *fb)
{
	draw_world_bg(fb, 0);
	/* darken the street a little with horizontal bands to make text pop */
	gfx_rect(fb, 0, 0, SCREEN_W, 130, RGB(16, 10, 40));
	{
		/* keep some sky colour: redraw sky + moon + skyline on top of the tint */
		draw_sky(fb);
		draw_moon_stars(fb, 0, frameCount);
		draw_skyline(fb, 0);
	}
	/* neon title */
	{
		int w = gfx_text_width("NEON ALLEY", 3);
		int x = (SCREEN_W - w) / 2;
		gfx_text(fb, x + 3, 10 + 3, "NEON ALLEY", RGB(80, 16, 96), 3);
		gfx_text(fb, x + 1, 10 + 1, "NEON ALLEY", RGB(255, 80, 150), 3);
		gfx_text(fb, x, 10, "NEON ALLEY", RGB(255, 236, 120), 3);
		w = gfx_text_width("RUMBLE", 4);
		x = (SCREEN_W - w) / 2;
		gfx_text(fb, x + 4, 35 + 4, "RUMBLE", RGB(40, 8, 70), 4);
		gfx_text(fb, x + 2, 35 + 2, "RUMBLE", RGB(60, 190, 255), 4);
		gfx_text(fb, x, 35, "RUMBLE", RGB(255, 255, 255), 4);
	}
	gfx_text_center(fb, 70, "THE CHROME SYNDICATE TOOK NEON ALLEY.", RGB(236, 236, 250), 1);
	gfx_text_center(fb, 80, "JAX MERCER WALKS IN ALONE TO TAKE IT BACK.", RGB(236, 236, 250), 1);

	/* fighters: hero vs a grunt and Baron Vex */
	gfx_ellipse(fb, 48, 158, 26, 6, RGB(16, 10, 34));
	gfx_ellipse(fb, 128, 160, 26, 6, RGB(16, 10, 34));
	gfx_ellipse(fb, 208, 158, 26, 6, RGB(16, 10, 34));
	{
		int bob = ((frameCount / 14) & 1);
		gfx_sprite_scaled(fb, 16, 96 + bob, &spr_hero_idle, pal_hero, 0, 2, 0);
		gfx_sprite_scaled(fb, 96, 98 - bob, &spr_grunt_idle, pal_grunt, 0, 2, 0);
		gfx_sprite_scaled(fb, 176, 96 + bob, &spr_boss_idle, pal_boss, 1, 2, 0);
	}
	if ((frameCount / 24) & 1) {
		int w = gfx_text_width("PRESS START", 2);
		gfx_text_shadow(fb, (SCREEN_W - w) / 2, 170, "PRESS START", RGB(255, 236, 120), RGB(60, 16, 70), 2);
	}
}

/* ------------------------------------------------------ result screens ----- */
static void render_win(u16 *fb)
{
	int i;
	draw_world_bg(fb, 400);
	/* confetti + celebratory frame */
	for (i = 0; i < 40; i++) {
		u32 h = hash32((u32)(i * 37 + 9));
		int x = (int)(h % 256);
		int y = (int)(((h >> 8) % 192) + frameCount) % 192;
		u16 c = sign_cols[i & 3];
		gfx_rect(fb, x, y, 3, 2, c);
	}
	gfx_rect(fb, 0, 0, SCREEN_W, 54, RGB(16, 10, 40));
	{
		int w = gfx_text_width("ALLEY SAVED!", 3);
		int x = (SCREEN_W - w) / 2;
		gfx_text(fb, x + 3, 18 + 3, "ALLEY SAVED!", RGB(80, 16, 96), 3);
		gfx_text(fb, x + 1, 18 + 1, "ALLEY SAVED!", RGB(255, 80, 150), 3);
		gfx_text(fb, x, 18, "ALLEY SAVED!", RGB(255, 236, 120), 3);
	}
	gfx_ellipse(fb, 128, 150, 24, 6, RGB(16, 10, 34));
	gfx_sprite_scaled(fb, 96, 88, &spr_hero_idle, pal_hero, 0, 2, 0);
	{
		char buf[48];
		char *d;
		fmt_label_num(buf, "SCORE ", score, 6);
		gfx_text_center(fb, 60, buf, COL_WHITE, 2);
		d = put_str(buf, "TIME ");
		d = put_num(d, (stageFrames / 60) / 60, 2);
		d = put_str(d, ":");
		d = put_num(d, (stageFrames / 60) % 60, 2);
		d = put_str(d, "   CLEAR BONUS ");
		d = put_num(d, winBonus + 500, 4);
		*d = 0;
		gfx_rect(fb, 12, 76, 232, 10, RGB(16, 10, 40));
		gfx_text_center(fb, 78, buf, RGB(170, 230, 255), 1);
	}
	gfx_rect(fb, 0, 164, SCREEN_W, 28, RGB(16, 10, 40));
	gfx_text_center(fb, 168, "BARON VEX IS DOWN. NEON ALLEY IS FREE.", RGB(255, 220, 130), 1);
	gfx_text_center(fb, 180, "A: PLAY AGAIN    START: TITLE", ((frameCount / 20) & 1) ? RGB(255, 255, 255) : RGB(150, 150, 190), 1);
}

static void render_lose(u16 *fb)
{
	int i;
	gfx_clear(fb, RGB(30, 8, 26));
	for (i = 0; i < 192; i++) {
		int t = i * 256 / 192;
		gfx_hline(fb, 0, i, SCREEN_W, RGB(30 + 50 * t / 256, 8 + 8 * t / 256, 26 + 30 * t / 256));
	}
	gfx_frame(fb, 6, 6, SCREEN_W - 12, SCREEN_H - 12, RGB(150, 44, 70));
	gfx_frame(fb, 9, 9, SCREEN_W - 18, SCREEN_H - 18, RGB(70, 20, 40));
	{
		int w = gfx_text_width("KNOCKED OUT", 3);
		int x = (SCREEN_W - w) / 2;
		gfx_text(fb, x + 3, 26 + 3, "KNOCKED OUT", RGB(50, 8, 24), 3);
		gfx_text(fb, x, 26, "KNOCKED OUT", RGB(255, 86, 86), 3);
	}
	gfx_ellipse(fb, 128, 146, 34, 6, RGB(18, 6, 18));
	gfx_sprite_lying(fb, 96, 110, &spr_hero_hurt, pal_hero, 0, 0);
	{
		char buf[40];
		fmt_label_num(buf, "SCORE ", score, 6);
		gfx_text_center(fb, 152, buf, COL_WHITE, 2);
	}
	gfx_text_center(fb, 66, "THE SYNDICATE STILL OWNS NEON ALLEY.", RGB(255, 180, 190), 1);
	gfx_text_center(fb, 178, "A: TRY AGAIN    START: TITLE", ((frameCount / 20) & 1) ? RGB(255, 255, 255) : RGB(190, 150, 160), 1);
}

/* ====================================================================== */
/*                             INPUT & MAIN LOOP                           */
/* ====================================================================== */

static int in_circle(int x, int y, int cx, int cy, int r)
{
	int dx = x - cx, dy = y - cy;
	return dx * dx + dy * dy <= r * r;
}

static u32 read_held(void)
{
	static int lastPX, lastPY, lastValid;
	u32 k = keysHeld();
	TouchData tp;
	int px = 0, py = 0, have = 0;
	touchPadDir = uiPadDir = 0;
	touchA = touchB = touchR = touchStart = 0;

	if (k & KEY_TOUCH) {
		/* touchRead reports new stylus data; remember the last position while
		 * the stylus stays down so held buttons keep working. */
		if (touchRead(&tp)) {
			lastPX = tp.px; lastPY = tp.py; lastValid = 1;
		}
		if (lastValid) { px = lastPX; py = lastPY; have = 1; }
	} else {
		lastValid = 0;
		(void)touchRead(&tp);
	}
	/* On the title / result screens a tap anywhere acts as ATTACK/START. */
	if (gameState == GS_TITLE || gameState == GS_WIN || gameState == GS_LOSE) {
		if (k & KEY_TOUCH) {
			k |= (gameState == GS_TITLE) ? KEY_START : KEY_A;
			uiA = 1;
		} else {
			uiA = 0;
		}
		return k;
	}

	if (k & KEY_TOUCH) {
		/* d-pad: distance from the pad centre decides the direction */
		int dx = px - PAD_CX, dy = py - PAD_CY;
		int adx = dx < 0 ? -dx : dx, ady = dy < 0 ? -dy : dy;
		if (have && adx <= PAD_HALF + 8 && ady <= PAD_HALF + 8) {
			if (adx > ady) touchPadDir = dx < 0 ? 8 : 2;
			else if (ady > adx) touchPadDir = dy < 0 ? 1 : 4;
		}
		if (have && in_circle(px, py, BTN_A_X, BTN_A_Y, BTN_A_R + 4)) touchA = 1;
		if (have && in_circle(px, py, BTN_B_X, BTN_B_Y, BTN_B_R + 4)) touchB = 1;
		if (have && in_circle(px, py, BTN_R_X, BTN_R_Y, BTN_R_R + 4)) touchR = 1;
		if (have && px >= BTN_ST_X - 4 && px <= BTN_ST_X + BTN_ST_W + 4 &&
			py >= BTN_ST_Y - 4 && py <= BTN_ST_Y + BTN_ST_H + 4) touchStart = 1;
	}
	uiPadDir = touchPadDir;
	uiA = touchA || (k & KEY_A) != 0;
	uiB = touchB || (k & KEY_B) != 0;
	uiR = touchR || (k & KEY_R) != 0;
	uiStart = touchStart || (k & KEY_START) != 0;

	if (touchPadDir & 1) k |= KEY_UP;
	if (touchPadDir & 2) k |= KEY_RIGHT;
	if (touchPadDir & 4) k |= KEY_DOWN;
	if (touchPadDir & 8) k |= KEY_LEFT;
	if (touchA) k |= KEY_A;
	if (touchB) k |= KEY_B;
	if (touchR) k |= KEY_R;
	if (touchStart) k |= KEY_START;
	return k;
}

static void tick(void)
{
	frameCount++;
	if (gameState == GS_PLAY) stageFrames++;
}

/* ---------------------------------------------------------------- main ----- */
int main(void)
{
	int bgM, bgS;
	u16 *vramMain, *vramSub;
	u32 prevHeld = 0;
	int i;

	videoSetMode(MODE_5_2D);
	videoSetModeSub(MODE_5_2D);
	vramSetPrimaryBanks(VRAM_A_MAIN_BG, VRAM_B_MAIN_BG, VRAM_C_SUB_BG, VRAM_D_LCD);

	bgM = bgInit(3, BgType_Bmp16, BgSize_B16_256x256, 0, 0);
	bgS = bgInitSub(3, BgType_Bmp16, BgSize_B16_256x256, 0, 0);
	vramMain = (u16 *)bgGetGfxPtr(bgM);
	vramSub = (u16 *)bgGetGfxPtr(bgS);

	soundEnable();

	for (i = 0; i < MAX_ENT; i++) ents[i].active = 0;
	for (i = 0; i < 16; i++) fx[i].active = 0;
	hero = &ents[0];
	spawn_ent(K_HERO, 40, 20, 1, 0);
	camX = 0;

	render_title(fbMain);
	draw_sub_title(fbSub);

	for (;;) {
		u32 held, down;

		DC_FlushRange(fbMain, FB_BYTES);
		DC_FlushRange(fbSub, FB_BYTES);
		swiWaitForVBlank();
		dmaCopy(fbMain, vramMain, FB_BYTES);
		dmaCopy(fbSub, vramSub, FB_BYTES);

		scanKeys();
		held = read_held();
		down = held & ~prevHeld;
		prevHeld = held;
		tick();

		switch (gameState) {
		case GS_TITLE:
			music_play(MUS_TITLE);
			render_title(fbMain);
			draw_sub_title(fbSub);
			if ((down & (KEY_START | KEY_A)) || (held & KEY_TOUCH)) {
				play_sfx(sfx_start, sfx_start_len, 110);
				start_game();
			}
			break;

		case GS_PLAY:
			if (down & KEY_START) {
				gameState = GS_PAUSE;
				music_mute(1);
				break;
			}
			update_hero(hero, held, down);
			for (i = 1; i < MAX_ENT; i++)
				if (ents[i].active) update_enemy(&ents[i], hero);
			separate_enemies();
			if (!loseAnim) update_waves();
			if (loseAnim) {
				loseAnim++;
				if (loseAnim == 1) {
					music_stop();
					play_sfx(sfx_ko, sfx_ko_len, 100);
				}
				if (loseAnim > 70) {
					gameState = GS_LOSE;
					resultDelay = 0;
					play_sfx(sfx_lose, sfx_lose_len, 110);
				}
			}
			render_play(fbMain);
			draw_sub_play(fbSub);
			break;

		case GS_PAUSE:
			if (down & KEY_START) {
				gameState = GS_PLAY;
				music_mute(0);
			}
			render_play(fbMain);
			draw_sub_play(fbSub);
			break;

		case GS_WIN:
			render_win(fbMain);
			draw_sub_play(fbSub);
			resultDelay++;
			if (resultDelay > 20) {
				if (down & KEY_A) { play_sfx(sfx_start, sfx_start_len, 110); start_game(); }
				else if (down & KEY_START) { gameState = GS_TITLE; }
			}
			break;

		case GS_LOSE:
			render_lose(fbMain);
			draw_sub_play(fbSub);
			resultDelay++;
			if (resultDelay > 20) {
				if (down & KEY_A) { play_sfx(sfx_start, sfx_start_len, 110); start_game(); }
				else if (down & KEY_START) { gameState = GS_TITLE; }
			}
			break;
		}
	}
	return 0;
}
