/* DOS TAK - screen modules */
#ifndef UI_H
#define UI_H
extern int   uiDirty;
extern char  uiNoticeText[160];
extern DWORD uiNoticeAt;
extern long  uiShotAt, uiQuitAt;      /* test switches /SHOT=s /QUIT=s (ms since start, 0 = off) */
extern long  uiRouteAt;               /* test switch /ROUTE=s,lat,lon */
extern double uiRouteLat, uiRouteLon;
int  uitext_run(int rows50);
#ifdef DOSTAK32
int  gfx_run(void);                   /* 0 = no usable VESA mode (fall back to text) */
#endif
void ui_save_text_shot(const unsigned short *cells, int w, int h);
#endif
