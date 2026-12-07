/* DOS TAK 32-bit - VESA map screen: toolbar, map, contacts, chat, dialogs. Mouse/touch and keyboard. */
#include "core.h"
#include "ui.h"
#include "forms.h"
#include "gfx.h"
#include "tiles32.h"
#include <dos.h>

/* ------------------------------------------------------------------ */
/* state                                                                */
/* ------------------------------------------------------------------ */
static int MX, MY, MW, MH, LX, LW, CY, CH, TBW, TOPH = 18, STH = 18;
static int mapZoom = 13;
static double mapCx, mapCy, rotDeg;
static int measureState;                 /* 0 off, 1 waiting A, 2 waiting B, 3 shown */
static double measA[2], measB[2];
static int drawMode, drawN;              /* 1 line, 2 area, 3 box, 4 circle */
static double drawPts[MAXSP * 2];
static const char *placeType;            /* MARK: next map tap drops this type */
static int chatTo = -1, chatScroll;
static char input[200];
static int inLen;
static DWORD lastDraw;
static int sortIdx[MAXC], nsort, listTop;
#define LTABH 22                         /* Contacts | Map items tab row */
static int curMX = -1, curMY = -1;
static int shotSeq;

typedef struct { PIX face, light, dark, text, bg, listText, sel, selText, on, title, titleText, status, hud, hudText, grid; } PAL;
static PAL P;

static PIX NC(unsigned long c) { PIX p = C565(c); return cfg.night ? g_night(p) : p; }

static void palette(void)
{
    if (cfg.night) {
        P.face = RGB565(25, 0, 0); P.light = RGB565(110, 0, 0); P.dark = RGB565(60, 0, 0);
        P.text = RGB565(255, 80, 80); P.bg = RGB565(0, 0, 0); P.listText = RGB565(255, 70, 70);
        P.sel = RGB565(110, 0, 0); P.selText = RGB565(255, 120, 120); P.on = RGB565(110, 0, 0);
        P.title = RGB565(40, 0, 0); P.titleText = RGB565(255, 80, 80); P.status = RGB565(30, 0, 0);
        P.hud = RGB565(25, 0, 0); P.hudText = RGB565(255, 70, 70); P.grid = RGB565(70, 10, 10);
    } else if (cfg.theme) {                       /* dark theme */
        P.face = RGB565(52, 54, 58); P.light = RGB565(92, 95, 101); P.dark = RGB565(18, 18, 20);
        P.text = RGB565(235, 235, 235); P.bg = RGB565(30, 31, 34); P.listText = RGB565(225, 225, 225);
        P.sel = RGB565(0, 84, 153); P.selText = RGB565(255, 255, 255); P.on = RGB565(0, 95, 170);
        P.title = RGB565(22, 44, 84); P.titleText = RGB565(255, 255, 255); P.status = RGB565(45, 47, 50);
        P.hud = RGB565(40, 42, 45); P.hudText = RGB565(232, 232, 232); P.grid = RGB565(64, 66, 70);
    } else {
        P.face = RGB565(192, 192, 192); P.light = RGB565(255, 255, 255); P.dark = RGB565(128, 128, 128);
        P.text = RGB565(0, 0, 0); P.bg = RGB565(255, 255, 255); P.listText = RGB565(0, 0, 0);
        P.sel = RGB565(212, 208, 200); P.selText = RGB565(0, 0, 0); P.on = RGB565(255, 215, 110);
        P.title = RGB565(0, 0, 128); P.titleText = RGB565(255, 255, 255); P.status = RGB565(192, 192, 192);
        P.hud = RGB565(255, 255, 240); P.hudText = RGB565(0, 0, 0); P.grid = RGB565(200, 200, 190);
    }
}

static void layout(void)
{
    TBW = cfg.bigButtons ? 96 : 78;
    LW = cfg.showList ? cfg.listW : 0;
    if (LW > gW / 2) LW = gW / 2;
    CH = cfg.showChat ? cfg.chatH : 0;
    if (CH > gH / 2) CH = gH / 2;
    MX = TBW; MY = TOPH;
    MW = gW - TBW - LW - (LW ? 4 : 0);
    MH = gH - TOPH - STH - CH - (CH ? 4 : 0);
    LX = gW - LW;
    CY = MY + MH + (CH ? 4 : 0);
}

/* ------------------------------------------------------------------ */
/* map transforms                                                       */
/* ------------------------------------------------------------------ */
static double rc = 1, rs = 0;

static void w2s(double lat, double lon, double *sx, double *sy)
{
    double wx, wy, dx, dy, world = 256.0 * (double)(1L << mapZoom);
    merc_world(lat, lon, mapZoom, &wx, &wy);
    dx = wx - mapCx; dy = wy - mapCy;
    if (dx > world / 2) dx -= world; else if (dx < -world / 2) dx += world;
    if (rotDeg != 0) { double rx = dx * rc + dy * rs, ry = -dx * rs + dy * rc; dx = rx; dy = ry; }
    *sx = MX + MW / 2.0 + dx; *sy = MY + MH / 2.0 + dy;
}

static void s2w(double sx, double sy, double *lat, double *lon)
{
    double dx = sx - (MX + MW / 2.0), dy = sy - (MY + MH / 2.0);
    if (rotDeg != 0) { double ux = dx * rc - dy * rs, uy = dx * rs + dy * rc; dx = ux; dy = uy; }
    merc_latlon(mapCx + dx, mapCy + dy, mapZoom, lat, lon);
}

static void map_center(double lat, double lon) { merc_world(lat, lon, mapZoom, &mapCx, &mapCy); }
static void map_get_center(double *lat, double *lon) { merc_latlon(mapCx, mapCy, mapZoom, lat, lon); }

static void map_zoom(int dz)
{
    double la, lo;
    int nz = mapZoom + dz;
    if (nz < 3) nz = 3;
    if (nz > 18) nz = 18;
    if (nz == mapZoom) return;
    map_get_center(&la, &lo);
    mapZoom = nz;
    map_center(la, lo);
    tiles_clear_queue();
    uiDirty = 1;
}

static double mpp(void)
{
    double la, lo;
    map_get_center(&la, &lo);
    return 156543.03392 * cos(la * PI / 180.0) / (double)(1L << mapZoom);
}

/* ------------------------------------------------------------------ */
/* tiles                                                                */
/* ------------------------------------------------------------------ */
static void blit_tile(int sx, int sy, const TILE *t, int ox, int oy, int sub)
{
    int y, x, step = (sub << 16) / 256;
    for (y = 0; y < 256; y++) {
        int ty = sy + y, srow;
        PIX *dst;
        int fx;
        if (ty < clipY0 || ty > clipY1) continue;
        srow = (oy + ((y * step) >> 16)) * 256;
        dst = gBuf + ty * gW;
        fx = ox << 16;
        for (x = 0; x < 256; x++, fx += step) {
            int tx = sx + x;
            if (tx < clipX0 || tx > clipX1) continue;
            {
                int si = srow + (fx >> 16);
                if (t->alpha) {
                    int a = t->alpha[si];
                    if (a > 8) {
                        PIX d = dst[tx], s = t->px[si];
                        int dr = d >> 11, dg = (d >> 5) & 63, db = d & 31;
                        dr += (((s >> 11) - dr) * a) >> 8; dg += ((((s >> 5) & 63) - dg) * a) >> 8; db += (((s & 31) - db) * a) >> 8;
                        dst[tx] = (PIX)((dr << 11) | (dg << 5) | db);
                    }
                } else dst[tx] = t->px[si];
            }
        }
    }
}

static int draw_tile(int sx, int sy, int layer, int z, long tx, long ty)
{
    int zt = z > 16 ? 16 : z, zz;
    long n = 1L << z;
    tx = ((tx % n) + n) % n;
    if (ty < 0 || ty >= n) return 0;
    for (zz = zt; zz >= 0 && z - zz <= 7; zz--) {
        int d = z - zz, sub = 256 >> d;
        const TILE *t = tile_get(layer, zz, (int)(tx >> d), (int)(ty >> d), zz == zt);
        if (t) {
            blit_tile(sx, sy, t, (int)(tx & ((1L << d) - 1)) * sub, (int)(ty & ((1L << d) - 1)) * sub, sub);
            return 1;
        }
    }
    return 0;
}

static void draw_base(int x0, int y0, int w, int h, double cx, double cy)
{
    long tx0 = (long)floor((cx - w / 2.0) / 256.0), ty0 = (long)floor((cy - h / 2.0) / 256.0);
    long tx1 = (long)floor((cx + w / 2.0) / 256.0), ty1 = (long)floor((cy + h / 2.0) / 256.0), tx, ty;
    g_fill(x0, y0, w, h, cfg.layer == 2 ? RGB565(236, 234, 222) : RGB565(200, 200, 192));
    for (ty = ty0; ty <= ty1; ty++) for (tx = tx0; tx <= tx1; tx++) {
        int sx = x0 + (int)(tx * 256 - (cx - w / 2.0)), sy = y0 + (int)(ty * 256 - (cy - h / 2.0));
        if (cfg.layer != 2) draw_tile(sx, sy, cfg.layer, mapZoom, tx, ty);
        else { g_rect(sx, sy, 256, 256, RGB565(200, 198, 186)); }
        if (cfg.hydro) draw_tile(sx, sy, LAYER_HYDRO, mapZoom, tx, ty);
    }
}

static void draw_tiles(void)
{
    if (rotDeg == 0) { draw_base(MX, MY, MW, MH, mapCx, mapCy); return; }
    {
        static PIX *base;
        static int bsz;
        int D = (int)sqrt((double)MW * MW + (double)MH * MH) + 4, y, x;
        PIX *saveBuf = gBuf;
        int sW = gW, sH = gH;
        long c16 = (long)(rc * 65536.0), s16 = (long)(rs * 65536.0);
        if (bsz != D) { free(base); base = (PIX *)malloc((size_t)D * D * sizeof(PIX)); bsz = base ? D : 0; }
        if (!base) { draw_base(MX, MY, MW, MH, mapCx, mapCy); return; }
        gBuf = base; gW = D; gH = D;
        clip_set(0, 0, D - 1, D - 1);
        draw_base(0, 0, D, D, mapCx, mapCy);
        gBuf = saveBuf; gW = sW; gH = sH;
        clip_set(MX, MY, MX + MW - 1, MY + MH - 1);
        for (y = 0; y < MH; y++) {
            long dy = y - MH / 2, dx0 = -MW / 2;
            long fx = (D / 2L << 16) + dx0 * c16 - dy * s16, fy = (D / 2L << 16) + dx0 * s16 + dy * c16;
            PIX *dst = gBuf + (MY + y) * gW + MX;
            for (x = 0; x < MW; x++, fx += c16, fy += s16) {
                int bx = (int)(fx >> 16), by = (int)(fy >> 16);
                dst[x] = (bx >= 0 && by >= 0 && bx < D && by < D) ? base[by * D + bx] : 0;
            }
        }
    }
}

/* ------------------------------------------------------------------ */
/* symbols and overlays                                                 */
/* ------------------------------------------------------------------ */
static void label_now(int x, int y, const char *s, PIX fg)
{
    int w = g_text_w(s, F_SMALL, 0);
    g_fill_blend(x - 1, y - 1, w + 2, 10, cfg.night ? RGB565(0, 0, 0) : RGB565(255, 255, 255), 170);
    g_text(x, y, s, F_SMALL, fg, 0);
}

/* Names on the map are queued and placed after all symbols, in priority order:
   0 me, 1 selected contact, 2 contacts, 3 drawings, 4 overlay items.
   cfg.mapLabels: 0 all, 1 auto (a name that would overlap one already shown is left out),
   2 off (only the selected contact keeps its name). */
typedef struct { short x, y; unsigned char prio; PIX fg; char s[48]; } MLAB;
#define MAXLAB 400
static MLAB mlab[MAXLAB];
static int nmlab;
static void label(int x, int y, const char *s, PIX fg, int prio)
{
    MLAB *l;
    if (!s || !s[0] || nmlab >= MAXLAB) return;
    l = &mlab[nmlab++];
    l->x = (short)x; l->y = (short)y; l->prio = (unsigned char)prio; l->fg = fg;
    scopy(l->s, s, sizeof l->s);
}
static void labels_flush(void)
{
    static short box[MAXLAB][4];
    int nb = 0, p, i, k;
    for (p = 0; p <= 4; p++)
        for (i = 0; i < nmlab; i++) {
            MLAB *l = &mlab[i];
            int x0, y0, x1, y1, clash = 0;
            if (l->prio != p) continue;
            if (cfg.mapLabels == 2 && p != 1) continue;
            x0 = l->x - 2; y0 = l->y - 2; x1 = l->x + g_text_w(l->s, F_SMALL, 0) + 2; y1 = l->y + 10;
            if (cfg.mapLabels == 1 && p > 1)
                for (k = 0; k < nb && !clash; k++)
                    clash = x0 < box[k][2] && box[k][0] < x1 && y0 < box[k][3] && box[k][1] < y1;
            if (clash) continue;
            if (nb < MAXLAB) { box[nb][0] = (short)x0; box[nb][1] = (short)y0; box[nb][2] = (short)x1; box[nb][3] = (short)y1; nb++; }
            label_now(l->x, l->y, l->s, l->fg);
        }
    nmlab = 0;
}

static void symbol(int x, int y, const CONTACT *c, int selected)
{
    char aff = (c->type[0] == 'a' && c->type[1] == '-') ? c->type[2] : 0;
    int stale = !c->own && (long)(ms_now() - c->stale) > 0;
    PIX frame = cfg.night ? RGB565(255, 90, 90) : RGB565(0, 0, 0);
    PIX fill;
    if (!strncmp(c->type, "a-f-G-U-C", 9) && !c->own) {             /* TAK user: team-colored dot */
        fill = NC(team_color(c->team));
        if (stale) fill = RGB565(150, 150, 150);
        if (c->hastrack && c->speed > 0.5) {
            double a = c->course * PI / 180.0;
            g_line_w(x, y, x + (int)(sin(a) * 18), y - (int)(cos(a) * 18), 2, frame);
        }
        g_disc(x, y, 7, fill);
        g_circle(x, y, 7, frame);
        g_circle(x, y, 8, frame);
    } else if (!strcmp(c->type, "b-m-p-w") || !strncmp(c->type, "b-m-p", 5)) {
        fill = NC(RGBV(255, 0, 255));
        g_disc(x, y, 5, fill);
        g_circle(x, y, 6, frame);
        g_circle(x, y, 9, fill);
    } else if (aff == 'h' || aff == 'j' || aff == 'k') {             /* hostile: diamond */
        int xy[8];
        fill = NC(RGBV(255, 128, 128));
        xy[0] = x; xy[1] = y - 10; xy[2] = x + 10; xy[3] = y; xy[4] = x; xy[5] = y + 10; xy[6] = x - 10; xy[7] = y;
        g_poly_fill(xy, 4, fill, 256);
        g_line_w(x, y - 10, x + 10, y, 2, frame); g_line_w(x + 10, y, x, y + 10, 2, frame);
        g_line_w(x, y + 10, x - 10, y, 2, frame); g_line_w(x - 10, y, x, y - 10, 2, frame);
    } else if (aff == 'n') {                                         /* neutral: square */
        fill = NC(RGBV(170, 255, 170));
        g_fill(x - 8, y - 8, 17, 17, fill);
        g_rect(x - 8, y - 8, 17, 17, frame); g_rect(x - 7, y - 7, 15, 15, frame);
    } else if (aff == 'u' || aff == 'p') {                           /* unknown: quatrefoil-ish */
        fill = NC(RGBV(255, 255, 128));
        g_disc(x - 4, y - 4, 5, fill); g_disc(x + 4, y - 4, 5, fill); g_disc(x - 4, y + 4, 5, fill); g_disc(x + 4, y + 4, 5, fill);
        g_disc(x, y, 6, fill);
        g_circle(x, y, 10, frame);
    } else {                                                         /* friendly / other: rectangle */
        fill = NC(c->hasColor ? (c->color & 0xFFFFFFUL) : RGBV(128, 224, 255));
        g_fill(x - 10, y - 7, 21, 15, fill);
        g_rect(x - 10, y - 7, 21, 15, frame); g_rect(x - 9, y - 6, 19, 13, frame);
    }
    if (selected) { g_circle_w(x, y, 15, 2, cfg.night ? RGB565(255, 140, 140) : RGB565(255, 200, 0)); }
    label(x + 12, y + 6, c->cs, stale ? RGB565(110, 110, 110) : (cfg.night ? RGB565(255, 90, 90) : RGB565(0, 0, 0)), selected ? 1 : 2);
}

static void draw_self(void)
{
    double la, lo, sx, sy, hdg, spd;
    const char *how;
    PIX c = cfg.night ? RGB565(255, 60, 60) : RGB565(0, 160, 255), k = RGB565(0, 0, 0);
    my_pos(&la, &lo, &how);
    w2s(la, lo, &sx, &sy);
    if (gps_heading(&hdg, &spd) || (cfg.gps && gpsHave)) {
        double a = (hdg - rotDeg) * PI / 180.0;
        int xy[8];
        xy[0] = (int)(sx + sin(a) * 14); xy[1] = (int)(sy - cos(a) * 14);
        xy[2] = (int)(sx + sin(a + 2.5) * 10); xy[3] = (int)(sy - cos(a + 2.5) * 10);
        xy[4] = (int)sx; xy[5] = (int)sy;
        xy[6] = (int)(sx + sin(a - 2.5) * 10); xy[7] = (int)(sy - cos(a - 2.5) * 10);
        g_poly_fill(xy, 4, c, 256);
        g_line(xy[0], xy[1], xy[2], xy[3], k); g_line(xy[2], xy[3], xy[4], xy[5], k);
        g_line(xy[4], xy[5], xy[6], xy[7], k); g_line(xy[6], xy[7], xy[0], xy[1], k);
    } else {
        g_disc((int)sx, (int)sy, 7, c);
        g_circle((int)sx, (int)sy, 7, k);
        g_disc((int)sx, (int)sy, 2, k);
    }
    label((int)sx + 12, (int)sy + 6, cfg.callsign, cfg.night ? RGB565(255, 90, 90) : RGB565(0, 0, 0), 0);
}

static void poly_screen(const double *pts, int n, int *xy)
{
    int i;
    for (i = 0; i < n; i++) { double sx, sy; w2s(pts[i * 2], pts[i * 2 + 1], &sx, &sy); xy[i * 2] = (int)sx; xy[i * 2 + 1] = (int)sy; }
}

static void draw_shapes(void)
{
    static int xy[(MAXSP + 4) * 2];
    int i, k;
    for (i = 0; i < nshapes; i++) {
        SHAPE *s = &shapes[i];
        PIX c = NC(s->stroke);
        if (s->kind == SH_CIRCLE) {
            double sx, sy;
            int r;
            w2s(s->clat, s->clon, &sx, &sy);
            r = (int)(s->radius / mpp());
            if (r < 2 || r > 4000) continue;
            if (s->hasFill) g_disc_blend((int)sx, (int)sy, r, NC(s->fill), 64);
            g_circle_w((int)sx, (int)sy, r, s->width > 3 ? 3 : s->width, c);
            if (s->fence) g_circle((int)sx, (int)sy, r + 3, c);
            label((int)sx + 4, (int)sy - r - 12, s->name, cfg.night ? RGB565(255, 90, 90) : c, 3);
            continue;
        }
        if (s->npts < 2 || s->npts > MAXSP + 2) continue;
        poly_screen(s->pts, s->npts, xy);
        if (s->kind == SH_POLY && s->hasFill) g_poly_fill(xy, s->npts, NC(s->fill), 64);
        for (k = 0; k + 1 < s->npts; k++) g_line_w(xy[k * 2], xy[k * 2 + 1], xy[k * 2 + 2], xy[k * 2 + 3], s->width > 4 ? 4 : s->width, c);
        if (s->kind == SH_POLY) g_line_w(xy[(s->npts - 1) * 2], xy[(s->npts - 1) * 2 + 1], xy[0], xy[1], s->width > 4 ? 4 : s->width, c);
        if (s->fence) for (k = 0; k < s->npts; k++) g_dash(xy[k * 2], xy[k * 2 + 1], xy[((k + 1) % s->npts) * 2], xy[((k + 1) % s->npts) * 2 + 1], 1, c, 3, 3);
        label(xy[0] + 4, xy[1] - 12, s->name, cfg.night ? RGB565(255, 90, 90) : c, 3);
    }
}

static void draw_overlays(void)
{
    static int xy[1024];
    int i, k;
    for (i = 0; i < novs; i++) {
        OVITEM *it = &ovs[i].it;
        PIX c = NC(it->color == 0xFFFFFFFFUL ? RGBV(255, 0, 255) : RGBV(it->color & 0xFF, (it->color >> 8) & 0xFF, (it->color >> 16) & 0xFF));
        if (it->kind == OV_POINT && it->npts > 0) {
            double sx, sy;
            w2s(it->pts[0], it->pts[1], &sx, &sy);
            g_disc((int)sx, (int)sy, 4, c);
            if (it->name[0]) label((int)sx + 6, (int)sy - 4, it->name, c, 4);
            continue;
        }
        if (it->npts < 2) continue;
        {
            int n = it->npts > 500 ? 500 : it->npts;
            poly_screen(it->pts, n, xy);
            if (it->kind == OV_POLY) g_poly_fill(xy, n, c, 48);
            for (k = 0; k + 1 < n; k++) g_line_w(xy[k * 2], xy[k * 2 + 1], xy[k * 2 + 2], xy[k * 2 + 3], 2, c);
            if (it->name[0]) label(xy[0] + 4, xy[1] - 12, it->name, c, 4);
        }
    }
}

static void draw_trails(void)
{
    int i, k;
    if (!cfg.trails) return;
    if (selfTrail && selfTn > 1) {
        double px = 0, py = 0;
        for (k = 0; k < selfTn; k++) {
            int idx = (selfTpos - selfTn + k + TRAIL_SELF) % TRAIL_SELF;
            double sx, sy;
            w2s(selfTrail[idx * 2], selfTrail[idx * 2 + 1], &sx, &sy);
            if (k) g_line_w((int)px, (int)py, (int)sx, (int)sy, 2, cfg.night ? RGB565(200, 40, 40) : RGB565(0, 120, 255));
            px = sx; py = sy;
        }
    }
    for (i = 0; i < ncon; i++) {
        CONTACT *c = &con[i];
        double px = 0, py = 0;
        if (!c->trail || c->tn < 2) continue;
        for (k = 0; k < c->tn; k++) {
            int idx = (c->tpos - c->tn + k + TRAIL_OTHER) % TRAIL_OTHER;
            double sx, sy;
            w2s(c->trail[idx * 2], c->trail[idx * 2 + 1], &sx, &sy);
            if (k) g_line((int)px, (int)py, (int)sx, (int)sy, NC(team_color(c->team)));
            px = sx; py = sy;
        }
    }
}

static double nice_dist(double m)
{
    static const double S[] = { 10, 20, 50, 100, 200, 250, 500, 1000, 2000, 5000, 10000, 20000, 50000, 100000, 200000, 500000 };
    int i;
    for (i = 15; i > 0; i--) if (S[i] <= m) return S[i];
    return S[0];
}

static void draw_rings(void)
{
    double la, lo, sx, sy, step;
    const char *how;
    int i;
    PIX c = cfg.night ? RGB565(200, 40, 40) : RGB565(255, 0, 255);
    if (!cfg.rings) return;
    my_pos(&la, &lo, &how);
    w2s(la, lo, &sx, &sy);
    step = nice_dist(mpp() * (MW < MH ? MW : MH) / 8.0);
    for (i = 1; i <= 4; i++) {
        int r = (int)(step * i / mpp());
        char t[24];
        g_circle((int)sx, (int)sy, r, c);
        fmt_dist(step * i / 1000.0, cfg.miles, t);
        label_now((int)sx + 3, (int)sy - r - 10, t, c);
    }
}

static void draw_measure(void)
{
    double ax, ay, bx, by, km, brg, la2, lo2;
    char t[64], d[24];
    if (measureState < 2) return;
    la2 = measB[0]; lo2 = measB[1];
    if (measureState == 2) {
        if (curMX < MX || curMX >= MX + MW || curMY < MY || curMY >= MY + MH) { la2 = measA[0]; lo2 = measA[1]; }
        else s2w(curMX, curMY, &la2, &lo2);
    }
    w2s(measA[0], measA[1], &ax, &ay);
    w2s(la2, lo2, &bx, &by);
    g_line_w((int)ax, (int)ay, (int)bx, (int)by, 3, cfg.night ? RGB565(200, 50, 20) : RGB565(255, 140, 0));
    g_circle((int)ax, (int)ay, 5, RGB565(0, 0, 0));
    dist_brg(measA[0], measA[1], la2, lo2, &km, &brg);
    fmt_dist(km, cfg.miles, d);
    sprintf(t, "%s  %03.0f\xF8 %s", d, brg, compass8(brg));
    g_text_box((int)((ax + bx) / 2) + 8, (int)((ay + by) / 2) - 10, t, F_NORM,
               cfg.night ? RGB565(255, 90, 90) : RGB565(0, 0, 0), cfg.night ? RGB565(60, 0, 0) : RGB565(255, 200, 120), 1);
}

static void draw_nav(void)
{
    double la, lo, sx, sy, tx, ty, km, brg, hdg, spd;
    const char *how;
    char t[120], d[24];
    if (!navOn) return;
    if (navUid[0]) { int i = contact_find(navUid); if (i >= 0) { navLat = con[i].lat; navLon = con[i].lon; } }
    my_pos(&la, &lo, &how);
    w2s(la, lo, &sx, &sy);
    w2s(navLat, navLon, &tx, &ty);
    g_dash((int)sx, (int)sy, (int)tx, (int)ty, 3, cfg.night ? RGB565(255, 60, 60) : RGB565(0, 170, 0), 10, 6);
    g_circle_w((int)tx, (int)ty, 12, 2, cfg.night ? RGB565(255, 60, 60) : RGB565(0, 170, 0));
    dist_brg(la, lo, navLat, navLon, &km, &brg);
    fmt_dist(km, cfg.miles, d);
    if (gps_heading(&hdg, &spd)) {
        double rel = brg - hdg;
        while (rel > 180) rel -= 360;
        while (rel < -180) rel += 360;
        sprintf(t, "NAV %.20s: %s %03.0f\xF8  %s %.0f\xF8", navName, d, brg, rel < 0 ? "<< LEFT" : "RIGHT >>", fabs(rel));
    } else sprintf(t, "NAV %.20s: %s %03.0f\xF8 %s", navName, d, brg, compass8(brg));
    g_text_box(MX + MW / 2 - g_text_w(t, F_NORM, 1) / 2 - 4, MY + MH - 62, t, F_NORM,
               cfg.night ? RGB565(255, 90, 90) : RGB565(255, 255, 255), cfg.night ? RGB565(40, 0, 0) : RGB565(0, 110, 0), 1);
}

/* the route being followed: line, waypoints, destination flag */
static void draw_route(void)
{
    int i, px = 0, py = 0;
    double x, y;
    PIX c = cfg.night ? RGB565(170, 0, 0) : RGB565(0, 110, 255);
    if (!routeOn || rtAct.npts < 2) return;
    for (i = 0; i < rtAct.npts; i++) {
        w2s(rtAct.pts[i * 2], rtAct.pts[i * 2 + 1], &x, &y);
        if (x < -30000) x = -30000; if (x > 30000) x = 30000;
        if (y < -30000) y = -30000; if (y > 30000) y = 30000;
        if (i) g_line_w(px, py, (int)x, (int)y, cfg.bigButtons ? 6 : 4, c);
        px = (int)x; py = (int)y;
    }
    for (i = 0; i < rtAct.nwp; i++) {
        w2s(rtAct.wp[i].lat, rtAct.wp[i].lon, &x, &y);
        if (x < MX - 20 || y < MY - 20 || x > MX + MW + 20 || y > MY + MH + 20) continue;
        g_disc((int)x, (int)y, 6, RGB565(255, 255, 255));
        g_circle((int)x, (int)y, 6, RGB565(0, 0, 0));
        g_text_box((int)x + 9, (int)y - 8, rtAct.wp[i].name, F_NORM, RGB565(0, 0, 0), cfg.night ? RGB565(120, 40, 40) : RGB565(190, 220, 255), 0);
    }
    if (rtAct.kind == RT_ROAD) {
        int xy[6];
        w2s(rtAct.destLat, rtAct.destLon, &x, &y);
        g_line_w((int)x, (int)y, (int)x, (int)y - 22, 2, RGB565(0, 0, 0));
        xy[0] = (int)x; xy[1] = (int)y - 22; xy[2] = (int)x + 14; xy[3] = (int)y - 17; xy[4] = (int)x; xy[5] = (int)y - 12;
        g_poly_fill(xy, 3, RGB565(0, 170, 60), 256);
    }
}

/* arrow and instructions at the bottom of the map */
static void draw_route_hud(void)
{
    double la, lo, tla, tlo, km, brg, hdg, spd, rel, a;
    const char *how;
    char l1[200], l2[120], d1[24], d2[24];
    int ax = MX + MW / 2, ay = MY + MH - 100, xy[14], k;
    PIX fg = P.hudText, bg = P.hud;
    if (!routeOn || rtAct.npts < 2) return;
    my_pos(&la, &lo, &how);
    if (rtAct.kind == RT_LEGS) { tla = rtAct.wp[rtState.leg].lat; tlo = rtAct.wp[rtState.leg].lon; }
    else route_point_at(&rtAct, rtAct.progress + 60, &tla, &tlo);
    dist_brg(la, lo, tla, tlo, &km, &brg);
    rel = gps_heading(&hdg, &spd) ? brg - hdg : brg - rotDeg;
    while (rel > 180) rel -= 360;
    while (rel < -180) rel += 360;
    a = (rel - 90) * PI / 180.0;
    {
        double ca = cos(a), sa = sin(a), px2 = -sa, py2 = ca;
        static const double P0[7][2] = { { 28, 0 }, { -4, 16 }, { -4, 6 }, { -28, 6 }, { -28, -6 }, { -4, -6 }, { -4, -16 } };
        for (k = 0; k < 7; k++) {
            xy[k * 2] = ax + (int)(ca * P0[k][0] + px2 * P0[k][1]);
            xy[k * 2 + 1] = ay + (int)(sa * P0[k][0] + py2 * P0[k][1]);
        }
        g_poly_fill(xy, 7, cfg.night ? RGB565(160, 30, 30) : RGB565(0, 140, 255), 256);
    }
    if (rtAct.kind == RT_LEGS) {
        fmt_dist(km, cfg.miles, d1);
        sprintf(l1, "TO %.24s  %s  %03.0f\xF8 %s", rtAct.wp[rtState.leg].name, d1, brg, compass8(brg));
        fmt_dist(rtState.left / 1000.0, cfg.miles, d2);
        sprintf(l2, "Point %d of %d   %s to the end", rtState.leg + 1, rtAct.nwp, d2);
    } else {
        int nx = rtState.next;
        long mins = rtAct.totalM > 0 ? (long)(rtAct.totalS * rtState.left / rtAct.totalM / 60 + 0.5) : 0;
        if (nx >= 0 && nx < rtAct.nsteps) {
            fmt_dist(rtState.toNext / 1000.0, cfg.miles, d1);
            if (rtState.toNext < 60) sprintf(l1, "NOW: %.90s", rtAct.steps[nx].text);
            else sprintf(l1, "In %s: %.90s", d1, rtAct.steps[nx].text);
        } else strcpy(l1, "Follow the route");
        fmt_dist(rtState.left / 1000.0, cfg.miles, d2);
        if (rtState.off > 80) { fmt_dist(rtState.off / 1000.0, cfg.miles, d1); sprintf(l2, "Off the route (%s away)", d1); }
        else if (mins >= 60) sprintf(l2, "%s to go   about %ld h %02ld min", d2, mins / 60, mins % 60);
        else sprintf(l2, "%s to go   about %ld min", d2, mins < 1 ? 1L : mins);
    }
    g_text_box(ax - g_text_w(l1, F_NORM, 1) / 2 - 4, ay + 34, l1, F_NORM, fg, bg, 1);
    g_text_box(ax - g_text_w(l2, F_NORM, 0) / 2 - 4, ay + 54, l2, F_NORM, fg, bg, 0);
}

static void draw_all(void);
static void present(void);

/* message on screen right away (used while routing or downloading, which pause the screen) */
void ui_busy(const char *t)
{
    ui_notice(t);
    draw_all();
    present();
}

static void draw_drawmode(void)
{
    static int xy[(MAXSP + 2) * 2];
    int k, n = drawN;
    PIX c = cfg.night ? RGB565(255, 80, 80) : RGB565(255, 0, 0);
    char t[120];
    if (!drawMode) return;
    poly_screen(drawPts, n, xy);
    if (curMX >= MX && curMX < MX + MW && curMY >= MY && curMY < MY + MH && n < MAXSP) { xy[n * 2] = curMX; xy[n * 2 + 1] = curMY; n++; }
    if (drawMode == 4 && n >= 2) {
        int r = (int)sqrt((double)(xy[2] - xy[0]) * (xy[2] - xy[0]) + (double)(xy[3] - xy[1]) * (xy[3] - xy[1]));
        g_circle_w(xy[0], xy[1], r, 2, c);
    } else if (drawMode == 3 && n >= 2) {
        g_line_w(xy[0], xy[1], xy[2], xy[1], 2, c); g_line_w(xy[2], xy[1], xy[2], xy[3], 2, c);
        g_line_w(xy[2], xy[3], xy[0], xy[3], 2, c); g_line_w(xy[0], xy[3], xy[0], xy[1], 2, c);
    } else for (k = 0; k + 1 < n; k++) g_line_w(xy[k * 2], xy[k * 2 + 1], xy[k * 2 + 2], xy[k * 2 + 3], 2, c);
    for (k = 0; k < drawN; k++) g_fill(xy[k * 2] - 2, xy[k * 2 + 1] - 2, 5, 5, c);
    sprintf(t, "%s: tap points, then DONE (or Enter). Esc cancels.",
            drawMode == 1 ? "Line" : drawMode == 2 ? "Area" : drawMode == 3 ? "Box: 2 corners" : drawMode == 5 ? "Route: tap waypoints" : "Circle: center, edge");
    g_text_box(MX + 6, MY + MH - 26, t, F_NORM, P.hudText, P.hud, 0);
}

static void draw_hud(void)
{
    double la, lo, hdg, spd;
    const char *how;
    char t[120], mg[40];
    int y = MY + 6;
    my_pos(&la, &lo, &how);
    to_mgrs(la, lo, mg);
    sprintf(t, "%.20s  %s", cfg.callsign, mg);
    g_text_box(MX + 6, y, t, F_NORM, P.hudText, P.hud, 1);
    sprintf(t, "%.5f, %.5f  %s", la, lo, cfg.gps ? (gps_fresh() ? "GPS" : gpsHave ? "GPS (old)" : "NO GPS FIX") : "MANUAL");
    g_text_box(MX + 6, y + 21, t, F_SMALL, P.hudText, P.hud, 0);
    if (gps_heading(&hdg, &spd)) {
        sprintf(t, "%.0f %s  %03.0f\xF8", cfg.miles ? spd * 2.23694 : spd * 3.6, cfg.miles ? "mph" : "km/h", hdg);
        g_text_box(MX + MW - g_text_w(t, F_BIG, 1) - 16, y, t, F_BIG, P.hudText, P.hud, 1);
    }
    if (rotDeg != 0) {                                              /* north arrow */
        int cx = MX + MW - 26, cy = MY + MH - 70;
        double a = -rotDeg * PI / 180.0;
        g_disc(cx, cy, 14, P.hud);
        g_line_w(cx, cy, cx + (int)(sin(a) * 12), cy - (int)(cos(a) * 12), 3, RGB565(220, 0, 0));
        g_text(cx + (int)(sin(a) * 12) - 3, cy - (int)(cos(a) * 12) - 10, "N", F_SMALL, RGB565(220, 0, 0), 1);
    }
    {                                                              /* scale bar */
        double m = nice_dist(mpp() * 110);
        int px = (int)(m / mpp()), x1 = MX + MW - 14, x0 = x1 - px, yb = MY + MH - 14;
        char d[24];
        fmt_dist(m / 1000.0, cfg.miles, d);
        sprintf(t, "%s  z%d", d, mapZoom);
        g_text_box(x1 - g_text_w(t, F_SMALL, 0) - 8, yb - 16, t, F_SMALL, P.hudText, P.hud, 0);
        g_fill(x0, yb - 2, px, 4, cfg.night ? RGB565(255, 80, 80) : RGB565(0, 0, 0));
        g_fill(x0, yb - 6, 3, 10, cfg.night ? RGB565(255, 80, 80) : RGB565(0, 0, 0));
        g_fill(x1 - 3, yb - 6, 3, 10, cfg.night ? RGB565(255, 80, 80) : RGB565(0, 0, 0));
    }
    if (selUid[0]) {                                                /* selected contact */
        int i = contact_find(selUid);
        if (i >= 0) {
            double km, br;
            char d[24], mg2[40];
            dist_brg(la, lo, con[i].lat, con[i].lon, &km, &br);
            fmt_dist(km, cfg.miles, d);
            to_mgrs(con[i].lat, con[i].lon, mg2);
            sprintf(t, "%.24s  %s %03.0f\xF8 %s  %s", con[i].cs, d, br, compass8(br), mg2);
            g_text_box(MX + 6, MY + MH - (drawMode ? 50 : 26), t, F_NORM, P.hudText, P.hud, 0);
        } else selUid[0] = 0;
    }
}

static void draw_alerts(void)
{
    int i;
    int on = (ms_now() / 400) & 1;
    for (i = 0; i < nalerts; i++) {
        double sx, sy;
        w2s(alerts[i].lat, alerts[i].lon, &sx, &sy);
        g_circle_w((int)sx, (int)sy, on ? 22 : 16, 3, RGB565(255, 0, 0));
    }
    if (nalerts) {
        ALERT *a = &alerts[nalerts - 1];
        double la, lo, km, br;
        const char *how;
        char t[140], d[24];
        my_pos(&la, &lo, &how);
        dist_brg(la, lo, a->lat, a->lon, &km, &br);
        fmt_dist(km, cfg.miles, d);
        sprintf(t, "!! %.24s - %.20s  %s %03.0f\xF8", a->kind, a->from, d, br);
        g_text_box(MX + MW / 2 - g_text_w(t, F_NORM, 1) / 2 - 4, MY + 48, t, F_NORM,
                   RGB565(255, 255, 255), (!alertsAcked && on) ? RGB565(120, 0, 0) : RGB565(220, 0, 0), 1);
    }
}

static void draw_map(void)
{
    double hdg, spd;
    int i;
    if (cfg.trackUp && gps_heading(&hdg, &spd)) rotDeg = hdg; else if (!cfg.trackUp) rotDeg = 0;
    rc = cos(rotDeg * PI / 180.0); rs = sin(rotDeg * PI / 180.0);
    if (cfg.follow) { double la, lo; const char *how; my_pos(&la, &lo, &how); map_center(la, lo); }
    clip_set(MX, MY, MX + MW - 1, MY + MH - 1);
    draw_tiles();
    clip_set(MX, MY, MX + MW - 1, MY + MH - 1);
    if (cfg.night) g_night_rect(MX, MY, MW, MH);
    draw_overlays();
    draw_shapes();
    draw_route();
    draw_trails();
    draw_rings();
    for (i = 0; i < ncon; i++) {
        double sx, sy;
        w2s(con[i].lat, con[i].lon, &sx, &sy);
        if (sx < MX - 40 || sx > MX + MW + 40 || sy < MY - 40 || sy > MY + MH + 40) continue;
        symbol((int)sx, (int)sy, &con[i], !strcmp(con[i].uid, selUid));
    }
    draw_self();
    labels_flush();
    draw_nav();
    draw_route_hud();
    draw_measure();
    draw_alerts();
    draw_drawmode();
    draw_hud();
    if (placeType) g_text_box(MX + MW / 2 - 120, MY + 74, "Tap the map to place the marker (Esc cancels)", F_NORM, P.hudText, P.hud, 1);
    clip_all();
}

/* ------------------------------------------------------------------ */
/* panels                                                               */
/* ------------------------------------------------------------------ */
static const char *TBL[] = { "+", "-", "FOLLOW", "TRK UP", "NIGHT", "RINGS", "R & B", "TRAIL", "DRAW", "MARK", "GO TO", "911" };
#define NTB 12
static int tb_y(int i) { return TOPH + 2 + i * ((gH - TOPH - STH - 4) / NTB); }
static int tb_h(void) { return (gH - TOPH - STH - 4) / NTB - 2; }
static int tb_on(int i)
{
    switch (i) {
    case 2: return cfg.follow; case 3: return cfg.trackUp; case 4: return cfg.night; case 5: return cfg.rings;
    case 6: return measureState != 0; case 7: return cfg.trails; case 8: return drawMode != 0; case 9: return placeType != NULL;
    case 11: return emergencyOn;
    }
    return 0;
}

static void draw_toolbar(void)
{
    int i;
    g_fill(0, TOPH, TBW, gH - TOPH - STH, P.face);
    for (i = 0; i < NTB; i++) {
        int y = tb_y(i), h = tb_h(), on = tb_on(i), font = (i < 2) ? F_BIG : F_NORM;
        PIX face = on ? P.on : P.face, fg = P.text;
        const char *l = TBL[i];
        if (i == 11) { face = emergencyOn ? RGB565(255, 0, 0) : (cfg.night ? RGB565(70, 0, 0) : RGB565(200, 30, 30)); fg = RGB565(255, 255, 255); if (emergencyOn) l = "911 ON"; }
        if (i == 8 && drawMode) l = "DONE";
        g_bevel(2, y, TBW - 4, h, on, face, P.light, P.dark);
        g_text(2 + (TBW - 4 - g_text_w(l, font, 1)) / 2, y + (h - g_text_h(font)) / 2, l, font, fg, 1);
    }
}

static void fkeys(void)
{
    static const char *K[] = { "1", "Help", "2", "Setup", "3", "ChatTo", "4", "Mark", "5", "GoTo", "6", "Night",
                               "7", "Radio", "8", "Nav", "9", "Alert", "10", "Quit", "11", "Map" };
    int i, x = 2;
    char t[100];
    g_fill(0, 0, gW, TOPH, P.title);
    for (i = 0; i < 11; i++) {
        x += g_text(x, 1, K[i * 2], F_NORM, cfg.night ? RGB565(160, 40, 40) : RGB565(255, 255, 0), 0);
        x += g_text(x, 1, K[i * 2 + 1], F_NORM, P.titleText, 0) + 6;
    }
    {
        int y0, mo, dd, h, mi, s;
        plat_local(&y0, &mo, &dd, &h, &mi, &s);
        sprintf(t, "%02d:%02d", h, mi);
        g_text(gW - g_text_w(t, F_NORM, 1) - 4, 1, t, F_NORM, P.titleText, 1);
    }
}

static int cmp_rng_v(const void *a, const void *b);
static double rngOf[MAXC];
static int cmp_rng_v(const void *a, const void *b)
{
    double x = rngOf[*(const int *)a], y = rngOf[*(const int *)b];
    return x < y ? -1 : x > y;
}

static void draw_list(void)
{
    double la, lo, km, br;
    const char *how;
    int i, rows, y;
    char t[64];
    if (!LW) return;
    int cnt[2] = { 0, 0 }, tab;
    my_pos(&la, &lo, &how);
    nsort = 0;
    for (i = 0; i < ncon; i++) {
        tab = contact_is_user(&con[i]) ? 0 : 1;
        cnt[tab]++;
        if (tab != cfg.listTab) continue;
        dist_brg(la, lo, con[i].lat, con[i].lon, &km, &br); rngOf[i] = km; sortIdx[nsort++] = i;
    }
    qsort(sortIdx, nsort, sizeof(int), cmp_rng_v);
    g_fill(LX - 4, MY, 4, MH, P.face);
    for (tab = 0; tab < 2; tab++) {                 /* Contacts | Map items */
        int tx = LX + tab * (LW / 2), tw = tab ? LW - LW / 2 : LW / 2, on = tab == cfg.listTab;
        sprintf(t, "%s (%d)", tab ? "Map items" : "Contacts", cnt[tab]);
        g_bevel(tx, MY, tw, LTABH, on ? 0 : 1, on ? P.bg : P.face, P.light, P.dark);
        g_text(tx + (tw - g_text_w(t, F_NORM, 0)) / 2, MY + 3, t, F_NORM, on ? P.listText : P.text, 0);
    }
    {   /* columns chosen in F2 > Contact list columns; the callsign column takes the room that is left */
        static const short CWP[LC_COUNT] = { 0, 64, 64, 32, 36, 56, 32, 150, 40, 96 };
        int fl[LC_COUNT], nf = list_cols(0, fl), cx[LC_COUNT], cw[LC_COUNT], fixed = 0, csw, k, xx = LX + 16;
        for (k = 0; k < nf; k++) if (fl[k] != LC_CS) fixed += CWP[fl[k]] + 6;
        csw = LW - 16 - fixed;
        if (csw < 56) csw = 56;
        for (k = 0; k < nf; k++) {
            cw[k] = fl[k] == LC_CS ? csw : CWP[fl[k]];
            cx[k] = xx;
            xx += cw[k] + 6;
        }
        g_bevel(LX, MY + LTABH, LW, 18, 0, P.face, P.light, P.dark);
        for (k = 0; k < nf; k++) {
            const char *h = fl[k] == LC_CS ? (cfg.listTab ? "Item" : "Callsign") : LC_NAME[fl[k]];
            if (cx[k] >= LX + LW) continue;
            if (fl[k] == LC_RANGE || fl[k] == LC_SPEED) g_text(cx[k] + cw[k] - g_text_w(h, F_NORM, 0), MY + LTABH + 1, h, F_NORM, P.text, 0);
            else g_text(fl[k] == LC_CS && k == 0 ? LX + 4 : cx[k], MY + LTABH + 1, h, F_NORM, P.text, 0);
        }
        g_fill(LX, MY + LTABH + 18, LW, MH - LTABH - 18, P.bg);
        rows = (MH - LTABH - 20) / 17;
        if (listTop > nsort - rows) listTop = nsort - rows;
        if (listTop < 0) listTop = 0;
        clip_set(LX, MY + LTABH + 18, LX + LW - 1, MY + MH - 1);
        for (y = 0; y < rows && listTop + y < nsort; y++) {
            int ci = sortIdx[listTop + y], yy = MY + LTABH + 20 + y * 17, sel = !strcmp(con[ci].uid, selUid);
            int stale = !con[ci].own && (long)(ms_now() - con[ci].stale) > 0;
            PIX fg = sel ? P.selText : stale ? RGB565(140, 140, 140) : P.listText;
            if (sel) g_fill(LX, yy - 1, LW, 17, P.sel);
            {
                const char *ty = con[ci].type;
                unsigned long col = con[ci].own ? RGBV(255, 0, 255) : contact_is_user(&con[ci]) ? team_color(con[ci].team) :
                    ty[0] == 'a' && ty[1] == '-' ? (ty[2] == 'h' ? RGBV(255, 40, 40) : ty[2] == 'n' ? RGBV(60, 220, 60) :
                                                   ty[2] == 'u' ? RGBV(255, 255, 60) : RGBV(80, 190, 255)) : RGBV(200, 200, 200);
                g_fill(LX + 3, yy + 3, 9, 9, NC(col));
            }
            for (k = 0; k < nf; k++) {
                if (cx[k] >= LX + LW) continue;
                list_col_text(fl[k], &con[ci], la, lo, t, sizeof t);
                if (g_text_w(t, F_NORM, 0) > cw[k]) t[cw[k] / 8 > 1 ? cw[k] / 8 : 1] = 0;
                if (fl[k] == LC_RANGE || fl[k] == LC_SPEED) g_text(cx[k] + cw[k] - g_text_w(t, F_NORM, 0), yy, t, F_NORM, fg, 0);
                else g_text(cx[k], yy, t, F_NORM, fg, 0);
            }
        }
    }
    clip_all();
}

static void chat_to_text(char *t)
{
    if (chatTo >= ncon) chatTo = -1;
    sprintf(t, "To: %.12s", chatTo >= 0 ? con[chatTo].cs : "All");
}

static void draw_chat(void)
{
    int lines, i, x0 = TBW, w = gW - TBW, inY;
    char t[40];
    if (!CH) return;
    g_fill(x0, CY - 4, w, 4, P.face);
    g_fill(x0, CY, w, CH, P.bg);
    lines = (CH - 24) / 16;
    if (chatScroll > chatN - lines) chatScroll = chatN - lines;
    if (chatScroll < 0) chatScroll = 0;
    clip_set(x0, CY, x0 + w - 1, CY + CH - 25);
    for (i = 0; i < lines; i++) {
        int line = chatN - lines - chatScroll + i;
        if (line >= 0 && line < chatN) {
            const char *s = chat_line(line);
            PIX c = (strstr(s, "!! ALERT") || strstr(s, "GEOFENCE")) ? RGB565(220, 0, 0) : P.listText;
            g_text(x0 + 4, CY + 2 + i * 16, s, F_NORM, c, 0);
        }
    }
    clip_all();
    inY = CY + CH - 23;
    g_fill(x0, inY - 1, w, 24, P.face);
    chat_to_text(t);
    g_bevel(x0 + 2, inY, 136, 22, 0, P.face, P.light, P.dark);
    g_text(x0 + 8, inY + 3, t, F_NORM, P.text, 0);
    g_bevel(x0 + 142, inY, w - 142 - 70, 22, 1, P.bg, P.light, P.dark);
    clip_set(x0 + 144, inY, x0 + w - 74, inY + 21);
    {
        int vis = (w - 142 - 78) / 8, off = inLen > vis ? inLen - vis : 0, cx;
        g_text(x0 + 146, inY + 3, input + off, F_NORM, P.listText, 0);
        cx = x0 + 146 + (inLen - off) * 8;
        if ((ms_now() / 500) & 1) g_vline(cx, inY + 3, inY + 18, P.listText);
    }
    clip_all();
    g_bevel(gW - 68, inY, 66, 22, 0, P.face, P.light, P.dark);
    g_text(gW - 68 + (66 - 32) / 2, inY + 3, "Send", F_NORM, P.text, 1);
}

static void draw_status(void)
{
    char t[200], m[80], rs[80];
    int y = gH - STH;
    g_fill(0, y, gW, STH, P.status);
    g_hline(0, gW - 1, y, P.dark);
    if (uiNoticeText[0] && ms_now() - uiNoticeAt < 8000UL) { g_text(4, y + 1, uiNoticeText, F_NORM, P.text, 1); return; }
    tiles_status(m);
    radio_status(rs);
    {
        char chs[24];
        chan_status(chs);
        sprintf(t, "Mesh: %s | Server: %s%s%s%s | GPS: %s | %s%s%s",
            !cfg.mesh ? "off" : meshOk ? "on" : netOk ? "error" : "no network",
            !cfg.tcp ? "off" : streamState == 2 ? "up" : streamState == 1 ? "connecting" : "down",
            cfg.tcp && streamState == 0 && streamErr[0] ? " (see F2)" : "",
            streamState == 2 && chs[0] ? " " : "", streamState == 2 ? chs : "",
            !cfg.gps ? "manual" : gps_fresh() ? "fix" : "no fix", m, rs[0] ? " | " : "", rs);
    }
    g_text(4, y + 1, t, F_NORM, P.text, 0);
}

static void draw_all(void)
{
    palette();
    layout();
    fkeys();
    draw_toolbar();
    draw_map();
    draw_list();
    draw_chat();
    draw_status();
}

static void present(void) { gfx_present(); lastDraw = ms_now(); uiDirty = 0; }

/* ------------------------------------------------------------------ */
/* modal widgets                                                        */
/* ------------------------------------------------------------------ */
static int mouse_btn(int *x, int *y)
{
    int b;
    mouse_get(x, y, &b);
    g_cursor(*x, *y, 1);
    return b;
}

static int modal_poll_key(void)
{
    int k = key_get();
    net_poll(); core_poll(); plat_poll(); tiles_poll();
    if (uiShotAt && (long)ms_now() >= uiShotAt) {           /* test switch: capture the open dialog as-is */
        char p[MAX_PATH + 16];
        path_join(p, "");
        sprintf(p + strlen(p), "SHOT%03d.BMP", ++shotSeq);
        g_save_bmp(p);
        uiShotAt = 0;
    }
    if (uiQuitAt && (long)ms_now() >= uiQuitAt) return K_ESC;
    return k;
}

static void panel(int x, int y, int w, int h, const char *title)
{
    g_fill(x + 4, y + 4, w, h, RGB565(40, 40, 40));
    g_bevel(x, y, w, h, 0, P.face, P.light, P.dark);
    g_fill(x + 3, y + 3, w - 6, 20, P.title);
    g_text(x + 8, y + 5, title, F_NORM, P.titleText, 1);
}

static int button(int x, int y, int w, const char *t, int def)
{
    g_bevel(x, y, w, 24, 0, P.face, P.light, P.dark);
    if (def) g_rect(x - 1, y - 1, w + 2, 26, P.text);
    g_text(x + (w - g_text_w(t, F_NORM, 1)) / 2, y + 4, t, F_NORM, P.text, 1);
    return 0;
}
static int in_rect(int mx, int my, int x, int y, int w, int h) { return mx >= x && mx < x + w && my >= y && my < y + h; }

/* wait for a click release so one tap is not seen twice */
static void wait_release(void) { int x, y; while (mouse_btn(&x, &y) & 3) plat_poll(); }

static int g_ask(const char *q)
{
    int w = g_text_w(q, F_NORM, 0) + 40, h = 100, x, y, mx, my, b, lastB = 0, k;
    if (w < 300) w = 300;
    if (w > gW - 20) w = gW - 20;
    x = (gW - w) / 2; y = (gH - h) / 2;
    draw_all();
    panel(x, y, w, h, APP_TITLE);
    g_text(x + 16, y + 34, q, F_NORM, P.text, 0);
    button(x + w / 2 - 110, y + 64, 100, "Yes", 0);
    button(x + w / 2 + 10, y + 64, 100, "No", 1);
    gfx_present();
    wait_release();
    for (;;) {
        k = modal_poll_key();
        if (k == 'y' || k == 'Y') { uiDirty = 1; return 1; }
        if (k == 'n' || k == 'N' || k == K_ESC || k == K_ENTER) { uiDirty = 1; return 0; }
        b = mouse_btn(&mx, &my);
        if (!(b & 1) && (lastB & 1)) {
            if (in_rect(mx, my, x + w / 2 - 110, y + 64, 100, 24)) { uiDirty = 1; return 1; }
            if (in_rect(mx, my, x + w / 2 + 10, y + 64, 100, 24)) { uiDirty = 1; return 0; }
        }
        lastB = b;
    }
}

static void g_message(const char *title, const char *const *lines)
{
    int n = 0, w = 320, i, h, x, y, mx, my, b, lastB = 0, k;
    while (lines[n]) { int l = g_text_w(lines[n], F_NORM, 0) + 32; if (l > w) w = l; n++; }
    if (w > gW - 20) w = gW - 20;
    h = 70 + n * 16;
    x = (gW - w) / 2; y = (gH - h) / 2;
    draw_all();
    panel(x, y, w, h, title);
    for (i = 0; i < n; i++) g_text(x + 16, y + 30 + i * 16, lines[i], F_NORM, P.text, 0);
    button(x + w / 2 - 50, y + h - 32, 100, "OK", 1);
    gfx_present();
    wait_release();
    for (;;) {
        k = modal_poll_key();
        if (k == K_ESC || k == K_ENTER || k == ' ') break;
        b = mouse_btn(&mx, &my);
        if (!(b & 1) && (lastB & 1) && in_rect(mx, my, x + w / 2 - 50, y + h - 32, 100, 24)) break;
        lastB = b;
    }
    uiDirty = 1;
}

/* popup menu at (x,y); returns index or -1 */
static int g_menu(int x, int y, const char *const *items, int n)
{
    int w = 0, i, h = n * 22 + 6, sel = 0, mx, my, b, lastB = 0, k, pmx, pmy;
    for (i = 0; i < n; i++) { int l = g_text_w(items[i], F_NORM, 0) + 24; if (l > w) w = l; }
    if (x + w > gW) x = gW - w - 2;
    if (y + h > gH) y = gH - h - 2;
    if (x < 0) x = 0;
    if (y < 0) y = 0;
    wait_release();
    mouse_btn(&pmx, &pmy);              /* a pointer resting on the menu does not pick an item: only a move does */
    for (;;) {
        g_bevel(x, y, w, h, 0, P.face, P.light, P.dark);
        for (i = 0; i < n; i++) {
            if (i == sel) g_fill(x + 3, y + 3 + i * 22, w - 6, 22, P.title);
            g_text(x + 12, y + 6 + i * 22, items[i], F_NORM, i == sel ? P.titleText : P.text, 0);
        }
        gfx_present_rect(x, y, w, h);
        for (;;) {
            k = modal_poll_key();
            b = mouse_btn(&mx, &my);
            if (k == K_ESC) { uiDirty = 1; return -1; }
            if (k == K_UP) { sel = sel > 0 ? sel - 1 : n - 1; break; }
            if (k == K_DOWN) { sel = (sel + 1) % n; break; }
            if (k == K_ENTER) { uiDirty = 1; return sel; }
            if (k >= '1' && k <= '9' && k - '1' < n) { uiDirty = 1; return k - '1'; }
            if (in_rect(mx, my, x, y + 3, w, n * 22)) {
                int s = (my - y - 3) / 22, moved = mx != pmx || my != pmy;
                pmx = mx; pmy = my;
                if (s != sel && (moved || (b & 1))) { sel = s; break; }
                if (!(b & 1) && (lastB & 1)) { uiDirty = 1; return sel; }
            } else if (!(b & 3) && (lastB & 3)) { uiDirty = 1; return -1; }
            lastB = b;
        }
        lastB = b;
    }
}

static int g_prompt(const char *title, const char *labelText, char *buf, int n)
{
    int w = 520, h = 120, x = (gW - w) / 2, y = (gH - h) / 2, len = (int)strlen(buf), k, mx, my, b, lastB = 0;
    wait_release();
    for (;;) {
        draw_all();
        panel(x, y, w, h, title);
        g_text(x + 16, y + 32, labelText, F_NORM, P.text, 0);
        g_bevel(x + 16, y + 52, w - 32, 22, 1, P.bg, P.light, P.dark);
        {
            int vis = (w - 44) / 8, off = len > vis ? len - vis : 0;
            clip_set(x + 18, y + 52, x + w - 18, y + 73);
            g_text(x + 20, y + 55, buf + off, F_NORM, P.listText, 0);
            g_vline(x + 20 + (len - off) * 8, y + 55, y + 70, P.listText);
            clip_all();
        }
        button(x + w - 236, y + 84, 100, "OK", 1);
        button(x + w - 126, y + 84, 100, "Cancel", 0);
        gfx_present();
        for (;;) {
            k = modal_poll_key();
            b = mouse_btn(&mx, &my);
            if (k) break;
            if (!(b & 1) && (lastB & 1)) {
                if (in_rect(mx, my, x + w - 236, y + 84, 100, 24)) { uiDirty = 1; return 1; }
                if (in_rect(mx, my, x + w - 126, y + 84, 100, 24)) { uiDirty = 1; return 0; }
            }
            lastB = b;
        }
        if (k == K_ENTER) { uiDirty = 1; return 1; }
        if (k == K_ESC) { uiDirty = 1; return 0; }
        if (k == K_BKSP && len > 0) buf[--len] = 0;
        else if (k >= 32 && k < 256 && len < n - 1) { buf[len++] = (char)k; buf[len] = 0; }
    }
}

static int g_form(const char *title, FIELD *f, int nf)
{
    int sel = 0, top = 0, w = 600, rowH = 20, rows, h, x, y, k, i, mx, my, b, lastB = 0, editing = 0, elen = 0;
    char edit[200];
    rows = (gH - 140) / rowH;
    if (rows > nf) rows = nf;
    h = rows * rowH + 96;
    x = (gW - w) / 2; y = (gH - h) / 2;
    while (sel < nf && f[sel].type == F_LABEL) sel++;
    wait_release();
    for (;;) {
        if (sel < top) top = sel;
        if (sel >= top + rows) top = sel - rows + 1;
        draw_all();
        panel(x, y, w, h, title);
        for (i = 0; i < rows && top + i < nf; i++) {
            FIELD *q = &f[top + i];
            int yy = y + 30 + i * rowH;
            char v[200];
            if (q->type == F_LABEL) { g_text(x + 12, yy + 2, q->label, F_NORM, P.title == RGB565(0, 0, 128) ? RGB565(0, 0, 128) : P.text, 1); continue; }
            g_text(x + 20, yy + 2, q->label, F_NORM, P.text, 0);
            if (editing && top + i == sel) { scopy(v, edit, sizeof v); }
            else field_text(q, v);
            g_bevel(x + 290, yy, w - 306, rowH - 2, 1, (top + i == sel) ? (editing ? P.bg : P.sel) : P.bg, P.light, P.dark);
            clip_set(x + 292, yy, x + w - 18, yy + rowH - 3);
            {
                int vis = (w - 316) / 8, off = (int)strlen(v) > vis ? (int)strlen(v) - vis : 0;
                g_text(x + 296, yy + 1, v + (editing && top + i == sel ? off : 0), F_NORM, P.listText, 0);
                if (editing && top + i == sel) g_vline(x + 296 + (elen - off) * 8, yy + 2, yy + 16, P.listText);
            }
            clip_all();
        }
        g_text(x + 12, y + h - 58, editing ? "Type, then Enter. Esc = undo." :
               "Click a value or press Enter to change it. Space toggles.", F_NORM, P.text, 0);
        button(x + w - 236, y + h - 34, 100, "Save", 1);
        button(x + w - 126, y + h - 34, 100, "Cancel", 0);
        gfx_present();
        for (;;) {
            k = modal_poll_key();
            b = mouse_btn(&mx, &my);
            if (k) break;
            if (!(b & 1) && (lastB & 1)) {
                lastB = b;
                if (in_rect(mx, my, x + w - 236, y + h - 34, 100, 24)) { if (editing) field_set_text(&f[sel], edit); uiDirty = 1; return 1; }
                if (in_rect(mx, my, x + w - 126, y + h - 34, 100, 24)) { uiDirty = 1; return 0; }
                if (in_rect(mx, my, x, y + 30, w, rows * rowH)) {
                    int r = top + (my - y - 30) / rowH;
                    if (r < nf && f[r].type != F_LABEL) {
                        if (editing) { field_set_text(&f[sel], edit); editing = 0; }
                        sel = r;
                        if (f[r].type == F_BOOL || f[r].type == F_CHOICE) field_cycle(&f[r], 1);
                        else if (mx >= x + 290) { field_text(&f[r], edit); elen = (int)strlen(edit); editing = 1; }
                    }
                    k = -1;
                    break;
                }
            }
            lastB = b;
        }
        if (k == -1) continue;
        if (editing) {
            if (k == K_ENTER || k == K_TAB || k == K_DOWN || k == K_UP) {
                field_set_text(&f[sel], edit); editing = 0;
                if (k == K_ENTER) continue;
            } else if (k == K_ESC) { editing = 0; continue; }
            else if (k == K_BKSP) { if (elen > 0) edit[--elen] = 0; continue; }
            else if (k >= 32 && k < 256 && elen < (int)sizeof edit - 1 && (f[sel].type != F_TEXT || elen < f[sel].n - 1)) { edit[elen++] = (char)k; edit[elen] = 0; continue; }
            else continue;
        }
        if (k == K_ESC) { uiDirty = 1; return 0; }
        if (k == K_F10) { uiDirty = 1; return 1; }
        if (k == K_UP || k == K_STAB) { do { sel = sel > 0 ? sel - 1 : nf - 1; } while (f[sel].type == F_LABEL); }
        else if (k == K_DOWN || k == K_TAB) { do { sel = (sel + 1) % nf; } while (f[sel].type == F_LABEL); }
        else if (k == ' ' || k == K_LEFT || k == K_RIGHT || k == K_ENTER) {
            if (f[sel].type == F_BOOL || f[sel].type == F_CHOICE) field_cycle(&f[sel], k == K_LEFT ? -1 : 1);
            else if (k == K_ENTER) { field_text(&f[sel], edit); elen = (int)strlen(edit); editing = 1; }
        }
    }
}

/* ------------------------------------------------------------------ */
/* actions                                                              */
/* ------------------------------------------------------------------ */
static void settings(void)
{
    CONFIG old = cfg;
    static FIELD f[MAXFIELDS];
    int n;
    formsText = 0;
    n = forms_settings(f);
    if (!g_form("Setup", f, n)) { cfg = old; return; }
    forms_settings_apply(&old);
}

static void radio_settings(void)
{
    CONFIG old = cfg;
    static FIELD f[MAXFIELDS];
    int n = forms_radio(f);
    if (!g_form("Packet radio", f, n)) { cfg = old; return; }
    forms_radio_apply(&old);
}

static void map_settings(void)
{
    CONFIG old = cfg;
    char oldUrl[200];
    static FIELD f[MAXFIELDS];
    int n;
    scopy(oldUrl, tileUrl, sizeof oldUrl);
    n = forms_map(f);
    if (!g_form("Map", f, n)) { cfg = old; scopy(tileUrl, oldUrl, sizeof tileUrl); return; }
    forms_map_apply(&old);
}

static void bulk_dialog(void)
{
    static FIELD f[8];
    static int z0, z1;
    double n, s, w, e;
    long cnt;
    char t[160];
    int nf = 0;
    if (bulk_running()) {
        long d, tot, fl;
        bulk_progress(&d, &tot, &fl);
        sprintf(t, "Downloading: %ld of %ld tiles (%ld failed). Stop it?", d, tot, fl);
        if (g_ask(t)) { bulk_cancel(); ui_notice("Download stopped."); }
        return;
    }
    s2w(MX, MY, &n, &w);
    s2w(MX + MW, MY + MH, &s, &e);
    if (!z0) { z0 = mapZoom; z1 = mapZoom + 2 > 16 ? 16 : mapZoom + 2; }
    f[nf].label = "Download the area on screen for offline use"; f[nf].type = F_LABEL; nf++;
    f[nf].label = "From zoom"; f[nf].type = F_INT; f[nf].p = &z0; nf++;
    f[nf].label = "To zoom (max 16)"; f[nf].type = F_INT; f[nf].p = &z1; nf++;
    f[nf].label = "Hydrography too"; f[nf].type = F_BOOL; f[nf].p = &cfg.hydro; nf++;
    if (!g_form("Download map area", f, nf)) return;
    if (z0 < 3) z0 = 3;
    if (z1 > 16) z1 = 16;
    if (z1 < z0) z1 = z0;
    cnt = bulk_count(n, s, w, e, z0, z1) * (cfg.hydro ? 2 : 1);
    sprintf(t, "%ld tiles, roughly %ld MB on disk. Start?", cnt, cnt * 25 / 1024 + 1);
    if (cfg.layer == 2) { ui_notice("Pick a base map first (F11, Map settings)."); return; }
    if (g_ask(t)) bulk_start(cfg.layer, cfg.hydro, n, s, w, e, z0, z1);
}

typedef struct { int *v; long n; } TLIST;
static void tl_add(int z, int x, int y, void *ctx)
{
    TLIST *t = (TLIST *)ctx;
    t->v[t->n * 3] = z; t->v[t->n * 3 + 1] = x; t->v[t->n * 3 + 2] = y;
    t->n++;
}

/* map tiles in a strip along the route being followed */
static void route_tiles_dialog(void)
{
    static const char *WID[] = { "0.3 mi / 0.5 km", "0.6 mi / 1 km", "1.2 mi / 2 km", "3 mi / 5 km", NULL };
    static const double WKM[] = { 0.5, 1.0, 2.0, 5.0 };
    static FIELD f[8];
    static int z0, z1;
    static char wsel[24];
    long cnt;
    char t[160];
    int nf = 0, i;
    double km;
    TLIST tl;
    if (!routeOn) { ui_notice("No route yet: get road directions or follow a route first."); return; }
    if (bulk_running()) { bulk_dialog(); return; }
    if (cfg.layer == 2 || cfg.tileMode == 2) { ui_notice("Pick a USGS map and a source other than Offline first (F11, Map settings)."); return; }
    if (!z0) { z0 = 10; z1 = 16; }
    if (!wsel[0]) strcpy(wsel, WID[1]);
    f[nf].label = "Download maps along the route for offline use"; f[nf].type = F_LABEL; nf++;
    f[nf].label = "From zoom"; f[nf].type = F_INT; f[nf].p = &z0; nf++;
    f[nf].label = "To zoom (max 16)"; f[nf].type = F_INT; f[nf].p = &z1; nf++;
    f[nf].label = "Either side of the route"; f[nf].type = F_CHOICE; f[nf].p = wsel; f[nf].n = sizeof wsel; f[nf].choices = WID; nf++;
    f[nf].label = "Hydrography too"; f[nf].type = F_BOOL; f[nf].p = &cfg.hydro; nf++;
    if (!g_form("Maps along the route", f, nf)) return;
    if (z0 < 3) z0 = 3;
    if (z1 > 16) z1 = 16;
    if (z1 < z0) z1 = z0;
    for (km = 1.0, i = 0; WID[i]; i++) if (!strcmp(wsel, WID[i])) km = WKM[i];
    cnt = route_tiles(rtAct.pts, rtAct.npts, km, z0, z1, 30000, NULL, NULL);
    if (cnt < 0) { ui_notice("More than 30,000 tiles: lower the top zoom or the width."); return; }
    sprintf(t, "%ld tiles, roughly %ld MB on disk. Start?", cnt * (cfg.hydro ? 2 : 1), cnt * (cfg.hydro ? 2 : 1) * 25 / 1024 + 1);
    if (!g_ask(t)) return;
    tl.n = 0;
    tl.v = (int *)malloc((size_t)(cnt + 1) * 3 * sizeof(int));
    if (!tl.v) { ui_notice("Not enough memory for that many tiles."); return; }
    route_tiles(rtAct.pts, rtAct.npts, km, z0, z1, 30000, tl_add, &tl);
    bulk_start_list(cfg.layer, cfg.hydro, tl.v, tl.n);
    ui_notice("Downloading maps along the route (F11 > Download this area shows progress).");
}

static void import_dialog(void)
{
    static char names[24][MAX_PATH];
    const char *items[26];
    int n = 0, pass, sel;
    char path[MAX_PATH + 16], msg[120];
    struct find_t ft;
    for (pass = 0; pass < 2 && n < 24; pass++) {
        static const char *pat[] = { "*.KML", "*.KMZ", "*.ZIP", "*.XML", "*.COT" };
        int p;
        for (p = 0; p < 5 && n < 24; p++) {
            char dir[MAX_PATH + 16];
            if (pass) path_join(dir, "MAPS\\"); else path_join(dir, "");
            sprintf(path, "%s%s", dir, pat[p]);
            if (_dos_findfirst(path, _A_NORMAL, &ft) == 0) {
                do { sprintf(names[n], "%s%s", pass ? "MAPS\\" : "", ft.name); items[n] = names[n]; n++; }
                while (n < 24 && _dos_findnext(&ft) == 0);
            }
        }
    }
    items[n] = "Type a path...";
    sel = g_menu(MX + 40, MY + 40, items, n + 1);
    if (sel < 0) return;
    if (sel == n) {
        path[0] = 0;
        if (!g_prompt("Import overlay", "KML, KMZ, data package (.ZIP) or CoT file:", path, MAX_PATH)) return;
    } else path_join(path, names[sel]);
    if (import_file(path, msg) < 0) { const char *L[3]; L[0] = "Could not import that file:"; L[1] = msg; L[2] = NULL; g_message("Import", L); }
    else ui_notice(msg);
}

/* F11 > Server channels: tick the TAK Server channels you want, like ATAK's Channels */
static void channels_dialog(void)
{
    static FIELD f[MAXFIELDS];
    static int on[MAXFIELDS];
    static const char *name[MAXFIELDS];
    char err[160];
    int i, k, n = 0, any = 0;
    if (!cfg.tcp || !cfg.tls || !cfg.certFile[0]) { ui_notice("Channels need a TLS connection to the TAK Server with your certificate (F2)."); return; }
    ui_notice("Asking the server for your channels...");
    draw_all(); gfx_present();
    if (!chan_fetch(err, sizeof err)) { char t[200]; sprintf(t, "Channels: %.170s", err); ui_notice(t); return; }
    for (i = 0; i < nchans && n < MAXFIELDS; i++) {
        int seen = 0;
        for (k = 0; k < i; k++) if (!strcmp(chans[k].name, chans[i].name)) seen = 1;
        if (seen) continue;
        name[n] = chans[i].name;
        on[n] = 0;
        for (k = i; k < nchans; k++) if (!strcmp(chans[k].name, chans[i].name) && chans[k].active) on[n] = 1;
        f[n].label = chans[i].name; f[n].type = F_BOOL; f[n].p = &on[n]; f[n].n = 0; f[n].choices = NULL;
        n++;
    }
    if (!n) { ui_notice("The server lists no channels for your certificate."); return; }
    if (!g_form("Server channels (Space toggles, F10 applies)", f, n)) return;
    for (i = 0; i < n; i++) any |= on[i];
    if (!any) { ui_notice("Leave at least one channel on. The server needs one to send you anything."); return; }
    for (i = 0; i < n; i++)
        for (k = 0; k < nchans; k++) if (!strcmp(chans[k].name, name[i])) chans[k].active = on[i];
    ui_notice("Changing channels...");
    draw_all(); gfx_present();
    if (chan_apply(err, sizeof err)) ui_notice("Server channels changed.");
    else { char t[200]; sprintf(t, "Channels: %.170s", err); ui_notice(t); chan_refresh_soon(); }
}

/* F11 > routing */
static void directions_list(void)
{
    static char buf[40][120];
    static const char *L[42];
    char d[24], tm[24];
    int i, n = 0;
    long m;
    if (!routeOn) { ui_notice("No route. Right-click the map: Road directions to here."); return; }
    fmt_dist(rtAct.totalM / 1000.0, cfg.miles, d);
    m = (long)(rtAct.totalS / 60 + 0.5);
    if (rtAct.kind == RT_ROAD) sprintf(tm, m >= 60 ? "%ld h %02ld min" : "%ld min", m >= 60 ? m / 60 : m, m % 60);
    sprintf(buf[n], rtAct.kind == RT_ROAD ? "To %.30s: %s, about %s (%s)" : "%.30s: %s, straight legs", rtAct.destName, d, rtAct.kind == RT_ROAD ? tm : "", rtAct.source);
    L[n] = buf[n]; n++;
    for (i = rtState.next > 0 ? rtState.next : 0; i < rtAct.nsteps && n < 40; i++) {
        fmt_dist(rtAct.steps[i].at / 1000.0, cfg.miles, d);
        sprintf(buf[n], "%9s  %.95s", d, rtAct.steps[i].text);
        L[n] = buf[n]; n++;
    }
    L[n] = NULL;
    g_message("Directions", L);
}

static void routing_settings(void)
{
    static const char *MODES[] = { "Automatic", "Online only", "Offline only", NULL };
    static FIELD f[6];
    static char mode[16];
    CONFIG old = cfg;
    int nf = 0;
    scopy(mode, MODES[cfg.routeMode], sizeof mode);
    f[nf].label = "Road directions"; f[nf].type = F_CHOICE; f[nf].p = mode; f[nf].n = sizeof mode; f[nf].choices = MODES; nf++;
    f[nf].label = "Routing server (OSRM)"; f[nf].type = F_TEXT; f[nf].p = cfg.routeServer; f[nf].n = sizeof cfg.routeServer; f[nf].choices = NULL; nf++;
    f[nf].label = "Map data server"; f[nf].type = F_TEXT; f[nf].p = cfg.mapDataServer; f[nf].n = sizeof cfg.mapDataServer; nf++;
    f[nf].label = "Routes I draw: driving"; f[nf].type = F_BOOL; f[nf].p = &cfg.routeDriving; nf++;
    if (!g_form("Routing (Automatic = online, offline without Internet)", f, nf)) { cfg = old; return; }
    cfg.routeMode = !stricmp(mode, MODES[1]) ? 1 : !stricmp(mode, MODES[2]) ? 2 : 0;
    if (!cfg.routeServer[0]) strcpy(cfg.routeServer, ROUTE_SERVER_DEFAULT);
    if (!cfg.mapDataServer[0]) strcpy(cfg.mapDataServer, MAPDATA_SERVER_DEFAULT);
    cfg_save();
    ui_notice("Routing settings saved.");
}

static void roads_download_dialog(void)
{
    static const char *WHAT[] = { "All roads on the screen", "Main roads of a region", NULL };
    static FIELD f[4];
    static char what[32], region[64];
    char msg[340];
    double s = 90, w = 180, n = -90, e = -180, la, lo;
    int nf = 0, k;
    if (!what[0]) strcpy(what, WHAT[0]);
    f[nf].label = "Download"; f[nf].type = F_CHOICE; f[nf].p = what; f[nf].n = sizeof what; f[nf].choices = WHAT; nf++;
    f[nf].label = "Region (state) name"; f[nf].type = F_TEXT; f[nf].p = region; f[nf].n = sizeof region; f[nf].choices = NULL; nf++;
    if (!g_form("Road data for offline directions (main roads = interstates, US/state highways)", f, nf)) return;
    for (k = 0; k < 4; k++) {                    /* corners of the map on the screen */
        s2w(k & 1 ? MX + MW : MX, k & 2 ? MY + MH : MY, &la, &lo);
        if (la < s) s = la; if (la > n) n = la;
        if (lo < w) w = lo; if (lo > e) e = lo;
    }
    if (!stricmp(what, WHAT[1])) {
        if (!region[0]) { ui_notice("Type the region name, e.g. Colorado."); return; }
        rt_download(1, region, 0, 0, 0, 0, msg, sizeof msg);
    } else {
        if (n - s > 0.3 || e - w > 0.38) { ui_notice("Too big for all roads (about 20 x 20 miles at most). Zoom in, or use main roads."); return; }
        rt_download(0, "", s, w, n, e, msg, sizeof msg);
    }
    chat_add(APP_TITLE, "", msg);
    ui_notice(msg);
}

static void map_menu(void)
{
    static const char *M[] = { "Map settings...", "Download this area for offline...", "Import overlay (KML/KMZ/package)...",
                               "Clear overlays", "Center on me", "Save screenshot (F12)", "Server channels...",
                               "Road directions to the selected contact", "Directions (turn list)", "Stop the route",
                               "Download road data...", "Routing settings...", "Names on the map: change",
                               "Download maps along the route..." };
    static const char *const LN[] = { "Names on the map: all", "Names on the map: auto (overlapping names hidden)", "Names on the map: off (selected contact only)" };
    int s = g_menu(MX + MW - 300, MY + 4, M, 14);
    double la, lo;
    const char *how;
    switch (s) {
    case 0: map_settings(); break;
    case 1: bulk_dialog(); break;
    case 2: import_dialog(); break;
    case 3: overlays_clear(); break;
    case 4: my_pos(&la, &lo, &how); map_center(la, lo); break;
    case 5: {
        char p[MAX_PATH + 16], m[80];
        path_join(p, "");
        sprintf(p + strlen(p), "SHOT%03d.BMP", ++shotSeq);
        draw_all();
        if (g_save_bmp(p)) { sprintf(m, "Screen saved to SHOT%03d.BMP", shotSeq); ui_notice(m); }
        break; }
    case 6: channels_dialog(); break;
    case 7: {
        int i = contact_find(selUid);
        if (i < 0) ui_notice("Select a contact or map item in the list first.");
        else rt_route_to(con[i].lat, con[i].lon, con[i].cs);
        break; }
    case 8: directions_list(); break;
    case 9: rt_stop(); break;
    case 10: roads_download_dialog(); break;
    case 11: routing_settings(); break;
    case 12: cfg.mapLabels = (cfg.mapLabels + 1) % 3; cfg_save(); ui_notice(LN[cfg.mapLabels]); break;
    case 13: route_tiles_dialog(); break;
    }
    uiDirty = 1;
}

static void shot(void)
{
    char p[MAX_PATH + 16], m[80];
    path_join(p, "");
    sprintf(p + strlen(p), "SHOT%03d.BMP", ++shotSeq);
    draw_all();
    if (g_save_bmp(p)) { sprintf(m, "Screen saved to SHOT%03d.BMP", shotSeq); ui_notice(m); }
}

static void finish_drawing(void)
{
    static FIELD f[8];
    static char name[64], color[16];
    static int fill, fence, seq;
    int nf = 0, mode = drawMode, i;
    unsigned long col = SHCOLV[0];
    if (((mode == 1 || mode == 5) && drawN < 2) || (mode == 2 && drawN < 3) || ((mode == 3 || mode == 4) && drawN < 2)) {
        ui_notice("Not enough points - keep tapping, or Esc to cancel.");
        return;
    }
    sprintf(name, "%s %d", mode == 1 ? "Line" : mode == 2 ? "Area" : mode == 3 ? "Box" : mode == 5 ? "Route" : "Circle", ++seq);
    if (!color[0]) strcpy(color, "Red");
    fence = 0;
    f[nf].label = "Name"; f[nf].type = F_TEXT; f[nf].p = name; f[nf].n = sizeof name; nf++;
    f[nf].label = "Color"; f[nf].type = F_CHOICE; f[nf].p = color; f[nf].n = sizeof color; f[nf].choices = SHCOLN; nf++;
    if (mode != 1 && mode != 5) {
        f[nf].label = "Filled"; f[nf].type = F_BOOL; f[nf].p = &fill; nf++;
        f[nf].label = "Geofence alerts"; f[nf].type = F_BOOL; f[nf].p = &fence; nf++;
    }
    if (!g_form("Send drawing", f, nf)) { seq--; return; }
    for (i = 0; SHCOLN[i]; i++) if (!stricmp(SHCOLN[i], color)) col = SHCOLV[i];
    shapes_finish(mode, drawPts, drawN, name, col, fill, fence);
    drawMode = 0;
    if (mode == 5 && g_ask("Route sent. Follow it now?")) rt_follow_points(drawPts, drawN, name);
    drawN = 0;
}

static void draw_menu(void)
{
    static const char *M[] = { "Line", "Area (polygon)", "Box", "Circle", "Route (tap waypoints)" };
    int s;
    if (drawMode) { finish_drawing(); return; }
    s = g_menu(TBW + 4, tb_y(8), M, 5);
    if (s < 0) return;
    drawMode = s + 1; drawN = 0;
    measureState = 0; placeType = NULL;
}

static void mark_menu(void)
{
    static const char *M[] = { "Hostile", "Friendly", "Neutral", "Unknown", "Waypoint", "At my position: waypoint", "Delete my selected marker" };
    static const char *T[] = { "a-h-G", "a-f-G", "a-n-G", "a-u-G", "b-m-p-w" };
    int s;
    if (placeType) { placeType = NULL; return; }
    s = g_menu(TBW + 4, tb_y(9), M, 7);
    if (s < 0) return;
    if (s < 5) { placeType = T[s]; drawMode = 0; measureState = 0; ui_notice("Tap the map to place the marker."); }
    else if (s == 5) { double la, lo; const char *how; my_pos(&la, &lo, &how); drop_marker(la, lo, "b-m-p-w", NULL); }
    else {
        int i = contact_find(selUid);
        if (i >= 0 && con[i].own) { if (g_ask("Delete this marker for everyone?")) delete_own_marker(selUid); }
        else ui_notice("Select one of your own markers first.");
    }
}

static void goto_dialog(void)
{
    static char s[80];
    double la, lo;
    if (!g_prompt("Go to", "MGRS grid (13S DD 15508 42880) or lat, lon:", s, sizeof s)) return;
    if (!parse_coord(s, &la, &lo)) { ui_notice("Could not read that grid or coordinate."); return; }
    cfg.follow = 0;
    map_center(la, lo);
    if (g_ask("Drop a waypoint there and navigate to it?")) {
        drop_marker(la, lo, "b-m-p-w", NULL);
        nav_set(la, lo, s, ncon > 0 ? con[ncon - 1].uid : NULL);
    }
}

static void alert_menu(void)
{
    static const char *M[] = { "911 Alert", "In Contact", "Ring The Bell", "Cancel my alert", "Acknowledge alerts", "Clear alert list" };
    int s = g_menu(TBW + 4, tb_y(11) - 100, M, 6);
    switch (s) {
    case 0: if (g_ask("Send a 911 Alert to everyone with your position?")) alert_start("911 Alert", "b-a-o-tbl"); break;
    case 1: if (g_ask("Send In Contact to everyone?")) alert_start("In Contact", "b-a-o-opn"); break;
    case 2: if (g_ask("Send Ring The Bell to everyone?")) alert_start("Ring The Bell", "b-a-o-pan"); break;
    case 3: alert_cancel(); break;
    case 4: alertsAcked = 1; break;
    case 5: nalerts = 0; alertsAcked = 1; break;
    }
}

static void help(void)
{
    static const char *L[] = {
        "Drag the map to pan; + / - or PgUp / PgDn zoom; Home = center on you.",
        "Right-click (or hold a finger on the map) for markers, navigation, R&B.",
        "Click a contact to select it; click it again to center the map.",
        "The tabs (or Tab) switch the list: Contacts (TAK users) or Map items.",
        "Type a message and press Enter. F3 picks who it goes to.",
        "F2 setup, F7 packet radio, F11 map source / offline download / KML.",
        "Road directions: right-click the map; F11 has directions, road data, routing.",
        "F9 alerts. F12 saves a screenshot (SHOTnnn.BMP).",
        "",
        "Load your packet driver first (or a SLIP driver on a COM port).",
        "WATTCP.CFG sets the IP address; my_ip=dhcp by default.",
        NULL };
    char mode[80];
    const char *L2[16];
    int i;
    for (i = 0; L[i]; i++) L2[i] = L[i];
    sprintf(mode, "Screen: %s", gfx_mode_text());
    L2[i++] = "";
    L2[i++] = mode;
    L2[i] = NULL;
    g_message(APP_TITLE " " APP_VER " - TAK for DOS", L2);
}

static void context_menu(int sx, int sy)
{
    static const char *M[] = { "Drop hostile here", "Drop friendly here", "Drop neutral here", "Drop unknown here", "Drop waypoint here",
                               "Navigate here (straight line)", "Range & bearing from here", "Center here", "Delete this marker",
                               "Delete this drawing", "Geofence on/off", "Road directions to here", "Follow this route", "Stop the route" };
    static const char *T[] = { "a-h-G", "a-f-G", "a-n-G", "a-u-G", "b-m-p-w" };
    const char *items[14];
    int map[14], n = 0, s, i, best = -1, bestShape = -1;
    double la, lo, bd = 18 * 18;
    s2w(sx, sy, &la, &lo);
    for (i = 0; i < ncon; i++) {
        double x, y, d;
        w2s(con[i].lat, con[i].lon, &x, &y);
        d = (x - sx) * (x - sx) + (y - sy) * (y - sy);
        if (d < bd) { bd = d; best = i; }
    }
    for (i = 0; i < nshapes; i++) {
        double x, y;
        if (shapes[i].kind == SH_CIRCLE) w2s(shapes[i].clat, shapes[i].clon, &x, &y);
        else if (shapes[i].npts) w2s(shapes[i].pts[0], shapes[i].pts[1], &x, &y);
        else continue;
        if ((x - sx) * (x - sx) + (y - sy) * (y - sy) < 30 * 30) { bestShape = i; break; }
    }
    for (i = 0; i < 5; i++) { items[n] = M[i]; map[n++] = i; }
    items[n] = M[11]; map[n++] = 11;
    for (i = 5; i < 8; i++) { items[n] = M[i]; map[n++] = i; }
    if (bestShape >= 0 && shapes[bestShape].kind == SH_LINE && shapes[bestShape].npts >= 2) { items[n] = M[12]; map[n++] = 12; }
    if (routeOn) { items[n] = M[13]; map[n++] = 13; }
    if (best >= 0 && con[best].own) { items[n] = M[8]; map[n++] = 8; }
    if (bestShape >= 0 && shapes[bestShape].own) { items[n] = M[9]; map[n++] = 9; }
    if (bestShape >= 0 && shapes[bestShape].kind != SH_LINE) { items[n] = M[10]; map[n++] = 10; }
    s = g_menu(sx, sy, items, n);
    if (s < 0) return;
    s = map[s];
    if (s < 5) drop_marker(la, lo, T[s], NULL);
    else if (s == 5) {
        if (best >= 0) nav_set(con[best].lat, con[best].lon, con[best].cs, con[best].uid);
        else nav_set(la, lo, "point", NULL);
    } else if (s == 6) { measA[0] = la; measA[1] = lo; measureState = 2; }
    else if (s == 7) { cfg.follow = 0; map_center(la, lo); }
    else if (s == 8 && g_ask("Delete this marker for everyone?")) delete_own_marker(con[best].uid);
    else if (s == 9 && g_ask("Delete this drawing for everyone?")) shape_delete_own(shapes[bestShape].uid);
    else if (s == 10) shape_toggle_fence(shapes[bestShape].uid);
    else if (s == 11) {
        if (best >= 0) rt_route_to(con[best].lat, con[best].lon, con[best].cs);
        else { char mg[40]; to_mgrs(la, lo, mg); rt_route_to(la, lo, mg); }
    }
    else if (s == 12) rt_follow_points(shapes[bestShape].pts, shapes[bestShape].npts, shapes[bestShape].name[0] ? shapes[bestShape].name : "Route");
    else if (s == 13) rt_stop();
    uiDirty = 1;
}

static void toolbar_click(int i)
{
    switch (i) {
    case 0: map_zoom(1); break;
    case 1: map_zoom(-1); break;
    case 2: cfg.follow = !cfg.follow; break;
    case 3: cfg.trackUp = !cfg.trackUp; if (!cfg.trackUp) rotDeg = 0; break;
    case 4: cfg.night = !cfg.night; break;
    case 5: cfg.rings = !cfg.rings; break;
    case 6: measureState = measureState ? 0 : 1; drawMode = 0; placeType = NULL; if (measureState) ui_notice("R&B: tap the start point."); break;
    case 7: cfg.trails = !cfg.trails; break;
    case 8: draw_menu(); break;
    case 9: mark_menu(); break;
    case 10: goto_dialog(); break;
    case 11: if (emergencyOn) { if (g_ask("Cancel your alert?")) alert_cancel(); } else alert_menu(); break;
    }
    uiDirty = 1;
}

static void list_tab(int tab);
static void map_tap(int sx, int sy)
{
    double la, lo;
    int i, best = -1;
    double bd = 16 * 16;
    s2w(sx, sy, &la, &lo);
    if (placeType) { drop_marker(la, lo, placeType, NULL); placeType = NULL; return; }
    if (drawMode) {
        if (drawN < MAXSP) { drawPts[drawN * 2] = la; drawPts[drawN * 2 + 1] = lo; drawN++; }
        if ((drawMode == 3 || drawMode == 4) && drawN == 2) finish_drawing();
        return;
    }
    if (measureState == 1) { measA[0] = la; measA[1] = lo; measureState = 2; ui_notice("R&B: tap the end point."); return; }
    if (measureState == 2) { measB[0] = la; measB[1] = lo; measureState = 3; return; }
    for (i = 0; i < ncon; i++) {
        double x, y, d;
        w2s(con[i].lat, con[i].lon, &x, &y);
        d = (x - sx) * (x - sx) + (y - sy) * (y - sy);
        if (d < bd) { bd = d; best = i; }
    }
    if (best >= 0) { scopy(selUid, con[best].uid, sizeof selUid); list_tab(contact_is_user(&con[best]) ? 0 : 1); }
    else selUid[0] = 0;
}

static void list_tab(int tab)
{
    if (tab == cfg.listTab) return;
    cfg.listTab = tab;
    listTop = 0;
    cfg_save();
}

static void list_tap(int my)
{
    int r = (my - MY - LTABH - 20) / 17 + listTop;
    if (r < 0 || r >= nsort) return;
    if (!strcmp(selUid, con[sortIdx[r]].uid)) { cfg.follow = 0; map_center(con[sortIdx[r]].lat, con[sortIdx[r]].lon); }
    else scopy(selUid, con[sortIdx[r]].uid, sizeof selUid);
}

static void chatto_cycle(void)
{
    int i = contact_find(selUid);
    if (chatTo >= 0 || i < 0 || !contact_is_user(&con[i])) chatTo = -1;
    else chatTo = i;
}

static void do_send(void)
{
    if (!inLen) return;
    if (chatTo >= ncon) chatTo = -1;
    send_chat(input, chatTo);
    inLen = 0; input[0] = 0; chatScroll = 0;
}

static int handle_key(int k)
{
    double la, lo;
    const char *how;
    switch (k) {
    case K_F1: help(); break;
    case K_F2: settings(); break;
    case K_F3: chatto_cycle(); break;
    case K_F4: mark_menu(); break;
    case K_F5: goto_dialog(); break;
    case K_F6: cfg.night = !cfg.night; break;
    case K_F7: radio_settings(); break;
    case K_F8: {
        int i = contact_find(selUid);
        if (navOn) nav_clear(); else if (i >= 0) nav_set(con[i].lat, con[i].lon, con[i].cs, con[i].uid);
        else ui_notice("Select a contact first.");
        break; }
    case K_F9: alert_menu(); break;
    case K_F10: if (g_ask("Quit " APP_TITLE "?")) return 1; break;
    case K_F11: map_menu(); break;
    case K_TAB: if (LW) { list_tab(!cfg.listTab); uiDirty = 1; } break;
    case K_F12: shot(); break;
    case K_PGUP: map_zoom(1); break;
    case K_PGDN: map_zoom(-1); break;
    case K_HOME: my_pos(&la, &lo, &how); map_center(la, lo); break;
    case K_LEFT: cfg.follow = 0; mapCx -= MW / 4; tiles_clear_queue(); break;
    case K_RIGHT: cfg.follow = 0; mapCx += MW / 4; tiles_clear_queue(); break;
    case K_UP: cfg.follow = 0; mapCy -= MH / 4; tiles_clear_queue(); break;
    case K_DOWN: cfg.follow = 0; mapCy += MH / 4; tiles_clear_queue(); break;
    case 0x8D00: chatScroll++; break;                 /* Ctrl+Up */
    case 0x9100: if (chatScroll > 0) chatScroll--; break;   /* Ctrl+Down */
    case K_ESC:
        if (drawMode) { drawMode = 0; drawN = 0; }
        else if (placeType) placeType = NULL;
        else if (measureState) measureState = 0;
        else { inLen = 0; input[0] = 0; }
        break;
    case K_ENTER: if (drawMode) finish_drawing(); else do_send(); break;
    case K_BKSP: if (inLen > 0) input[--inLen] = 0; break;
    default:
        if ((k == '+' || k == '-') && inLen == 0) { map_zoom(k == '+' ? 1 : -1); break; }
        if (k >= 32 && k < 256 && inLen < (int)sizeof input - 1) { input[inLen++] = (char)k; input[inLen] = 0; }
    }
    uiDirty = 1;
    return 0;
}

/* ------------------------------------------------------------------ */
/* mouse / touch                                                        */
/* ------------------------------------------------------------------ */
static int downX, downY, downOn, dragging, longFired;
static DWORD downAt;
static double dragCx, dragCy;

static int mouse_step(void)
{
    static int lastB;
    int mx, my, b;
    mouse_get(&mx, &my, &b);
    if (mx != curMX || my != curMY) {
        curMX = mx; curMY = my;
        if (measureState == 2 || drawMode) uiDirty = 1;
    }
    g_cursor(mx, my, 1);
    if ((b & 1) && !(lastB & 1)) {                        /* press */
        downX = mx; downY = my; downOn = 1; dragging = 0; longFired = 0; downAt = ms_now();
        dragCx = mapCx; dragCy = mapCy;
    }
    if ((b & 1) && downOn && in_rect(downX, downY, MX, MY, MW, MH)) {
        int dx = mx - downX, dy = my - downY;
        if (!dragging && (dx * dx + dy * dy > 36) && !drawMode && !placeType && measureState != 1 && measureState != 2) { dragging = 1; cfg.follow = 0; }
        if (dragging) {
            double ux = dx, uy = dy;
            if (rotDeg != 0) { ux = dx * rc - dy * rs; uy = dx * rs + dy * rc; }
            mapCx = dragCx - ux; mapCy = dragCy - uy;
            uiDirty = 1;
        } else if (!longFired && ms_now() - downAt > 800UL) {   /* touch: hold for the menu */
            longFired = 1;
            context_menu(downX, downY);
            downOn = 0;
        }
    }
    if (!(b & 1) && (lastB & 1) && downOn) {              /* release = tap */
        downOn = 0;
        if (dragging) { dragging = 0; tiles_clear_queue(); }
        else if (!longFired) {
            if (in_rect(mx, my, 0, TOPH, TBW, gH - TOPH - STH)) {
                int i;
                for (i = 0; i < NTB; i++) if (my >= tb_y(i) && my < tb_y(i) + tb_h()) { toolbar_click(i); break; }
            } else if (my < TOPH) {
                static const int keys[] = { K_F1, K_F2, K_F3, K_F4, K_F5, K_F6, K_F7, K_F8, K_F9, K_F10, K_F11 };
                static const int len[] = { 5, 6, 7, 5, 5, 6, 6, 4, 6, 6, 5 };
                int i, x = 2;
                for (i = 0; i < 11; i++) {
                    int w = (len[i] + (i >= 9 ? 1 : 0)) * 8 + 6;
                    if (mx >= x && mx < x + w) { lastB = b; return handle_key(keys[i]); }
                    x += w;
                }
            } else if (in_rect(mx, my, MX, MY, MW, MH)) map_tap(mx, my);
            else if (LW && in_rect(mx, my, LX, MY, LW, LTABH)) list_tab(mx >= LX + LW / 2);
            else if (LW && in_rect(mx, my, LX, MY + LTABH + 18, LW, MH - LTABH - 18)) list_tap(my);
            else if (CH && in_rect(mx, my, TBW + 2, CY + CH - 23, 136, 22)) chatto_cycle();
            else if (CH && in_rect(mx, my, gW - 68, CY + CH - 23, 66, 22)) do_send();
            uiDirty = 1;
        }
    }
    if ((b & 2) && !(lastB & 2) && in_rect(mx, my, MX, MY, MW, MH)) {
        lastB = b;
        if (drawMode) finish_drawing(); else context_menu(mx, my);
        uiDirty = 1;
    }
    lastB = b;
    return 0;
}

/* ------------------------------------------------------------------ */
int gfx_run(void)
{
    double la, lo;
    const char *how;
    if (!gfx_open()) return 0;
    ini_gets("TileURL", "", tileUrl, sizeof tileUrl);
    mapZoom = cfg.zoom < 3 ? 13 : cfg.zoom > 18 ? 18 : cfg.zoom;
    if (cfg.follow) { my_pos(&la, &lo, &how); map_center(la, lo); }
    else map_center(cfg.cLat, cfg.cLon);
    mouse_init(gW - 1, gH - 1);
    if (netMsg[0]) ui_notice(netMsg);
    draw_all();
    present();
    for (;;) {
        int k, quit = 0;
        while ((k = key_get()) != 0) if ((quit = handle_key(k)) != 0) break;
        if (quit || mouse_step()) break;
        net_poll();
        core_poll();
        rt_tick();
        plat_poll();
        if (tiles_poll()) uiDirty = 1;
        if ((uiDirty && ms_now() - lastDraw > 60UL) || ms_now() - lastDraw > 1000UL ||
            (nalerts && ms_now() - lastDraw > 400UL)) {
            draw_all();
            present();
        }
        if (uiShotAt && (long)ms_now() >= uiShotAt) { shot(); uiShotAt = 0; }
        if (uiRouteAt && (long)ms_now() >= uiRouteAt) { uiRouteAt = 0; rt_route_to(uiRouteLat, uiRouteLon, "test point"); }
        if (uiQuitAt && (long)ms_now() >= uiQuitAt) break;
    }
    map_get_center(&cfg.cLat, &cfg.cLon);
    cfg.zoom = mapZoom;
    gfx_close();
    return 1;
}
