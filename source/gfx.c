/* gfx.c - software drawing primitives for a 256x192 direct-color buffer. */
#include "gfx.h"
#include <string.h>

void gfx_clear(u16 *fb, u16 c)
{
	int i;
	for (i = 0; i < SCREEN_W * SCREEN_H; i++) fb[i] = c;
}

void gfx_pixel(u16 *fb, int x, int y, u16 c)
{
	if ((unsigned)x < SCREEN_W && (unsigned)y < SCREEN_H) fb[y * SCREEN_W + x] = c;
}

void gfx_rect(u16 *fb, int x, int y, int w, int h, u16 c)
{
	int y0 = y < 0 ? 0 : y;
	int y1 = y + h > SCREEN_H ? SCREEN_H : y + h;
	int x0 = x < 0 ? 0 : x;
	int x1 = x + w > SCREEN_W ? SCREEN_W : x + w;
	int px, py;
	if (x0 >= x1) return;
	for (py = y0; py < y1; py++) {
		u16 *row = fb + py * SCREEN_W;
		for (px = x0; px < x1; px++) row[px] = c;
	}
}

void gfx_frame(u16 *fb, int x, int y, int w, int h, u16 c)
{
	gfx_hline(fb, x, y, w, c);
	gfx_hline(fb, x, y + h - 1, w, c);
	gfx_vline(fb, x, y, h, c);
	gfx_vline(fb, x + w - 1, y, h, c);
}

void gfx_hline(u16 *fb, int x, int y, int w, u16 c)
{
	gfx_rect(fb, x, y, w, 1, c);
}

void gfx_vline(u16 *fb, int x, int y, int h, u16 c)
{
	gfx_rect(fb, x, y, 1, h, c);
}

void gfx_line(u16 *fb, int x0, int y0, int x1, int y1, u16 c)
{
	int dx = x1 - x0, dy = y1 - y0;
	int sx = dx < 0 ? -1 : 1, sy = dy < 0 ? -1 : 1;
	int err, e2;
	if (dx < 0) dx = -dx;
	if (dy < 0) dy = -dy;
	err = dx - dy;
	for (;;) {
		gfx_pixel(fb, x0, y0, c);
		if (x0 == x1 && y0 == y1) break;
		e2 = err * 2;
		if (e2 > -dy) { err -= dy; x0 += sx; }
		if (e2 < dx) { err += dx; y0 += sy; }
	}
}

void gfx_ellipse(u16 *fb, int cx, int cy, int rx, int ry, u16 c)
{
	int y, x;
	s32 rx2 = (s32)rx * rx, ry2 = (s32)ry * ry, lim = rx2 * ry2;
	if (rx <= 0 || ry <= 0) return;
	for (y = -ry; y <= ry; y++) {
		for (x = -rx; x <= rx; x++) {
			if ((s32)x * x * ry2 + (s32)y * y * rx2 <= lim)
				gfx_pixel(fb, cx + x, cy + y, c);
		}
	}
}

void gfx_circle(u16 *fb, int cx, int cy, int r, u16 c)
{
	gfx_ellipse(fb, cx, cy, r, r, c);
}

void gfx_ring(u16 *fb, int cx, int cy, int r, u16 c)
{
	int a;
	for (a = 0; a < 720; a++) {
		/* integer-friendly circle via 8 octant walk would be longer; small
		 * radius here so a fixed-point sine table is not worth it. */
		int x = (a % 360);
		(void)x;
		break;
	}
	/* Bresenham midpoint circle */
	{
		int x = r, y = 0, err = 1 - r;
		while (x >= y) {
			gfx_pixel(fb, cx + x, cy + y, c); gfx_pixel(fb, cx + y, cy + x, c);
			gfx_pixel(fb, cx - y, cy + x, c); gfx_pixel(fb, cx - x, cy + y, c);
			gfx_pixel(fb, cx - x, cy - y, c); gfx_pixel(fb, cx - y, cy - x, c);
			gfx_pixel(fb, cx + y, cy - x, c); gfx_pixel(fb, cx + x, cy - y, c);
			y++;
			if (err < 0) err += 2 * y + 1;
			else { x--; err += 2 * (y - x) + 1; }
		}
	}
}

/* Filled triangle pointing in a direction: 0=up 1=right 2=down 3=left. */
void gfx_tri(u16 *fb, int cx, int cy, int size, int dir, u16 c)
{
	int i, j;
	for (i = 0; i <= size; i++) {
		int half = size - i;
		for (j = -half; j <= half; j++) {
			switch (dir) {
			case 0: gfx_pixel(fb, cx + j, cy - size + i, c); break;
			case 1: gfx_pixel(fb, cx + size - i, cy + j, c); break;
			case 2: gfx_pixel(fb, cx + j, cy + size - i, c); break;
			default: gfx_pixel(fb, cx - size + i, cy + j, c); break;
			}
		}
	}
}

void gfx_sprite(u16 *fb, int x, int y, const Sprite *s, const u16 *pal, int flip, int flash)
{
	int sx, sy;
	for (sy = 0; sy < s->h; sy++) {
		int py = y + sy;
		const char *row;
		u16 *dst;
		if ((unsigned)py >= SCREEN_H) continue;
		row = s->rows[sy];
		dst = fb + py * SCREEN_W;
		for (sx = 0; sx < s->w; sx++) {
			unsigned char ch = (unsigned char)row[sx];
			u16 col;
			int px;
			if (!ch) break;
			if (!pal[ch]) continue;
			col = flash ? COL_WHITE : pal[ch];
			px = flip ? x + s->w - 1 - sx : x + sx;
			if ((unsigned)px < SCREEN_W) dst[px] = col;
		}
	}
}

void gfx_sprite_scaled(u16 *fb, int x, int y, const Sprite *s, const u16 *pal, int flip, int scale, int flash)
{
	int sx, sy, dx, dy;
	for (sy = 0; sy < s->h; sy++) {
		const char *row = s->rows[sy];
		for (sx = 0; sx < s->w; sx++) {
			unsigned char ch = (unsigned char)row[sx];
			u16 col;
			int px;
			if (!ch) break;
			if (!pal[ch]) continue;
			col = flash ? COL_WHITE : pal[ch];
			px = flip ? x + (s->w - 1 - sx) * scale : x + sx * scale;
			for (dy = 0; dy < scale; dy++) {
				int py = y + sy * scale + dy;
				u16 *dst;
				if ((unsigned)py >= SCREEN_H) continue;
				dst = fb + py * SCREEN_W;
				for (dx = 0; dx < scale; dx++) {
					int qx = px + dx;
					if ((unsigned)qx < SCREEN_W) dst[qx] = col;
				}
			}
		}
	}
}

void gfx_sprite_lying(u16 *fb, int x, int y, const Sprite *s, const u16 *pal, int flip, int flash)
{
	int sx, sy;
	for (sy = 0; sy < s->h; sy++) {
		const char *row = s->rows[sy];
		for (sx = 0; sx < s->w; sx++) {
			unsigned char ch = (unsigned char)row[sx];
			u16 col;
			int dx, dy;
			if (!ch) break;
			if (!pal[ch]) continue;
			col = flash ? COL_WHITE : pal[ch];
			if (flip) { dx = sy; dy = s->w - 1 - sx; }
			else { dx = s->h - 1 - sy; dy = sx; }
			gfx_pixel(fb, x + dx, y + dy, col);
		}
	}
}
