/* DOS TAK 32-bit - VESA VBE graphics through DPMI (CauseWay), software drawing into a 5:6:5 back buffer */
#include "gfx.h"
#include <dos.h>
#include <i86.h>
#include <conio.h>

int gW, gH;
PIX *gBuf;
int clipX0, clipY0, clipX1, clipY1;

/* ---------------- DPMI ---------------- */
#pragma pack(push, 1)
typedef struct {
    unsigned long edi, esi, ebp, rsv, ebx, edx, ecx, eax;
    unsigned short flags, es, ds, fs, gs, ip, cs, sp, ss;
} RMREGS;
#pragma pack(pop)

static unsigned long dsBase;
static unsigned short rmSeg, rmSel;

static void *lin2ptr(unsigned long lin) { return (void *)(lin - dsBase); }

static unsigned long seg_base(unsigned short sel)
{
    union REGS r;
    memset(&r, 0, sizeof r);
    r.w.ax = 0x0006; r.w.bx = sel;
    int386(0x31, &r, &r);
    return ((unsigned long)r.w.cx << 16) | r.w.dx;
}

static int rm_int(int n, RMREGS *rm)
{
    union REGS r;
    struct SREGS s;
    segread(&s);
    memset(&r, 0, sizeof r);
    r.w.ax = 0x0300; r.h.bl = (unsigned char)n; r.h.bh = 0; r.w.cx = 0;
    s.es = s.ds;
    r.x.edi = (unsigned long)rm;
    rm->flags = 0; rm->sp = 0; rm->ss = 0;
    int386x(0x31, &r, &r, &s);
    return !r.x.cflag;
}

static int dpmi_init(void)
{
    union REGS r;
    struct SREGS s;
    segread(&s);
    dsBase = seg_base(s.ds);
    if (rmSeg) return 1;
    memset(&r, 0, sizeof r);
    r.w.ax = 0x0100; r.w.bx = 64;                     /* 1 KB of DOS memory for VBE calls */
    int386(0x31, &r, &r);
    if (r.x.cflag) return 0;
    rmSeg = r.w.ax; rmSel = r.w.dx;
    return 1;
}

static unsigned long map_phys(unsigned long phys, unsigned long size)
{
    union REGS r;
    memset(&r, 0, sizeof r);
    r.w.ax = 0x0800;
    r.w.bx = (unsigned short)(phys >> 16); r.w.cx = (unsigned short)(phys & 0xFFFF);
    r.w.si = (unsigned short)(size >> 16); r.w.di = (unsigned short)(size & 0xFFFF);
    int386(0x31, &r, &r);
    if (r.x.cflag) return 0;
    return ((unsigned long)r.w.bx << 16) | r.w.cx;
}

/* ---------------- VBE ---------------- */
static unsigned char *lfb;
static int pitch, banked, gran, bankCur = -1, vbeMode;
static char modeText[64];
static unsigned char font16[4096], font8[2048];

static void read_fonts(void)
{
    RMREGS rm;
    unsigned long lin;
    memset(&rm, 0, sizeof rm);
    rm.eax = 0x1130; rm.ebx = 0x0600;
    rm_int(0x10, &rm);
    lin = ((unsigned long)rm.es << 4) + (rm.ebp & 0xFFFF);
    memcpy(font16, lin2ptr(lin), 4096);
    memset(&rm, 0, sizeof rm);
    rm.eax = 0x1130; rm.ebx = 0x0300;
    rm_int(0x10, &rm);
    lin = ((unsigned long)rm.es << 4) + (rm.ebp & 0xFFFF);
    memcpy(font8, lin2ptr(lin), 1024);                 /* chars 0-127 */
    memset(&rm, 0, sizeof rm);
    rm.eax = 0x1130; rm.ebx = 0x0400;
    rm_int(0x10, &rm);
    lin = ((unsigned long)rm.es << 4) + (rm.ebp & 0xFFFF);
    memcpy(font8 + 1024, lin2ptr(lin), 1024);          /* chars 128-255 */
}

static int find_mode(int wantW, int wantH, int *mode, unsigned long *phys, int *lin)
{
    RMREGS rm;
    unsigned char *buf = (unsigned char *)lin2ptr((unsigned long)rmSeg << 4);
    unsigned short list[128];
    int n = 0, i;
    unsigned long lp;
    memset(buf, 0, 512);
    memcpy(buf, "VBE2", 4);
    memset(&rm, 0, sizeof rm);
    rm.eax = 0x4F00; rm.es = rmSeg; rm.edi = 0;
    if (!rm_int(0x10, &rm) || (rm.eax & 0xFFFF) != 0x004F) return 0;
    if (memcmp(buf, "VESA", 4)) return 0;
    lp = ((unsigned long)*(unsigned short *)(buf + 16) << 4) + *(unsigned short *)(buf + 14);
    {
        unsigned short *ml = (unsigned short *)lin2ptr(lp);
        while (n < 127 && ml[n] != 0xFFFF) { list[n] = ml[n]; n++; }
    }
    for (i = 0; i < n; i++) {
        unsigned short attr;
        memset(buf, 0, 256);
        memset(&rm, 0, sizeof rm);
        rm.eax = 0x4F01; rm.ecx = list[i]; rm.es = rmSeg; rm.edi = 0;
        if (!rm_int(0x10, &rm) || (rm.eax & 0xFFFF) != 0x004F) continue;
        attr = *(unsigned short *)buf;
        if (!(attr & 1) || !(attr & 0x10)) continue;
        if (*(unsigned short *)(buf + 18) != wantW || *(unsigned short *)(buf + 20) != wantH) continue;
        if (buf[25] != 16 || buf[33] != 6) continue;          /* 16 bpp, 6-bit green = 5:6:5 */
        *mode = list[i];
        pitch = *(unsigned short *)(buf + 16);
        gran = *(unsigned short *)(buf + 4);
        if (gran <= 0) gran = 64;
        *phys = *(unsigned long *)(buf + 40);
        *lin = (attr & 0x80) && *phys;
        return 1;
    }
    return 0;
}

int gfx_open(void)
{
    static const int sizes[][2] = { { 800, 600 }, { 640, 480 }, { 1024, 768 } };
    RMREGS rm;
    int i, mode = 0, lin = 0;
    unsigned long phys = 0;
    if (!dpmi_init()) return 0;
    for (i = 0; i < 3; i++) if (find_mode(sizes[i][0], sizes[i][1], &mode, &phys, &lin)) { gW = sizes[i][0]; gH = sizes[i][1]; break; }
    if (!mode) return 0;
    gBuf = (PIX *)malloc((size_t)gW * gH * sizeof(PIX));
    if (!gBuf) return 0;
    read_fonts();
    banked = 1;
    if (lin) {
        unsigned long la = map_phys(phys, (unsigned long)pitch * gH + 65536UL);
        if (la) { lfb = (unsigned char *)lin2ptr(la); banked = 0; }
    }
    memset(&rm, 0, sizeof rm);
    rm.eax = 0x4F02; rm.ebx = mode | (banked ? 0 : 0x4000);
    if (!rm_int(0x10, &rm) || (rm.eax & 0xFFFF) != 0x004F) {
        if (!banked) {                                   /* LFB refused: try banked */
            banked = 1;
            memset(&rm, 0, sizeof rm);
            rm.eax = 0x4F02; rm.ebx = mode;
            if (!rm_int(0x10, &rm) || (rm.eax & 0xFFFF) != 0x004F) { free(gBuf); gBuf = NULL; return 0; }
        } else { free(gBuf); gBuf = NULL; return 0; }
    }
    vbeMode = mode;
    bankCur = -1;
    sprintf(modeText, "VESA %dx%d 16-bit (mode %Xh, %s)", gW, gH, mode, banked ? "banked" : "linear");
    diag("video: %s", modeText);
    clip_all();
    memset(gBuf, 0, (size_t)gW * gH * sizeof(PIX));
    return 1;
}

const char *gfx_mode_text(void) { return modeText; }

void gfx_close(void)
{
    union REGS r;
    memset(&r, 0, sizeof r);
    r.w.ax = 0x0003;
    int386(0x10, &r, &r);
    free(gBuf);
    gBuf = NULL;
}

/* ---------------- presenting (with the mouse pointer composited) ---------------- */
static int curX = -100, curY = -100, curShow;
static const char *ARROW[] = {
    "X           ", "XX          ", "X.X         ", "X..X        ", "X...X       ", "X....X      ",
    "X.....X     ", "X......X    ", "X.......X   ", "X........X  ", "X.........X ", "X......XXXXX",
    "X...X..X    ", "X..XX..X    ", "X.X  X..X   ", "XX   X..X   ", "X     X..X  ", "      X..X  ", "       XX   " };
#define CUR_W 12
#define CUR_H 19

static void set_bank(int b)
{
    RMREGS rm;
    if (b == bankCur) return;
    memset(&rm, 0, sizeof rm);
    rm.eax = 0x4F05; rm.ebx = 0; rm.edx = (unsigned long)(b * 64 / gran);
    rm_int(0x10, &rm);
    bankCur = b;
}

static void put_row(int y, int x0, int x1)
{
    static PIX row[1600];
    const PIX *src = gBuf + (size_t)y * gW;
    int n = x1 - x0 + 1, i;
    if (n <= 0) return;
    memcpy(row + x0, src + x0, n * sizeof(PIX));
    if (curShow && y >= curY && y < curY + CUR_H) {
        const char *a = ARROW[y - curY];
        for (i = 0; i < CUR_W; i++) {
            int x = curX + i;
            if (x < x0 || x > x1) continue;
            if (a[i] == 'X') row[x] = 0x0000;
            else if (a[i] == '.') row[x] = 0xFFFF;
        }
    }
    if (!banked) memcpy(lfb + (size_t)y * pitch + x0 * 2, row + x0, n * sizeof(PIX));
    else {
        unsigned long off = (unsigned long)y * pitch + x0 * 2, end = off + n * 2;
        const unsigned char *s = (const unsigned char *)(row + x0);
        unsigned char *win = (unsigned char *)lin2ptr(0xA0000UL);
        while (off < end) {
            int b = (int)(off >> 16);
            unsigned long lim = ((unsigned long)(b + 1) << 16), k = (end < lim ? end : lim) - off;
            set_bank(b);
            memcpy(win + (off & 0xFFFF), s, k);
            s += k; off += k;
        }
    }
}

void gfx_present_rect(int x, int y, int w, int h)
{
    int yy;
    if (x < 0) { w += x; x = 0; }
    if (y < 0) { h += y; y = 0; }
    if (x + w > gW) w = gW - x;
    if (y + h > gH) h = gH - y;
    for (yy = y; yy < y + h; yy++) put_row(yy, x, x + w - 1);
}

void gfx_present(void) { gfx_present_rect(0, 0, gW, gH); }

void g_cursor(int x, int y, int show)
{
    int ox = curX, oy = curY, os = curShow;
    if (x == curX && y == curY && show == curShow) return;
    curX = x; curY = y; curShow = show;
    if (os) gfx_present_rect(ox, oy, CUR_W, CUR_H);
    if (show) gfx_present_rect(x, y, CUR_W, CUR_H);
}

/* ---------------- primitives ---------------- */
void clip_set(int x0, int y0, int x1, int y1)
{
    clipX0 = x0 < 0 ? 0 : x0; clipY0 = y0 < 0 ? 0 : y0;
    clipX1 = x1 >= gW ? gW - 1 : x1; clipY1 = y1 >= gH ? gH - 1 : y1;
}
void clip_all(void) { clip_set(0, 0, gW - 1, gH - 1); }

#define PSET(x, y, c) do { if ((x) >= clipX0 && (x) <= clipX1 && (y) >= clipY0 && (y) <= clipY1) gBuf[(y) * gW + (x)] = (c); } while (0)

static PIX blend(PIX d, PIX s, int a)
{
    int dr = d >> 11, dg = (d >> 5) & 63, db = d & 31, sr = s >> 11, sg = (s >> 5) & 63, sb = s & 31;
    dr += ((sr - dr) * a) >> 8; dg += ((sg - dg) * a) >> 8; db += ((sb - db) * a) >> 8;
    return (PIX)((dr << 11) | (dg << 5) | db);
}

void g_fill(int x, int y, int w, int h, PIX c)
{
    int x0 = x, y0 = y, x1 = x + w - 1, y1 = y + h - 1, yy, xx;
    if (x0 < clipX0) x0 = clipX0;
    if (y0 < clipY0) y0 = clipY0;
    if (x1 > clipX1) x1 = clipX1;
    if (y1 > clipY1) y1 = clipY1;
    for (yy = y0; yy <= y1; yy++) { PIX *p = gBuf + yy * gW; for (xx = x0; xx <= x1; xx++) p[xx] = c; }
}

void g_fill_blend(int x, int y, int w, int h, PIX c, int a)
{
    int x0 = x, y0 = y, x1 = x + w - 1, y1 = y + h - 1, yy, xx;
    if (x0 < clipX0) x0 = clipX0;
    if (y0 < clipY0) y0 = clipY0;
    if (x1 > clipX1) x1 = clipX1;
    if (y1 > clipY1) y1 = clipY1;
    for (yy = y0; yy <= y1; yy++) { PIX *p = gBuf + yy * gW; for (xx = x0; xx <= x1; xx++) p[xx] = blend(p[xx], c, a); }
}

void g_hline(int x0, int x1, int y, PIX c)
{
    int t;
    if (x0 > x1) { t = x0; x0 = x1; x1 = t; }
    if (y < clipY0 || y > clipY1) return;
    if (x0 < clipX0) x0 = clipX0;
    if (x1 > clipX1) x1 = clipX1;
    for (t = x0; t <= x1; t++) gBuf[y * gW + t] = c;
}
void g_vline(int x, int y0, int y1, PIX c)
{
    int t;
    if (y0 > y1) { t = y0; y0 = y1; y1 = t; }
    if (x < clipX0 || x > clipX1) return;
    if (y0 < clipY0) y0 = clipY0;
    if (y1 > clipY1) y1 = clipY1;
    for (t = y0; t <= y1; t++) gBuf[t * gW + x] = c;
}
void g_rect(int x, int y, int w, int h, PIX c)
{
    g_hline(x, x + w - 1, y, c); g_hline(x, x + w - 1, y + h - 1, c);
    g_vline(x, y, y + h - 1, c); g_vline(x + w - 1, y, y + h - 1, c);
}

/* Liang-Barsky clip of a segment to a box (keeps Bresenham loops short) */
static int clip_seg(double *x0, double *y0, double *x1, double *y1, double bx0, double by0, double bx1, double by1)
{
    double t0 = 0, t1 = 1, dx = *x1 - *x0, dy = *y1 - *y0, p[4], q[4];
    int i;
    p[0] = -dx; q[0] = *x0 - bx0; p[1] = dx; q[1] = bx1 - *x0;
    p[2] = -dy; q[2] = *y0 - by0; p[3] = dy; q[3] = by1 - *y0;
    for (i = 0; i < 4; i++) {
        if (p[i] == 0) { if (q[i] < 0) return 0; }
        else {
            double r = q[i] / p[i];
            if (p[i] < 0) { if (r > t1) return 0; if (r > t0) t0 = r; }
            else { if (r < t0) return 0; if (r < t1) t1 = r; }
        }
    }
    *x1 = *x0 + t1 * dx; *y1 = *y0 + t1 * dy;
    *x0 = *x0 + t0 * dx; *y0 = *y0 + t0 * dy;
    return 1;
}

static void line_raw(int x0, int y0, int x1, int y1, PIX c, int on, int off)
{
    int dx = abs(x1 - x0), sx = x0 < x1 ? 1 : -1, dy = -abs(y1 - y0), sy = y0 < y1 ? 1 : -1, err = dx + dy, e2, k = 0;
    for (;;) {
        if (!on || (k % (on + off)) < on) PSET(x0, y0, c);
        k++;
        if (x0 == x1 && y0 == y1) break;
        e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}

static void line_any(int x0, int y0, int x1, int y1, int w, PIX c, int on, int off)
{
    double a = x0, b = y0, cc = x1, d = y1;
    int i;
    if (!clip_seg(&a, &b, &cc, &d, clipX0 - w, clipY0 - w, clipX1 + w, clipY1 + w)) return;
    x0 = (int)a; y0 = (int)b; x1 = (int)cc; y1 = (int)d;
    if (w <= 1) { line_raw(x0, y0, x1, y1, c, on, off); return; }
    if (abs(x1 - x0) >= abs(y1 - y0)) for (i = -(w / 2); i < w - w / 2; i++) line_raw(x0, y0 + i, x1, y1 + i, c, on, off);
    else for (i = -(w / 2); i < w - w / 2; i++) line_raw(x0 + i, y0, x1 + i, y1, c, on, off);
}

void g_line(int x0, int y0, int x1, int y1, PIX c) { line_any(x0, y0, x1, y1, 1, c, 0, 0); }
void g_line_w(int x0, int y0, int x1, int y1, int w, PIX c) { line_any(x0, y0, x1, y1, w, c, 0, 0); }
void g_dash(int x0, int y0, int x1, int y1, int w, PIX c, int on, int off) { line_any(x0, y0, x1, y1, w, c, on, off); }

void g_circle(int cx, int cy, int r, PIX c)
{
    int x = r, y = 0, err = 1 - r;
    if (cx + r < clipX0 || cx - r > clipX1 || cy + r < clipY0 || cy - r > clipY1) return;
    while (x >= y) {
        PSET(cx + x, cy + y, c); PSET(cx + y, cy + x, c); PSET(cx - y, cy + x, c); PSET(cx - x, cy + y, c);
        PSET(cx - x, cy - y, c); PSET(cx - y, cy - x, c); PSET(cx + y, cy - x, c); PSET(cx + x, cy - y, c);
        y++;
        if (err < 0) err += 2 * y + 1; else { x--; err += 2 * (y - x) + 1; }
    }
}
void g_circle_w(int cx, int cy, int r, int w, PIX c) { int i; for (i = 0; i < w; i++) if (r - i > 0) g_circle(cx, cy, r - i, c); }

void g_disc(int cx, int cy, int r, PIX c)
{
    int y;
    for (y = -r; y <= r; y++) { int x = (int)sqrt((double)(r * r - y * y)); g_hline(cx - x, cx + x, cy + y, c); }
}
void g_disc_blend(int cx, int cy, int r, PIX c, int a)
{
    int y;
    for (y = -r; y <= r; y++) {
        int x = (int)sqrt((double)(r * r - y * y));
        g_fill_blend(cx - x, cy + y, 2 * x + 1, 1, c, a);
    }
}

static int cmp_int(const void *a, const void *b) { return *(const int *)a - *(const int *)b; }

void g_poly_fill(const int *xy, int n, PIX c, int alpha)
{
    static int xs[512];
    int ymin = 1 << 30, ymax = -(1 << 30), i, y;
    if (n < 3) return;
    for (i = 0; i < n; i++) { if (xy[i * 2 + 1] < ymin) ymin = xy[i * 2 + 1]; if (xy[i * 2 + 1] > ymax) ymax = xy[i * 2 + 1]; }
    if (ymin < clipY0) ymin = clipY0;
    if (ymax > clipY1) ymax = clipY1;
    for (y = ymin; y <= ymax; y++) {
        int k = 0;
        for (i = 0; i < n && k < 510; i++) {
            int x0 = xy[i * 2], y0 = xy[i * 2 + 1], x1 = xy[((i + 1) % n) * 2], y1 = xy[((i + 1) % n) * 2 + 1];
            if ((y0 <= y && y1 > y) || (y1 <= y && y0 > y))
                xs[k++] = x0 + (int)((double)(y - y0) * (x1 - x0) / (double)(y1 - y0));
        }
        qsort(xs, k, sizeof(int), cmp_int);
        for (i = 0; i + 1 < k; i += 2) {
            if (alpha >= 256) g_hline(xs[i], xs[i + 1], y, c);
            else g_fill_blend(xs[i], y, xs[i + 1] - xs[i] + 1, 1, c, alpha);
        }
    }
}

void g_bevel(int x, int y, int w, int h, int sunken, PIX face, PIX light, PIX dark)
{
    g_fill(x, y, w, h, face);
    g_hline(x, x + w - 1, y, sunken ? dark : light);
    g_vline(x, y, y + h - 1, sunken ? dark : light);
    g_hline(x, x + w - 1, y + h - 1, sunken ? light : dark);
    g_vline(x + w - 1, y, y + h - 1, sunken ? light : dark);
}

void g_blit(int x, int y, const PIX *src, int w, int h, int stride)
{
    int yy, x0 = x, x1 = x + w - 1, sx0;
    if (x0 < clipX0) x0 = clipX0;
    if (x1 > clipX1) x1 = clipX1;
    if (x0 > x1) return;
    sx0 = x0 - x;
    for (yy = 0; yy < h; yy++) {
        int ty = y + yy;
        if (ty < clipY0 || ty > clipY1) continue;
        memcpy(gBuf + ty * gW + x0, src + yy * stride + sx0, (x1 - x0 + 1) * sizeof(PIX));
    }
}

/* ---------------- text ---------------- */
int g_text_h(int font) { return font == F_SMALL ? 8 : font == F_BIG ? 32 : 16; }
int g_text_w(const char *s, int font, int bold) { return (int)strlen(s) * (font == F_BIG ? 16 : 8) + (bold && *s ? 1 : 0); }

int g_text(int x, int y, const char *s, int font, PIX c, int bold)
{
    int x0 = x;
    for (; *s; s++) {
        unsigned char ch = (unsigned char)*s;
        int r, b, h = font == F_SMALL ? 8 : 16, sc = font == F_BIG ? 2 : 1;
        const unsigned char *g = font == F_SMALL ? font8 + ch * 8 : font16 + ch * 16;
        if (x > clipX1) break;
        for (r = 0; r < h; r++) {
            unsigned bits = g[r];
            if (!bits) continue;
            for (b = 0; b < 8; b++) if (bits & (0x80 >> b)) {
                int px = x + b * sc, py = y + r * sc, k;
                if (sc == 1) { PSET(px, py, c); if (bold) PSET(px + 1, py, c); }
                else for (k = 0; k < 4; k++) { PSET(px + (k & 1), py + (k >> 1), c); if (bold) PSET(px + 2 + (k & 1) - 1, py + (k >> 1), c); }
            }
        }
        x += 8 * sc;
    }
    return x - x0 + (bold ? 1 : 0);
}

void g_text_box(int x, int y, const char *s, int font, PIX fg, PIX bg, int bold)
{
    int w = g_text_w(s, font, bold) + 8, h = g_text_h(font) + 4;
    g_fill(x, y, w, h, bg);
    g_text(x + 4, y + 2, s, font, fg, bold);
}

/* ---------------- night mode ---------------- */
PIX g_night(PIX c)
{
    int r = (c >> 11) << 3, g = ((c >> 5) & 63) << 2, b = (c & 31) << 3;
    int lum = (r * 30 + g * 59 + b * 11) / 100;
    return RGB565(lum * 3 / 8 + 6, lum / 28, lum / 40);      /* dark red: keeps night vision */
}

void g_night_rect(int x, int y, int w, int h)
{
    static PIX *lut;
    int yy, xx;
    if (!lut) {
        int i;
        lut = (PIX *)malloc(65536UL * sizeof(PIX));
        if (!lut) return;
        for (i = 0; i < 65536; i++) lut[i] = g_night((PIX)i);
    }
    for (yy = y; yy < y + h; yy++) {
        PIX *p;
        if (yy < clipY0 || yy > clipY1) continue;
        p = gBuf + yy * gW;
        for (xx = x; xx < x + w; xx++) if (xx >= clipX0 && xx <= clipX1) p[xx] = lut[p[xx]];
    }
}

/* ---------------- screenshot (24-bit BMP) ---------------- */
int g_save_bmp(const char *path)
{
    FILE *f = fopen(path, "wb");
    unsigned char hd[54], *row;
    int y, x, rs = (gW * 3 + 3) & ~3;
    unsigned long size = 54 + (unsigned long)rs * gH;
    if (!f) return 0;
    memset(hd, 0, sizeof hd);
    hd[0] = 'B'; hd[1] = 'M';
    *(unsigned long *)(hd + 2) = size;
    *(unsigned long *)(hd + 10) = 54;
    *(unsigned long *)(hd + 14) = 40;
    *(long *)(hd + 18) = gW;
    *(long *)(hd + 22) = gH;
    *(unsigned short *)(hd + 26) = 1;
    *(unsigned short *)(hd + 28) = 24;
    *(unsigned long *)(hd + 34) = (unsigned long)rs * gH;
    fwrite(hd, 1, 54, f);
    row = (unsigned char *)calloc(rs, 1);
    if (!row) { fclose(f); return 0; }
    for (y = gH - 1; y >= 0; y--) {
        for (x = 0; x < gW; x++) {
            PIX c = gBuf[y * gW + x];
            row[x * 3 + 2] = (unsigned char)(((c >> 11) << 3) | (c >> 13));
            row[x * 3 + 1] = (unsigned char)((((c >> 5) & 63) << 2) | ((c >> 9) & 3));
            row[x * 3 + 0] = (unsigned char)(((c & 31) << 3) | ((c >> 2) & 7));
        }
        fwrite(row, 1, rs, f);
    }
    free(row);
    fclose(f);
    return 1;
}
