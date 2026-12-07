/* DOS TAK - DOS platform layer: time, INI, serial ports, mouse, keyboard, speaker */
#ifndef DOSPLAT_H
#define DOSPLAT_H
#include "portable.h"

#if defined(__386__)
#define DOSTAK32 1
#else
#define DOSTAK16 1
#endif

typedef unsigned long DWORD;
#ifndef MAX_PATH
#define MAX_PATH 80
#endif

/* ---- time ---- */
void   plat_init(const char *argv0);
DWORD  ms_now(void);                       /* milliseconds since start, ~1 ms resolution */
long   plat_utc(void);                     /* UTC seconds since 1970 */
void   plat_set_utc(long utc);             /* set the DOS clock (local = UTC + offset) */
extern long plat_tzoff;                    /* local time minus UTC, seconds */
void   plat_local(int *y, int *mo, int *d, int *h, int *mi, int *s);
void   plat_entropy(void *out32);
void   plat_delay(int ms);

/* ---- paths ---- */
extern char exeDir[MAX_PATH];              /* with trailing backslash */
void   path_join(char *out, const char *name);   /* exeDir + name */
void   plat_mkdir(const char *path);
int    plat_exists(const char *path);

/* ---- INI (one [DOSTAK] section) ---- */
void   ini_load(const char *path);
int    ini_save(void);
void   ini_gets(const char *k, const char *def, char *out, int n);
int    ini_geti(const char *k, int def);
double ini_getd(const char *k, double def);
void   ini_puts(const char *k, const char *v);
void   ini_puti(const char *k, int v);
void   ini_putd(const char *k, double v);

/* ---- serial (interrupt driven, COM1-COM4) ---- */
int    ser_open(int idx, const char *name, long baud);   /* idx 0/1 = slot; name "COM1".."COM4" */
void   ser_close(int idx);
int    ser_read(int idx, unsigned char *b, int n);       /* non-blocking */
int    ser_write(int idx, const unsigned char *b, int n);
int    ser_isopen(int idx);
long   ser_overruns(int idx);

/* ---- keyboard ---- */
#define K_F1 0x3B00
#define K_F2 0x3C00
#define K_F3 0x3D00
#define K_F4 0x3E00
#define K_F5 0x3F00
#define K_F6 0x4000
#define K_F7 0x4100
#define K_F8 0x4200
#define K_F9 0x4300
#define K_F10 0x4400
#define K_F11 0x8500
#define K_F12 0x8600
#define K_UP 0x4800
#define K_DOWN 0x5000
#define K_LEFT 0x4B00
#define K_RIGHT 0x4D00
#define K_PGUP 0x4900
#define K_PGDN 0x5100
#define K_HOME 0x4700
#define K_END 0x4F00
#define K_INS 0x5200
#define K_DEL 0x5300
#define K_ESC 0x001B
#define K_ENTER 0x000D
#define K_BKSP 0x0008
#define K_TAB 0x0009
#define K_STAB 0x0F00
int    key_get(void);              /* 0 = none; ASCII in low byte, or extended code (scan<<8) */
int    key_shift(void);            /* BIOS shift flags */

/* ---- mouse ---- */
int    mouse_init(int maxx, int maxy);    /* 1 = present */
void   mouse_get(int *x, int *y, int *buttons);
void   mouse_show(int on);                /* text mode cursor */

/* ---- speaker ---- */
void   snd_tone(int hz, int ms);
void   snd_pattern(int kind);             /* index into TONES[] */
void   plat_poll(void);                   /* turns tones off, runs patterns */

/* ---- logs ---- */
void   diag(const char *fmt, ...);
#endif
