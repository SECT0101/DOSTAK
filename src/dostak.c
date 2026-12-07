/* DOS TAK - a TAK client for DOS. Entry point. */
#include "core.h"
#include "ui.h"

int   uiDirty = 1;
char  uiNoticeText[160];
DWORD uiNoticeAt;
long  uiShotAt, uiQuitAt, uiRouteAt;
double uiRouteLat, uiRouteLon;

void ui_dirty(void) { uiDirty = 1; }
void ui_notice(const char *msg) { scopy(uiNoticeText, msg, sizeof uiNoticeText); uiNoticeAt = ms_now(); uiDirty = 1; }

/* text screen dump: SCREEN.TXT (plain text) + SCREEN.DAT (char/attribute cells, for documentation) */
void ui_save_text_shot(const unsigned short *cells, int w, int h)
{
    char path[MAX_PATH + 16];
    FILE *f;
    int x, y;
    path_join(path, "SCREEN.TXT");
    f = fopen(path, "w");
    if (f) {
        for (y = 0; y < h; y++) {
            char line[132];
            for (x = 0; x < w && x < 131; x++) { int c = cells[y * w + x] & 0xFF; line[x] = (char)(c < 32 ? ' ' : c); }
            while (x > 0 && line[x - 1] == ' ') x--;
            line[x] = 0;
            fprintf(f, "%s\n", line);
        }
        fclose(f);
    }
    path_join(path, "SCREEN.DAT");
    f = fopen(path, "wb");
    if (f) {
        unsigned char hd[2];
        hd[0] = (unsigned char)w; hd[1] = (unsigned char)h;
        fwrite(hd, 1, 2, f);
        fwrite(cells, 2, (size_t)w * h, f);
        fclose(f);
    }
}

static void usage(void)
{
    printf(APP_TITLE " " APP_VER " - a TAK client for DOS\n\n"
           "  " APP_NAME " [/TEXT] [/50] [/NONET]\n\n"
#ifdef DOSTAK32
           "  /TEXT   text screen instead of the VESA map\n"
#endif
           "  /50     50-line text screen (VGA)\n"
           "  /NONET  start without the network (radio and GPS only)\n\n"
           "Load your packet driver first. Settings: " APP_NAME ".INI, network: WATTCP.CFG\n");
}

int main(int argc, char **argv)
{
    int i, text = 0, rows50 = 0, nonet = 0;
    plat_init(argv[0]);
    for (i = 1; i < argc; i++) {
        const char *a = argv[i];
        if (a[0] == '/' || a[0] == '-') a++;
        if (!stricmp(a, "TEXT")) text = 1;
        else if (!stricmp(a, "50")) rows50 = 1;
        else if (!stricmp(a, "NONET")) nonet = 1;
        else if (!strnicmp(a, "SHOT=", 5)) uiShotAt = atol(a + 5) * 1000L;
        else if (!strnicmp(a, "QUIT=", 5)) uiQuitAt = atol(a + 5) * 1000L;
        else if (!strnicmp(a, "ROUTE=", 6)) {                 /* test: /ROUTE=s,lat,lon */
            const char *p = a + 6;
            uiRouteAt = atol(p) * 1000L;
            p = strchr(p, ','); if (p) { uiRouteLat = atof(p + 1); p = strchr(p + 1, ','); }
            if (p) uiRouteLon = atof(p + 1); else uiRouteAt = 0;
        }
        else { usage(); return 1; }
    }
#ifndef DOSTAK32
    text = 1;
#endif
    cfg_load();
    printf(APP_TITLE " " APP_VER "\n");
    if (!nonet) {
        printf("Starting the network...\n");
        net_init();
        printf("%s\n", netMsg);
    } else strcpy(netMsg, "Started with /NONET: no network.");
    core_start();
#ifdef DOSTAK32
    if (!text && gfx_run()) text = 0;
    else
#endif
    uitext_run(rows50);
    core_stop();
    net_stop();
    printf(APP_TITLE " stopped.\n");
    return 0;
}
