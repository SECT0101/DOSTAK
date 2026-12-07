/* DOS TAK 32-bit - VESA graphics: 16-bit color (5:6:5) back buffer and drawing primitives */
#ifndef GFX_H
#define GFX_H
#include "dosplat.h"

typedef unsigned short PIX;
#define RGB565(r, g, b) ((PIX)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))
#define C565(c) RGB565(((c) >> 16) & 0xFF, ((c) >> 8) & 0xFF, (c) & 0xFF)

extern int gW, gH;              /* screen size */
extern PIX *gBuf;               /* back buffer gW*gH */
extern int clipX0, clipY0, clipX1, clipY1;   /* inclusive */

int  gfx_open(void);            /* 1 = VESA mode set */
void gfx_close(void);
void gfx_present(void);         /* back buffer -> screen */
void gfx_present_rect(int x, int y, int w, int h);
const char *gfx_mode_text(void);

void clip_set(int x0, int y0, int x1, int y1);
void clip_all(void);
void g_fill(int x, int y, int w, int h, PIX c);
void g_fill_blend(int x, int y, int w, int h, PIX c, int alpha);   /* alpha 0..256 */
void g_hline(int x0, int x1, int y, PIX c);
void g_vline(int x, int y0, int y1, PIX c);
void g_rect(int x, int y, int w, int h, PIX c);
void g_line(int x0, int y0, int x1, int y1, PIX c);
void g_line_w(int x0, int y0, int x1, int y1, int w, PIX c);
void g_dash(int x0, int y0, int x1, int y1, int w, PIX c, int on, int off);
void g_circle(int cx, int cy, int r, PIX c);
void g_circle_w(int cx, int cy, int r, int w, PIX c);
void g_disc(int cx, int cy, int r, PIX c);
void g_disc_blend(int cx, int cy, int r, PIX c, int alpha);
void g_poly_fill(const int *xy, int n, PIX c, int alpha);           /* even-odd, alpha 256 = solid */
void g_bevel(int x, int y, int w, int h, int sunken, PIX face, PIX light, PIX dark);
void g_blit(int x, int y, const PIX *src, int w, int h, int stride);

/* text: VGA ROM fonts (8x16 and 8x8), scale 1 or 2, optional bold */
#define F_SMALL 0               /* 8x8 */
#define F_NORM  1               /* 8x16 */
#define F_BIG   2               /* 8x16 at 2x */
int  g_text(int x, int y, const char *s, int font, PIX c, int bold);
int  g_text_w(const char *s, int font, int bold);
int  g_text_h(int font);
void g_text_box(int x, int y, const char *s, int font, PIX fg, PIX bg, int bold);

/* mouse pointer drawn straight to the screen over the presented frame */
void g_cursor(int x, int y, int show);

int  g_save_bmp(const char *path);
PIX  g_night(PIX c);            /* red-tint a color for night mode */
void g_night_rect(int x, int y, int w, int h);
#endif
