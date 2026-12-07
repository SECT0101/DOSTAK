/* DOS TAK - text-mode screen (80x25 or 80x50): the 16-bit interface, and the 32-bit fallback
   when no VESA graphics mode is available. Works on MDA, CGA, EGA and VGA. */
#include "core.h"
#include "ui.h"
#include "forms.h"
#include <dos.h>
#include <i86.h>
#include <conio.h>

#ifdef DOSTAK32
#define VRAM_COLOR ((unsigned short *)0xB8000UL)
#define VRAM_MONO  ((unsigned short *)0xB0000UL)
typedef unsigned short *VPTR;
#define INTV(n, r) int386((n), (r), (r))
#define RAX(r) (r).w.ax
#define RBX(r) (r).w.bx
#define RCX(r) (r).w.cx
#define RDX(r) (r).w.dx
#else
#define VRAM_COLOR ((unsigned short __far *)MK_FP(0xB800, 0))
#define VRAM_MONO  ((unsigned short __far *)MK_FP(0xB000, 0))
typedef unsigned short __far *VPTR;
#define INTV(n, r) int86((n), (r), (r))
#define RAX(r) (r).x.ax
#define RBX(r) (r).x.bx
#define RCX(r) (r).x.cx
#define RDX(r) (r).x.dx
#endif

static VPTR vram;
static int W = 80, H = 25, mono, oldMode, mouseOn, quitAsk;
#define dirty uiDirty
static unsigned short scr[80 * 50];
static int selRow, listTop, chatScroll, chatTo = -1;
static char input[200];
static int inLen;
static DWORD lastDraw;
#define notice uiNoticeText
#define noticeAt uiNoticeAt
static int sortIdx[MAXC], nsort, tabCnt[2];

/* colors: day / night */
enum { C_TITLE, C_HDR, C_TEXT, C_DIM, C_SEL, C_ALERT, C_KEY, C_KEYTXT, C_INPUT, C_GOOD, C_BAD, C_STALE, C_FORM, C_FORMSEL, C_N };
static const unsigned char DAY[C_N]   = { 0x1F, 0x70, 0x07, 0x08, 0x30, 0x4F, 0x70, 0x07, 0x0F, 0x0A, 0x0C, 0x08, 0x1F, 0x3F };
static const unsigned char NIGHT[C_N] = { 0x4C, 0x04, 0x04, 0x04, 0x40, 0x4C, 0x40, 0x04, 0x0C, 0x0C, 0x04, 0x04, 0x04, 0x4C };
static const unsigned char MONO[C_N]  = { 0x70, 0x70, 0x07, 0x07, 0x70, 0x70, 0x70, 0x07, 0x0F, 0x0F, 0x07, 0x07, 0x07, 0x70 };
static unsigned char A(int c) { return mono ? MONO[c] : cfg.night ? NIGHT[c] : DAY[c]; }


/* ---------------- drawing into the off-screen buffer ---------------- */
static void put(int x, int y, int ch, int attr)
{
    if (x < 0 || y < 0 || x >= W || y >= H) return;
    scr[y * W + x] = (unsigned short)((attr << 8) | (unsigned char)ch);
}
static void fill(int y, int attr) { int x; for (x = 0; x < W; x++) put(x, y, ' ', attr); }
static int  str(int x, int y, const char *s, int attr, int maxw)
{
    int i = 0;
    for (; *s && (maxw < 0 || i < maxw); s++, i++) put(x + i, y, *s, attr);
    return i;
}
static void strr(int xr, int y, const char *s, int attr) { str(xr - (int)strlen(s) + 1, y, s, attr, -1); }

static void flush(void)
{
    int i, n = W * H;
    for (i = 0; i < n; i++) vram[i] = scr[i];
}

static void cursor(int on)
{
    union REGS r;
    memset(&r, 0, sizeof r);
    RAX(r) = 0x0100;
    RCX(r) = on ? (mono ? 0x0B0C : 0x0607) : 0x2000;
    INTV(0x10, &r);
}
static void cursor_at(int x, int y)
{
    union REGS r;
    memset(&r, 0, sizeof r);
    RAX(r) = 0x0200; RBX(r) = 0; RDX(r) = (unsigned short)((y << 8) | x);
    INTV(0x10, &r);
}

/* ---------------- contacts sorted by range ---------------- */
static double rngOf[MAXC];
static int cmp_rng(const void *a, const void *b)
{
    double x = rngOf[*(const int *)a], y = rngOf[*(const int *)b];
    return x < y ? -1 : x > y;
}
static void sort_contacts(void)
{
    double la, lo, km, br;
    const char *how;
    int i;
    my_pos(&la, &lo, &how);
    nsort = 0;
    tabCnt[0] = tabCnt[1] = 0;
    for (i = 0; i < ncon; i++) {
        int tab = contact_is_user(&con[i]) ? 0 : 1;
        tabCnt[tab]++;
        if (tab != cfg.listTab) continue;
        dist_brg(la, lo, con[i].lat, con[i].lon, &km, &br);
        rngOf[i] = km;
        sortIdx[nsort++] = i;
    }
    qsort(sortIdx, nsort, sizeof(int), cmp_rng);
}
static int selected_contact(void) { return (selRow >= 0 && selRow < nsort) ? sortIdx[selRow] : -1; }

/* ---------------- main screen ---------------- */
static int LIST_Y, LIST_H, CHAT_Y, CHAT_H;

static void layout(void)
{
    LIST_Y = 2;
    LIST_H = (H - 6) / 2;
    CHAT_Y = LIST_Y + LIST_H + 1;
    CHAT_H = H - 3 - CHAT_Y;
}

static void draw_main(void)
{
    char t[160], mg[40], d1[32];
    double la, lo, km, br;
    const char *how;
    int i, y, x;
    my_pos(&la, &lo, &how);
    sort_contacts();
    if (selRow >= nsort) selRow = nsort - 1;
    if (selRow < 0 && nsort > 0) selRow = 0;

    /* title */
    fill(0, A(C_TITLE));
    to_mgrs(la, lo, mg);
    sprintf(t, " %s %s  %.20s  %s", APP_TITLE, APP_VER, cfg.callsign, mg);
    str(0, 0, t, A(C_TITLE), W);
    x = W - 30;
    {
        int y0, mo, dd, h, mi, s;
        plat_local(&y0, &mo, &dd, &h, &mi, &s);
        sprintf(t, "%s %s %s %s %02d:%02d ",
                !cfg.mesh ? "    " : meshOk ? "MESH" : "mesh",
                !cfg.tcp ? "   " : streamState == 2 ? "SRV" : streamState == 1 ? "..." : "srv",
                !cfg.radioOn ? "   " : radioOk ? "RAD" : "rad",
                !cfg.gps ? "   " : gps_fresh() ? "GPS" : "gps", h, mi);
        strr(W - 1, 0, t, A(C_TITLE));
    }
    (void)x;

    /* contact list: the columns chosen in F2 (Contact list columns) */
    fill(1, A(C_HDR));
    {
        static const signed char CW[LC_COUNT] = { 0, 11, 9, 4, 5, 7, 4, 18, 5, 14 };   /* 0 = callsign, flexible */
        int fl[LC_COUNT], nf = list_cols(1, fl), cx[LC_COUNT], cw[LC_COUNT], fixed = 0, csw, k, xx = 1;
        for (k = 0; k < nf; k++) if (fl[k] != LC_CS) fixed += CW[fl[k]] + 1;
        csw = W - 2 - fixed;
        if (csw > 23) csw = 23;
        if (csw < 10) csw = 10;
        for (k = 0; k < nf; k++) {
            cw[k] = fl[k] == LC_CS ? csw : CW[fl[k]];
            if (fl[k] == LC_TYPE && xx + cw[k] < W) cw[k] = W - 1 - xx;      /* type takes what is left */
            cx[k] = xx;
            xx += cw[k] + 1;
        }
        for (k = 0; k < nf; k++) {
            if (cx[k] >= W) continue;
            if (fl[k] == LC_CS) {
                sprintf(t, cfg.listTab ? "Contacts %d [ITEMS %d]" : "[CONTACTS %d] Items %d", tabCnt[0], tabCnt[1]);
                str(cx[k] - 1, 1, t, A(C_HDR), cw[k] + 1);
            } else if (fl[k] == LC_RANGE || fl[k] == LC_SPEED) strr(cx[k] + cw[k] - 1, 1, LC_NAME[fl[k]], A(C_HDR));
            else str(cx[k], 1, LC_NAME[fl[k]], A(C_HDR), cw[k]);
        }
        if (selRow < listTop) listTop = selRow;
        if (selRow >= listTop + LIST_H) listTop = selRow - LIST_H + 1;
        if (listTop < 0) listTop = 0;
        for (y = 0; y < LIST_H; y++) {
            int r = listTop + y, ci, at;
            fill(LIST_Y + y, A(C_TEXT));
            if (r >= nsort) continue;
            ci = sortIdx[r];
            at = (r == selRow) ? A(C_SEL) : ((long)(ms_now() - con[ci].stale) > 0 ? A(C_STALE) : A(C_TEXT));
            fill(LIST_Y + y, at);
            for (k = 0; k < nf; k++) {
                if (cx[k] >= W) continue;
                list_col_text(fl[k], &con[ci], la, lo, t, sizeof t);
                if (fl[k] == LC_RANGE || fl[k] == LC_SPEED) strr(cx[k] + cw[k] - 1, LIST_Y + y, t, at);
                else str(cx[k], LIST_Y + y, t, at, cx[k] + cw[k] > W ? W - cx[k] : cw[k]);
            }
        }
    }

    /* separator: alerts, navigation or help */
    y = LIST_Y + LIST_H;
    if (nalerts > 0) {
        ALERT *a = &alerts[nalerts - 1];
        int blink = !alertsAcked && ((ms_now() / 500) & 1);
        dist_brg(la, lo, a->lat, a->lon, &km, &br);
        fmt_dist(km, cfg.miles, d1);
        fill(y, blink ? A(C_TEXT) : A(C_ALERT));
        sprintf(t, " !! %.30s from %.24s  %s %03.0f%s   (F9: alerts)", a->kind, a->from, d1, br, nalerts > 1 ? "  +more" : "");
        str(0, y, t, blink ? A(C_TEXT) : A(C_ALERT), W);
    } else if (navOn) {
        double hdg, spd;
        dist_brg(la, lo, navLat, navLon, &km, &br);
        fmt_dist(km, cfg.miles, d1);
        fill(y, A(C_HDR));
        if (gps_heading(&hdg, &spd)) {
            double rel = br - hdg;
            while (rel > 180) rel -= 360;
            while (rel < -180) rel += 360;
            sprintf(t, " NAV to %.24s: %s at %03.0f %s - turn %s %.0f deg   (F8: stop)", navName, d1, br, compass8(br),
                    rel < 0 ? "LEFT" : "RIGHT", fabs(rel));
        } else sprintf(t, " NAV to %.24s: %s at %03.0f %s   (F8: stop)", navName, d1, br, compass8(br));
        str(0, y, t, A(C_HDR), W);
    } else {
        fill(y, A(C_HDR));
        sprintf(t, " Chat%s%s ", chatTo >= 0 && chatTo < ncon ? " to " : " - All Chat Rooms",
                chatTo >= 0 && chatTo < ncon ? con[chatTo].cs : "");
        str(0, y, t, A(C_HDR), W);
    }

    /* chat */
    for (i = 0; i < CHAT_H; i++) {
        int line = chatN - CHAT_H - chatScroll + i;
        fill(CHAT_Y + i, A(C_TEXT));
        if (line >= 0 && line < chatN) {
            const char *s = chat_line(line);
            int at = (strstr(s, "!! ALERT") || strstr(s, "GEOFENCE")) ? A(C_BAD) : A(C_TEXT);
            str(0, CHAT_Y + i, s, at, W);
        }
    }

    /* input */
    y = H - 3;
    fill(y, A(C_INPUT));
    sprintf(t, "%.16s> ", chatTo >= 0 && chatTo < ncon ? con[chatTo].cs : "All");
    x = str(0, y, t, A(C_INPUT), -1);
    {
        int vis = W - x - 1, off = inLen > vis ? inLen - vis : 0;
        str(x, y, input + off, A(C_INPUT), vis);
        cursor_at(x + inLen - off, y);
    }

    /* notice / status line */
    fill(H - 2, A(C_DIM));
    if (notice[0] && ms_now() - noticeAt < 8000UL) str(1, H - 2, notice, A(C_GOOD), W - 2);
    else {
        char rs[80];
        radio_status(rs);
        sprintf(t, "%s%s%s %s %s", netOk ? "IP " : "No network", netOk ? myIp : "",
                cfg.tcp ? (streamState == 2 ? "  Server: up" : streamState == 1 ? "  Server: connecting" : "  Server: ") : "",
                cfg.tcp && streamState == 0 ? streamErr : "", rs);
        str(1, H - 2, t, A(C_DIM), W - 2);
    }

    /* keys */
    fill(H - 1, A(C_KEYTXT));
    {
        static const char *K[] = { "1", "Help", "2", "Setup", "3", "ChatTo", "4", "Mark", "5", "GoTo",
                                   "6", "Night", "7", "Radio", "8", "Nav", "9", "Alert", "10", "Quit" };
        x = 0;
        for (i = 0; i < 10; i++) {
            x += str(x, H - 1, K[i * 2], A(C_KEYTXT), -1);
            x += str(x, H - 1, K[i * 2 + 1], A(C_KEY), -1);
            x++;
        }
    }
    flush();
}

/* ---------------- small modal helpers ---------------- */
static void box(int x0, int y0, int w, int h, const char *title)
{
    int x, y;
    for (y = y0; y < y0 + h; y++) for (x = x0; x < x0 + w; x++) put(x, y, ' ', A(C_FORM));
    for (x = x0; x < x0 + w; x++) { put(x, y0, 0xCD, A(C_FORM)); put(x, y0 + h - 1, 0xCD, A(C_FORM)); }
    for (y = y0; y < y0 + h; y++) { put(x0, y, 0xBA, A(C_FORM)); put(x0 + w - 1, y, 0xBA, A(C_FORM)); }
    put(x0, y0, 0xC9, A(C_FORM)); put(x0 + w - 1, y0, 0xBB, A(C_FORM));
    put(x0, y0 + h - 1, 0xC8, A(C_FORM)); put(x0 + w - 1, y0 + h - 1, 0xBC, A(C_FORM));
    if (title) { char t[80]; sprintf(t, " %s ", title); str(x0 + 2, y0, t, A(C_FORM), w - 4); }
}

static int wait_key(void)
{
    int k;
    while ((k = key_get()) == 0) { net_poll(); core_poll(); plat_poll(); }
    return k;
}

static int ask_yes(const char *q)
{
    int w = (int)strlen(q) + 6, k;
    if (w < 30) w = 30;
    if (w > W - 2) w = W - 2;
    box((W - w) / 2, H / 2 - 2, w, 5, APP_TITLE);
    str((W - w) / 2 + 2, H / 2 - 1, q, A(C_FORM), w - 4);
    str((W - w) / 2 + 2, H / 2, "Y = yes, any other key = no", A(C_FORM), w - 4);
    flush();
    k = wait_key();
    dirty = 1;
    return k == 'y' || k == 'Y';
}

static void message(const char *title, const char *const *lines)
{
    int n = 0, w = 40, i;
    while (lines[n]) { int l = (int)strlen(lines[n]) + 4; if (l > w) w = l; n++; }
    if (w > W - 2) w = W - 2;
    if (n > H - 4) n = H - 4;
    box((W - w) / 2, (H - n - 3) / 2, w, n + 3, title);
    for (i = 0; i < n; i++) str((W - w) / 2 + 2, (H - n - 3) / 2 + 1 + i, lines[i], A(C_FORM), w - 4);
    str((W - w) / 2 + 2, (H - n - 3) / 2 + n + 1, "Press a key", A(C_FORM), w - 4);
    flush();
    wait_key();
    dirty = 1;
}

/* single-line text prompt; returns 1 on Enter */
static int prompt(const char *title, const char *label, char *buf, int n)
{
    int len = (int)strlen(buf), k, w = 60;
    for (;;) {
        box((W - w) / 2, H / 2 - 2, w, 5, title);
        str((W - w) / 2 + 2, H / 2 - 1, label, A(C_FORM), w - 4);
        {
            int x = (W - w) / 2 + 2, y = H / 2, i;
            for (i = 0; i < w - 4; i++) put(x + i, y, ' ', A(C_FORMSEL));
            str(x, y, buf + (len > w - 6 ? len - (w - 6) : 0), A(C_FORMSEL), w - 5);
            cursor_at(x + (len > w - 6 ? w - 6 : len), y);
        }
        flush();
        k = wait_key();
        if (k == K_ENTER) { dirty = 1; return 1; }
        if (k == K_ESC) { dirty = 1; return 0; }
        if (k == K_BKSP && len > 0) buf[--len] = 0;
        else if (k >= 32 && k < 256 && len < n - 1) { buf[len++] = (char)k; buf[len] = 0; }
    }
}

/* ---------------- settings forms (fields in forms.c) ---------------- */
static int form(const char *title, FIELD *f, int nf)
{
    int sel = 0, k, i, top = 0, rows = H - 6, w = 72;
    char edit[160];
    int editing = 0, elen = 0;
    while (f[sel].type == F_LABEL) sel++;
    for (;;) {
        int x0 = (W - w) / 2, y0 = 1;
        box(x0, y0, w, H - 2, title);
        if (sel < top) top = sel;
        if (sel >= top + rows) top = sel - rows + 1;
        for (i = 0; i < rows && top + i < nf; i++) {
            FIELD *q = &f[top + i];
            char v[80];
            int at = (top + i == sel) ? A(C_FORMSEL) : A(C_FORM);
            if (q->type == F_LABEL) { str(x0 + 2, y0 + 1 + i, q->label, A(C_FORM), w - 4); continue; }
            str(x0 + 2, y0 + 1 + i, q->label, A(C_FORM), 26);
            if (editing && top + i == sel) {
                int j;
                for (j = 0; j < w - 32; j++) put(x0 + 29 + j, y0 + 1 + i, ' ', A(C_INPUT));
                str(x0 + 29, y0 + 1 + i, edit + (elen > w - 34 ? elen - (w - 34) : 0), A(C_INPUT), w - 33);
                cursor_at(x0 + 29 + (elen > w - 34 ? w - 34 : elen), y0 + 1 + i);
            } else {
                int j;
                field_text(q, v);
                for (j = 0; j < w - 32; j++) put(x0 + 29 + j, y0 + 1 + i, ' ', at);
                str(x0 + 29, y0 + 1 + i, v, at, w - 33);
            }
        }
        str(x0 + 2, y0 + H - 3, editing ? "Type, then Enter. Esc = undo." :
            "Up/Down move. Enter edits, Space toggles. F10 = save, Esc = cancel.", A(C_FORM), w - 4);
        flush();
        k = wait_key();
        if (editing) {
            FIELD *q = &f[sel];
            if (k == K_ENTER) { field_set_text(q, edit); editing = 0; } else if (k == K_ESC) editing = 0;
            else if (k == K_BKSP && elen > 0) edit[--elen] = 0;
            else if (k >= 32 && k < 256 && elen < (int)sizeof edit - 1 && (q->type != F_TEXT || elen < q->n - 1)) { edit[elen++] = (char)k; edit[elen] = 0; }
            continue;
        }
        if (k == K_ESC) { dirty = 1; return 0; }
        if (k == K_F10) { dirty = 1; return 1; }
        if (k == K_UP || k == K_STAB) { do { sel = sel > 0 ? sel - 1 : nf - 1; } while (f[sel].type == F_LABEL); }
        else if (k == K_DOWN || k == K_TAB) { do { sel = (sel + 1) % nf; } while (f[sel].type == F_LABEL); }
        else if (k == ' ' || k == K_ENTER || k == K_LEFT || k == K_RIGHT) {
            FIELD *q = &f[sel];
            if (q->type == F_BOOL || q->type == F_CHOICE) field_cycle(q, k == K_LEFT ? -1 : 1);
            else if (k == K_ENTER) {
                field_text(q, edit);
                elen = (int)strlen(edit);
                editing = 1;
            }
        }
    }
}

static void settings(void)
{
    CONFIG old = cfg;
    static FIELD f[MAXFIELDS];
    int n;
    formsText = 1;
    n = forms_settings(f);
    if (!form("Setup", f, n)) { cfg = old; return; }
    forms_settings_apply(&old);
}

static void radio_settings(void)
{
    CONFIG old = cfg;
    static FIELD f[MAXFIELDS];
    int n = forms_radio(f);
    if (!form("Radio", f, n)) { cfg = old; return; }
    forms_radio_apply(&old);
}

static void mark_menu(void)
{
    static const char *L[] = { "Drop a marker at your position:", "", "  H  Hostile", "  F  Friendly", "  N  Neutral",
                               "  U  Unknown", "  W  Waypoint", "  D  Delete the selected marker (yours)", NULL };
    int k, ci = selected_contact();
    double la, lo;
    const char *how, *type = NULL;
    char name[48] = "";
    message("Mark", L);
    k = wait_key();
    my_pos(&la, &lo, &how);
    switch (k) {
    case 'h': case 'H': type = "a-h-G"; break;
    case 'f': case 'F': type = "a-f-G"; break;
    case 'n': case 'N': type = "a-n-G"; break;
    case 'u': case 'U': type = "a-u-G"; break;
    case 'w': case 'W': type = "b-m-p-w"; break;
    case 'd': case 'D':
        if (ci >= 0 && con[ci].own && ask_yes("Delete this marker for everyone?")) delete_own_marker(con[ci].uid);
        else if (ci >= 0 && !con[ci].own) ui_notice("Only your own markers can be deleted.");
        return;
    default: return;
    }
    if (!prompt("Mark", "Name (Enter = automatic):", name, sizeof name)) return;
    drop_marker(la, lo, type, name[0] ? name : NULL);
}

static void goto_menu(void)
{
    char s[80] = "";
    double la, lo;
    if (!prompt("Go to", "MGRS grid (13S DD 15508 42880) or lat, lon:", s, sizeof s)) return;
    if (!parse_coord(s, &la, &lo)) { ui_notice("Could not read that grid or coordinate."); return; }
    if (ask_yes("Drop a waypoint there and navigate to it?")) {
        drop_marker(la, lo, "b-m-p-w", NULL);
        nav_set(la, lo, s, ncon > 0 ? con[ncon - 1].uid : NULL);
    } else nav_set(la, lo, s, NULL);
}

static void alert_menu(void)
{
    static const char *L[] = { "  1  911 Alert", "  2  In Contact", "  3  Ring The Bell", "  C  Cancel my alert",
                               "  A  Acknowledge incoming alerts", "  X  Clear the alert list", NULL };
    int k;
    message("Alerts", L);
    k = wait_key();
    if (k == '1' && ask_yes("Send a 911 Alert to everyone with your position?")) alert_start("911 Alert", "b-a-o-tbl");
    else if (k == '2' && ask_yes("Send In Contact to everyone?")) alert_start("In Contact", "b-a-o-opn");
    else if (k == '3' && ask_yes("Send Ring The Bell to everyone?")) alert_start("Ring The Bell", "b-a-o-pan");
    else if (k == 'c' || k == 'C') alert_cancel();
    else if (k == 'a' || k == 'A') alertsAcked = 1;
    else if (k == 'x' || k == 'X') { nalerts = 0; alertsAcked = 1; }
    dirty = 1;
}

static void help(void)
{
    static const char *L[] = {
        "Type a message and press Enter to send it.",
        "Up/Down pick a contact; F3 chats with it (F3 again = everyone).",
        "Tab switches the list between Contacts (TAK users) and Map items.",
        "PgUp/PgDn scroll the chat. F8 navigates to the selected contact.",
        "F4 drops a marker at your position. F5 goes to a grid or lat/lon.",
        "F9 sends or cancels an alert. F6 switches night colors.",
        "F2 = setup (callsign, mesh, server, GPS). F7 = packet radio.",
        "",
        "Network: load your packet driver first (or a SLIP packet driver",
        "on a COM port). WATTCP.CFG sets the IP; my_ip=dhcp by default.",
        "Settings are in " APP_NAME ".INI next to the program.",
        NULL };
    message(APP_TITLE " " APP_VER " help", L);
}

/* ---------------- input ---------------- */
static int key_bar_hit(int mx)
{
    static const int edges[] = { 0, 6, 14, 23, 30, 37, 45, 53, 59, 66, 74 };
    int i;
    for (i = 0; i < 10; i++) if (mx >= edges[i] && mx < edges[i + 1]) return i + 1;
    return 0;
}

static int handle_key(int k)
{
    switch (k) {
    case K_F1: help(); break;
    case K_TAB: cfg.listTab = !cfg.listTab; selRow = 0; listTop = 0; cfg_save(); dirty = 1; break;
    case K_F2: settings(); break;
    case K_F3: {
        int ci = selected_contact();
        if (chatTo >= 0 || ci < 0 || !contact_is_user(&con[ci])) chatTo = -1;
        else chatTo = ci;
        break; }
    case K_F4: mark_menu(); break;
    case K_F5: goto_menu(); break;
    case K_F6: cfg.night = !cfg.night; cfg_save(); break;
    case K_F7: radio_settings(); break;
    case K_F8: {
        int ci = selected_contact();
        if (navOn) nav_clear();
        else if (ci >= 0) nav_set(con[ci].lat, con[ci].lon, con[ci].cs, con[ci].uid);
        break; }
    case K_F9: alert_menu(); break;
    case K_F10: if (ask_yes("Quit " APP_TITLE "?")) return 1; break;
    case K_F12: ui_save_text_shot(scr, W, H); ui_notice("Screen saved to SCREEN.TXT"); break;
    case K_UP: if (selRow > 0) selRow--; break;
    case K_DOWN: if (selRow < nsort - 1) selRow++; break;
    case K_PGUP: chatScroll += CHAT_H - 1; if (chatScroll > chatN - CHAT_H) chatScroll = chatN - CHAT_H; if (chatScroll < 0) chatScroll = 0; break;
    case K_PGDN: chatScroll -= CHAT_H - 1; if (chatScroll < 0) chatScroll = 0; break;
    case K_ENTER:
        if (inLen > 0) {
            if (chatTo >= ncon) chatTo = -1;
            send_chat(input, chatTo);
            inLen = 0; input[0] = 0; chatScroll = 0;
        }
        break;
    case K_ESC: inLen = 0; input[0] = 0; break;
    case K_BKSP: if (inLen > 0) input[--inLen] = 0; break;
    default:
        if (k >= 32 && k < 256 && inLen < (int)sizeof input - 1) { input[inLen++] = (char)k; input[inLen] = 0; }
    }
    dirty = 1;
    return 0;
}

static int mouse_step(void)
{
    static int lastB;
    int mx, my, b;
    if (!mouseOn) return 0;
    mouse_get(&mx, &my, &b);
    mx /= 8; my /= 8;
    if ((b & 1) && !(lastB & 1)) {
        if (my == H - 1) {
            int f = key_bar_hit(mx);
            lastB = b;
            if (f) return handle_key(f == 10 ? K_F10 : (0x3A + f) << 8);
        } else if (my >= LIST_Y && my < LIST_Y + LIST_H && listTop + my - LIST_Y < nsort) {
            selRow = listTop + my - LIST_Y;
            dirty = 1;
        }
    }
    lastB = b;
    return 0;
}

/* ---------------- entry ---------------- */
int uitext_run(int rows50)
{
    union REGS r;
    unsigned char mode;
#ifdef DOSTAK32
    mode = *(volatile unsigned char *)0x449UL;
#else
    mode = *(volatile unsigned char __far *)MK_FP(0x40, 0x49);
#endif
    oldMode = mode;
    mono = (mode == 7);
    vram = mono ? VRAM_MONO : VRAM_COLOR;
    memset(&r, 0, sizeof r);
    RAX(r) = mono ? 0x0007 : 0x0003;
    INTV(0x10, &r);
    H = 25;
    if (rows50 && !mono) {                     /* VGA 8x8 font: 50 rows (43 on EGA) */
        memset(&r, 0, sizeof r);
        RAX(r) = 0x1112; RBX(r) = 0;
        INTV(0x10, &r);
#ifdef DOSTAK32
        H = *(volatile unsigned char *)0x484UL + 1;
#else
        H = *(volatile unsigned char __far *)MK_FP(0x40, 0x84) + 1;
#endif
        if (H != 43 && H != 50) H = 25;
    }
    layout();
    mouseOn = mouse_init(W * 8 - 1, H * 8 - 1);
    cursor(1);
    if (netMsg[0]) ui_notice(netMsg);
    for (;;) {
        int k, quit = 0;
        while ((k = key_get()) != 0) if ((quit = handle_key(k)) != 0) break;
        if (quit || mouse_step()) break;
        net_poll();
        core_poll();
        plat_poll();
        if (dirty || ms_now() - lastDraw > 1000UL || (nalerts && !alertsAcked && ms_now() - lastDraw > 500UL)) {
            draw_main();
            dirty = 0;
            lastDraw = ms_now();
        }
        if (uiShotAt && (long)ms_now() >= uiShotAt) { draw_main(); ui_save_text_shot(scr, W, H); uiShotAt = 0; }
        if (uiQuitAt && (long)ms_now() >= uiQuitAt) break;
    }
    (void)quitAsk;
    memset(&r, 0, sizeof r);
    RAX(r) = (unsigned short)oldMode;
    INTV(0x10, &r);
    return 0;
}
