/* DOS TAK - DOS platform layer (Open Watcom, 16-bit large model or 32-bit flat) */
#include "dosplat.h"
#include <dos.h>
#include <conio.h>
#include <bios.h>
#include <i86.h>
#include <time.h>
#include <direct.h>
#include <io.h>
#include <stdarg.h>

char exeDir[MAX_PATH];
long plat_tzoff;

#ifdef DOSTAK32
#define BIOS_TICKS (*(volatile unsigned long *)0x46CUL)
#define INTR(n, r) int386((n), (r), (r))
#define AX(r) (r).w.ax
#define BX(r) (r).w.bx
#define CX(r) (r).w.cx
#define DX(r) (r).w.dx
#else
#define BIOS_TICKS (*(volatile unsigned long __far *)MK_FP(0x40, 0x6C))
#define INTR(n, r) int86((n), (r), (r))
#define AX(r) (r).x.ax
#define BX(r) (r).x.bx
#define CX(r) (r).x.cx
#define DX(r) (r).x.dx
#endif

/* ------------------------------------------------------------------ */
/* time                                                                 */
/* ------------------------------------------------------------------ */
static unsigned long tickBase, lastTicks, dayAdd;
static DWORD lastMs;

/* latch PIT counter 0; *pending = timer IRQ waiting (counter wrapped, BIOS tick not counted yet) */
static unsigned pit_count2(int *pending)
{
    unsigned lo, hi;
    outp(0x43, 0x00);
    lo = inp(0x40);
    hi = inp(0x40);
    outp(0x20, 0x0A);                 /* PIC: read IRR */
    *pending = inp(0x20) & 1;
    return (hi << 8) | lo;
}

static unsigned pit_count(void)
{
    int p;
    unsigned c;
    _disable();
    c = pit_count2(&p);
    _enable();
    return c;
}

DWORD ms_now(void)
{
    unsigned long t;
    unsigned c;
    int pending;
    DWORD ms;
    _disable();
    t = BIOS_TICKS;
    c = pit_count2(&pending);
    _enable();
    if (pending && c > 32768u) t++;                     /* wrapped just now: count the tick ourselves */
    if (t < lastTicks && lastTicks - t > 0x100000UL) dayAdd += 0x1800B0UL;   /* midnight */
    lastTicks = t;
    ms = (DWORD)(((double)(t + dayAdd - tickBase) * 65536.0 + (double)(65536UL - c)) / 1193.182);
    if ((long)(ms - lastMs) < 0 && lastMs - ms < 200) ms = lastMs;   /* never step backwards */
    lastMs = ms;
    return ms;
}

void plat_delay(int ms)
{
    DWORD e = ms_now() + (DWORD)ms;
    while ((long)(e - ms_now()) > 0) plat_poll();
}

long plat_utc(void) { return (long)time(NULL) - plat_tzoff; }

void plat_local(int *y, int *mo, int *d, int *h, int *mi, int *s)
{
    time_t t = time(NULL);
    struct tm *tm = gmtime(&t);          /* TZ=UTC0: the DOS clock as-is = local time */
    *y = tm->tm_year + 1900; *mo = tm->tm_mon + 1; *d = tm->tm_mday;
    *h = tm->tm_hour; *mi = tm->tm_min; *s = tm->tm_sec;
}

void plat_set_utc(long utc)
{
    time_t t = (time_t)(utc + plat_tzoff);
    struct tm *tm = gmtime(&t);
    struct dosdate_t dd;
    struct dostime_t dt;
    dd.year = (unsigned short)(tm->tm_year + 1900);
    dd.month = (unsigned char)(tm->tm_mon + 1);
    dd.day = (unsigned char)tm->tm_mday;
    dt.hour = (unsigned char)tm->tm_hour;
    dt.minute = (unsigned char)tm->tm_min;
    dt.second = (unsigned char)tm->tm_sec;
    dt.hsecond = 0;
    _dos_setdate(&dd);
    _dos_settime(&dt);
}

void plat_entropy(void *out32)
{
    unsigned char *o = (unsigned char *)out32;
    unsigned long acc = 0x9E3779B9UL ^ (unsigned long)time(NULL);
    int i, k;
    for (i = 0; i < 32; i++) {
        for (k = 0; k < 7 + (i & 3); k++) {
            unsigned c = pit_count();
            acc = (acc << 5) ^ (acc >> 27) ^ c ^ BIOS_TICKS;
        }
        o[i] = (unsigned char)(acc ^ (acc >> 8) ^ (acc >> 16));
    }
}

/* ------------------------------------------------------------------ */
/* paths                                                                */
/* ------------------------------------------------------------------ */
void path_join(char *out, const char *name) { sprintf(out, "%s%s", exeDir, name); }
void plat_mkdir(const char *path) { mkdir(path); }
int  plat_exists(const char *path) { return access(path, 0) == 0; }

/* ------------------------------------------------------------------ */
/* INI                                                                  */
/* ------------------------------------------------------------------ */
#ifdef DOSTAK32
#define INIMAX 160
#else
#define INIMAX 110
#endif
static struct { char k[24]; char *v; } ini[INIMAX];
static int nini;
static char iniFile[MAX_PATH];

static int ini_find(const char *k)
{
    int i;
    for (i = 0; i < nini; i++) if (!stricmp(ini[i].k, k)) return i;
    return -1;
}

void ini_load(const char *path)
{
    FILE *f;
    char line[400];
    scopy(iniFile, path, sizeof iniFile);
    f = fopen(path, "r");
    if (!f) return;
    while (fgets(line, sizeof line, f)) {
        char *e = strchr(line, '='), *p;
        if (!e || line[0] == '[' || line[0] == ';') continue;
        *e = 0;
        p = e + 1 + strlen(e + 1);
        while (p > e + 1 && (p[-1] == '\n' || p[-1] == '\r')) *--p = 0;
        ini_puts(line, e + 1);
    }
    fclose(f);
}

int ini_save(void)
{
    FILE *f = fopen(iniFile, "w");
    int i;
    if (!f) return 0;
    fprintf(f, "[" APP_NAME "]\n");
    for (i = 0; i < nini; i++) fprintf(f, "%s=%s\n", ini[i].k, ini[i].v ? ini[i].v : "");
    fclose(f);
    return 1;
}

void ini_gets(const char *k, const char *def, char *out, int n)
{
    int i = ini_find(k);
    scopy(out, (i >= 0 && ini[i].v) ? ini[i].v : def, n);
}
int ini_geti(const char *k, int def)
{
    int i = ini_find(k);
    return (i >= 0 && ini[i].v && ini[i].v[0]) ? atoi(ini[i].v) : def;
}
double ini_getd(const char *k, double def)
{
    int i = ini_find(k);
    return (i >= 0 && ini[i].v && ini[i].v[0]) ? atof(ini[i].v) : def;
}
void ini_puts(const char *k, const char *v)
{
    int i = ini_find(k);
    char *nv;
    if (!v) v = "";
    if (i < 0) {
        if (nini >= INIMAX) return;
        i = nini++;
        scopy(ini[i].k, k, sizeof ini[i].k);
        ini[i].v = NULL;
    }
    nv = (char *)malloc(strlen(v) + 1);
    if (!nv) return;
    strcpy(nv, v);
    free(ini[i].v);
    ini[i].v = nv;
}
void ini_puti(const char *k, int v) { char b[20]; sprintf(b, "%d", v); ini_puts(k, b); }
void ini_putd(const char *k, double v) { char b[40]; sprintf(b, "%.7f", v); ini_puts(k, b); }

/* ------------------------------------------------------------------ */
/* serial: 8250/16550, IRQ driven receive, polled transmit              */
/* ------------------------------------------------------------------ */
#ifdef DOSTAK32
#define RXSZ 4096
#else
#define RXSZ 2048
#endif
typedef struct {
    int open, base, irq;
    volatile unsigned head, tail;
    volatile long overrun;
    unsigned char rx[RXSZ];
} SERPORT;
static SERPORT sp[2];
static void (__interrupt __far *oldVec[8])(void);
static int irqUse[8], irqMaskWas[8];

static void ser_service(int irq)
{
    int i;
    for (i = 0; i < 2; i++) {
        SERPORT *p = &sp[i];
        int guard = 0;
        if (!p->open || p->irq != irq) continue;
        for (;;) {
            unsigned iir = inp(p->base + 2);
            if ((iir & 1) || ++guard > 64) break;
            switch (iir & 6) {
            case 4:                                     /* received data */
                while (inp(p->base + 5) & 1) {
                    unsigned char c = (unsigned char)inp(p->base);
                    unsigned nh = (p->head + 1) & (RXSZ - 1);
                    if (nh != p->tail) { p->rx[p->head] = c; p->head = nh; }
                    else p->overrun++;
                }
                break;
            case 6: inp(p->base + 5); break;            /* line status */
            case 2: break;                              /* transmitter empty: unused */
            default: inp(p->base + 6); break;           /* modem status */
            }
        }
    }
}

static void __interrupt __far isr3(void) { ser_service(3); outp(0x20, 0x20); }
static void __interrupt __far isr4(void) { ser_service(4); outp(0x20, 0x20); }
void isr_end(void) {}

#ifdef DOSTAK32
static void dpmi_lock(void *p, unsigned long len)
{
    union REGS r;
    unsigned long base = 0, lin;
    unsigned short ds;
    struct SREGS s;
    segread(&s);
    ds = s.ds;
    memset(&r, 0, sizeof r);
    r.w.ax = 0x0006; r.w.bx = ds;
    int386(0x31, &r, &r);
    if (!r.w.cflag) base = ((unsigned long)r.w.cx << 16) | r.w.dx;
    lin = base + (unsigned long)p;
    memset(&r, 0, sizeof r);
    r.w.ax = 0x0600;
    r.w.bx = (unsigned short)(lin >> 16); r.w.cx = (unsigned short)(lin & 0xFFFF);
    r.w.si = (unsigned short)(len >> 16); r.w.di = (unsigned short)(len & 0xFFFF);
    int386(0x31, &r, &r);
}
#endif

int ser_open(int idx, const char *name, long baud)
{
    static const int bases[4] = { 0x3F8, 0x2F8, 0x3E8, 0x2E8 }, irqs[4] = { 4, 3, 4, 3 };
    SERPORT *p;
    int n, div;
    if (idx < 0 || idx > 1) return 0;
    ser_close(idx);
    if (!name || strnicmp(name, "COM", 3)) return 0;
    n = atoi(name + 3);
    if (n < 1 || n > 4) return 0;
    p = &sp[idx];
    p->base = bases[n - 1];
    p->irq = irqs[n - 1];
    /* is there a UART? (scratch register test) */
    outp(p->base + 7, 0x5A);
    if (inp(p->base + 7) != 0x5A) { outp(p->base + 7, 0xA5); if (inp(p->base + 7) != 0xA5) return 0; }
    if (baud < 300) baud = 300;
    div = (int)(115200L / baud);
    _disable();
    outp(p->base + 1, 0);                       /* no interrupts while configuring */
    outp(p->base + 3, 0x80);                    /* DLAB */
    outp(p->base + 0, div & 0xFF);
    outp(p->base + 1, (div >> 8) & 0xFF);
    outp(p->base + 3, 0x03);                    /* 8N1 */
    outp(p->base + 2, 0xC7);                    /* FIFO on, cleared, 14-byte trigger */
    p->head = p->tail = 0;
    p->overrun = 0;
    p->open = 1;
    if (irqUse[p->irq]++ == 0) {
        int vec = 8 + p->irq;
#ifdef DOSTAK32
        static int locked;
        if (!locked) { dpmi_lock(sp, sizeof sp); dpmi_lock((void *)ser_service, (unsigned long)((char *)isr_end - (char *)ser_service) + 64); locked = 1; }
#endif
        oldVec[p->irq] = _dos_getvect(vec);
        _dos_setvect(vec, p->irq == 3 ? isr3 : isr4);
        irqMaskWas[p->irq] = inp(0x21) & (1 << p->irq);
        outp(0x21, inp(0x21) & ~(1 << p->irq));
    }
    inp(p->base); inp(p->base + 5); inp(p->base + 6); inp(p->base + 2);
    outp(p->base + 4, 0x0B);                    /* DTR, RTS, OUT2 (IRQ gate) */
    outp(p->base + 1, 0x01);                    /* receive interrupts */
    _enable();
    return 1;
}

void ser_close(int idx)
{
    SERPORT *p;
    if (idx < 0 || idx > 1) return;
    p = &sp[idx];
    if (!p->open) return;
    _disable();
    outp(p->base + 1, 0);
    outp(p->base + 4, 0);
    p->open = 0;
    if (--irqUse[p->irq] == 0) {
        outp(0x21, (inp(0x21) & ~(1 << p->irq)) | irqMaskWas[p->irq]);
        _dos_setvect(8 + p->irq, oldVec[p->irq]);
    }
    _enable();
}

int ser_isopen(int idx) { return idx >= 0 && idx < 2 && sp[idx].open; }
long ser_overruns(int idx) { return (idx >= 0 && idx < 2) ? sp[idx].overrun : 0; }

int ser_read(int idx, unsigned char *b, int n)
{
    SERPORT *p;
    int k = 0;
    if (!ser_isopen(idx)) return 0;
    p = &sp[idx];
    while (k < n && p->tail != p->head) {
        b[k++] = p->rx[p->tail];
        p->tail = (p->tail + 1) & (RXSZ - 1);
    }
    return k;
}

int ser_write(int idx, const unsigned char *b, int n)
{
    SERPORT *p;
    int i;
    if (!ser_isopen(idx)) return -1;
    p = &sp[idx];
    for (i = 0; i < n; i++) {
        DWORD t0 = ms_now();
        while (!(inp(p->base + 5) & 0x20)) if (ms_now() - t0 > 200) return i;
        outp(p->base, b[i]);
    }
    return n;
}

/* ------------------------------------------------------------------ */
/* keyboard                                                             */
/* ------------------------------------------------------------------ */
int key_get(void)
{
    unsigned k, a;
    if (!_bios_keybrd(_NKEYBRD_READY)) return 0;
    k = _bios_keybrd(_NKEYBRD_READ);
    a = k & 0xFF;
    if (a == 0 || a == 0xE0) return (int)(k & 0xFF00);
    return (int)a;
}
int key_shift(void) { return _bios_keybrd(_NKEYBRD_SHIFTSTATUS); }

/* ------------------------------------------------------------------ */
/* mouse (INT 33h; touchscreens appear as a mouse)                      */
/* ------------------------------------------------------------------ */
static int haveMouse;

int mouse_init(int maxx, int maxy)
{
    union REGS r;
    memset(&r, 0, sizeof r);
    AX(r) = 0;
    INTR(0x33, &r);
    haveMouse = (AX(r) == 0xFFFF);
    if (!haveMouse) return 0;
    memset(&r, 0, sizeof r); AX(r) = 7; CX(r) = 0; DX(r) = (unsigned short)maxx; INTR(0x33, &r);
    memset(&r, 0, sizeof r); AX(r) = 8; CX(r) = 0; DX(r) = (unsigned short)maxy; INTR(0x33, &r);
    return 1;
}

void mouse_get(int *x, int *y, int *buttons)
{
    union REGS r;
    if (!haveMouse) { *x = *y = -1; *buttons = 0; return; }
    memset(&r, 0, sizeof r);
    AX(r) = 3;
    INTR(0x33, &r);
    *x = (short)CX(r); *y = (short)DX(r); *buttons = BX(r) & 7;
}

void mouse_show(int on)
{
    union REGS r;
    if (!haveMouse) return;
    memset(&r, 0, sizeof r);
    AX(r) = on ? 1 : 2;
    INTR(0x33, &r);
}

/* ------------------------------------------------------------------ */
/* PC speaker                                                           */
/* ------------------------------------------------------------------ */
static DWORD sndEnd;
static int sndOn;
static const short *pat;
static int patPos;

/* patterns: (Hz, ms) pairs, Hz 0 = rest, -1 ends */
static const short PAT_CLICK[] = { 1800, 8, -1 };
static const short PAT_CHAT[]  = { 1200, 60, 0, 40, 1600, 80, -1 };
static const short PAT_NEW[]   = { 900, 70, -1 };
static const short PAT_ALERT[] = { 1500, 180, 0, 60, 1000, 180, 0, 60, 1500, 180, 0, 60, 1000, 180, -1 };
static const short PAT_FENCE[] = { 700, 120, 0, 50, 700, 120, -1 };
static const short PAT_TRIPLE[] = { 2000, 70, 0, 50, 2000, 70, 0, 50, 2000, 70, -1 };
static const short PAT_LONG[]  = { 1000, 600, -1 };
static const short PAT_RISE[]  = { 600, 80, 900, 80, 1200, 80, 1600, 120, -1 };

/* tone names as shown in Setup; the index is what snd_pattern() takes */
const char *TONES[] = { "Click", "Chirp", "Beep", "Siren", "Low double", "High triple", "Long tone", "Rising", NULL };

void snd_tone(int hz, int ms)
{
    unsigned d;
    sndEnd = ms_now() + ms;
    if (hz <= 0) { outp(0x61, inp(0x61) & ~3); sndOn = 0; return; }
    d = (unsigned)(1193182L / hz);
    outp(0x43, 0xB6);
    outp(0x42, d & 0xFF);
    outp(0x42, d >> 8);
    outp(0x61, inp(0x61) | 3);
    sndOn = 1;
}

void snd_pattern(int kind)
{
    static const short *P[] = { PAT_CLICK, PAT_CHAT, PAT_NEW, PAT_ALERT, PAT_FENCE, PAT_TRIPLE, PAT_LONG, PAT_RISE };
    if (kind < 0 || kind > 7) return;
    pat = P[kind];
    patPos = 0;
    sndEnd = ms_now();
    plat_poll();
}

void plat_poll(void)
{
    if ((sndOn || pat) && (long)(ms_now() - sndEnd) >= 0) {
        if (pat && pat[patPos] >= 0) {
            snd_tone(pat[patPos], pat[patPos + 1]);
            patPos += 2;
        } else {
            outp(0x61, inp(0x61) & ~3);
            sndOn = 0;
            pat = NULL;
        }
    }
}

/* ------------------------------------------------------------------ */
/* diagnostics log: LOGS\DOSTAK.LOG, rotated at 256 KB                  */
/* ------------------------------------------------------------------ */
void diag(const char *fmt, ...)
{
    char path[MAX_PATH + 24], old[MAX_PATH + 24];
    FILE *f;
    va_list ap;
    int y, mo, d, h, mi, s;
    path_join(path, "LOGS");
    plat_mkdir(path);
    path_join(path, "LOGS\\DOSTAK.LOG");
    f = fopen(path, "a");
    if (!f) return;
    if (ftell(f) > 262144L) {
        fclose(f);
        path_join(old, "LOGS\\DOSTAK.OLD");
        remove(old);
        rename(path, old);
        f = fopen(path, "a");
        if (!f) return;
    }
    plat_local(&y, &mo, &d, &h, &mi, &s);
    fprintf(f, "%04d-%02d-%02d %02d:%02d:%02d ", y, mo, d, h, mi, s);
    va_start(ap, fmt);
    vfprintf(f, fmt, ap);
    va_end(ap);
    fputc('\n', f);
    fclose(f);
}

/* ------------------------------------------------------------------ */
void plat_init(const char *argv0)
{
    char *p;
    putenv("TZ=UTC0");
    tzset();
    scopy(exeDir, argv0 ? argv0 : "", sizeof exeDir);
    p = strrchr(exeDir, '\\');
    if (!p) p = strrchr(exeDir, ':');
    if (p) p[1] = 0; else exeDir[0] = 0;
    tickBase = BIOS_TICKS;
    lastTicks = tickBase;
}
