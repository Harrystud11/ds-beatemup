/* gfx.h - tiny software renderer for a 256x192 16-bit framebuffer.
 * The same code runs on the DS (writing into a RAM back buffer that is
 * DMA-copied to VRAM in VBlank) and on a PC (for sprite previews).
 */
#ifndef GFX_H
#define GFX_H

#ifdef ARM9
#include <nds.h>
#else
#include <stdint.h>
typedef uint8_t u8;
typedef int8_t s8;
typedef uint16_t u16;
typedef int16_t s16;
typedef uint32_t u32;
typedef int32_t s32;
#endif

#define SCREEN_W 256
#define SCREEN_H 192

/* DS direct color: bit15 = opaque, then 5 bits each of B, G, R. */
#define RGB(r, g, b) ((u16)(0x8000 | ((r) >> 3) | (((g) >> 3) << 5) | (((b) >> 3) << 10)))
#define COL_WHITE 0xFFFF

typedef struct {
	const char *const *rows;
	int w, h;
} Sprite;

void gfx_clear(u16 *fb, u16 c);
void gfx_pixel(u16 *fb, int x, int y, u16 c);
void gfx_rect(u16 *fb, int x, int y, int w, int h, u16 c);
void gfx_frame(u16 *fb, int x, int y, int w, int h, u16 c);
void gfx_hline(u16 *fb, int x, int y, int w, u16 c);
void gfx_vline(u16 *fb, int x, int y, int h, u16 c);
void gfx_line(u16 *fb, int x0, int y0, int x1, int y1, u16 c);
void gfx_ellipse(u16 *fb, int cx, int cy, int rx, int ry, u16 c);
void gfx_circle(u16 *fb, int cx, int cy, int r, u16 c);
void gfx_ring(u16 *fb, int cx, int cy, int r, u16 c);
void gfx_tri(u16 *fb, int cx, int cy, int size, int dir, u16 c);

/* Draw a sprite. (x,y) is the top-left corner. flip mirrors horizontally.
 * flash != 0 paints every opaque pixel solid white. */
void gfx_sprite(u16 *fb, int x, int y, const Sprite *s, const u16 *pal, int flip, int flash);
void gfx_sprite_scaled(u16 *fb, int x, int y, const Sprite *s, const u16 *pal, int flip, int scale, int flash);
/* Draw a sprite rotated 90 degrees so a knocked-out fighter lies on the floor.
 * (x,y) is the top-left corner of the rotated result (h wide, w tall). */
void gfx_sprite_lying(u16 *fb, int x, int y, const Sprite *s, const u16 *pal, int flip, int flash);

/* 5x7 bitmap text. scale = 1, 2, 3 ... */
void gfx_text(u16 *fb, int x, int y, const char *s, u16 col, int scale);
void gfx_text_shadow(u16 *fb, int x, int y, const char *s, u16 col, u16 shadow, int scale);
void gfx_text_center(u16 *fb, int y, const char *s, u16 col, int scale);
int gfx_text_width(const char *s, int scale);

#endif
