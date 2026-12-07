/* DOS TAK - settings forms shared by the text and graphics screens */
#include "forms.h"
#ifdef DOSTAK32
#include "tiles32.h"
#endif

const char *COMS[] = { "COM1", "COM2", "COM3", "COM4", NULL };
static const char *FMT[] = { "Compact (TAK98/DOS TAK)", "Full CoT XML", NULL };
static char fmtSel[32];
int formsText;                           /* 1 while the text screen is in use (list column defaults) */
static const char *COLPOS[] = { "Hidden", "1", "2", "3", "4", "5", "6", "7", "8", "9", "10", NULL };
static char colSel[LC_COUNT][8];
#ifdef DOSTAK32
static const char *LAYERS[] = { "USGS Topo", "USGS Imagery", "USGS Shaded Relief", "No map (grid)", NULL };
static const int LAYERV[] = { 0, 1, 3, 2 };
static const char *TMODES[] = { "USGS over the Internet", "My tile server (URL below)", "Offline (cached tiles only)", NULL };
static char layerSel[32], tmodeSel[40], labelsSel[32];
static const char *LABELS[] = { "All", "Auto (hide overlaps)", "Off (selected only)", NULL };
#endif

void field_text(const FIELD *f, char *out)
{
    switch (f->type) {
    case F_TEXT: scopy(out, (const char *)f->p, 72); break;
    case F_INT: sprintf(out, "%d", *(int *)f->p); break;
    case F_DBL: sprintf(out, "%.6f", *(double *)f->p); break;
    case F_BOOL: strcpy(out, *(int *)f->p ? "[X] on" : "[ ] off"); break;
    case F_CHOICE: scopy(out, (const char *)f->p, 72); break;
    default: out[0] = 0;
    }
}

void field_set_text(FIELD *f, const char *s)
{
    if (f->type == F_TEXT) scopy((char *)f->p, s, f->n);
    else if (f->type == F_INT) *(int *)f->p = atoi(s);
    else if (f->type == F_DBL) *(double *)f->p = atof(s);
}

void field_cycle(FIELD *f, int dir)
{
    if (f->type == F_BOOL) *(int *)f->p = !*(int *)f->p;
    else if (f->type == F_CHOICE) {
        int c, n = 0;
        while (f->choices[n]) n++;
        for (c = 0; c < n; c++) if (!stricmp(f->choices[c], (const char *)f->p)) break;
        if (c >= n) c = 0; else c = dir < 0 ? (c <= 0 ? n - 1 : c - 1) : (c + 1) % n;
        scopy((char *)f->p, f->choices[c], f->n);
        if (f->choices == TONES) snd_pattern(c);          /* let them hear it */
    }
}

#define ADD(L_, T_, P_, SZ_, CH_) (f[n].label = (L_), f[n].type = (T_), f[n].p = (P_), f[n].n = (SZ_), f[n].choices = (CH_), n++)

int forms_settings(FIELD *f)
{
    int n = 0;
    ADD("You", F_LABEL, 0, 0, 0);
    ADD("Callsign", F_TEXT, cfg.callsign, sizeof cfg.callsign, 0);
    ADD("Team", F_CHOICE, cfg.team, sizeof cfg.team, TEAMS);
    ADD("Role", F_CHOICE, cfg.role, sizeof cfg.role, ROLES);
    ADD("Send position every (s)", F_INT, &cfg.interval, 0, 0);
    ADD("Connections", F_LABEL, 0, 0, 0);
    ADD("Mesh SA and chat", F_BOOL, &cfg.mesh, 0, 0);
    ADD("TAK Server", F_BOOL, &cfg.tcp, 0, 0);
    ADD("  Server host", F_TEXT, cfg.host, sizeof cfg.host, 0);
    ADD("  Port", F_INT, &cfg.port, 0, 0);
#ifdef DOSTAK32
    ADD("  Use TLS", F_BOOL, &cfg.tls, 0, 0);
    ADD("  CA file (PEM)", F_TEXT, cfg.caFile, sizeof cfg.caFile, 0);
    ADD("  Client cert (PEM)", F_TEXT, cfg.certFile, sizeof cfg.certFile, 0);
    ADD("  Client key (PEM)", F_TEXT, cfg.keyFile, sizeof cfg.keyFile, 0);
    ADD("  Check server name", F_BOOL, &cfg.verifyName, 0, 0);
    ADD("  Accept any server cert", F_BOOL, &cfg.insecure, 0, 0);
#endif
    ADD("Gateway (relay mesh/srv/radio)", F_BOOL, &cfg.gateway, 0, 0);
    ADD("  Relay everything", F_BOOL, &cfg.gatewayAll, 0, 0);
    ADD("Position", F_LABEL, 0, 0, 0);
    ADD("GPS on a serial port", F_BOOL, &cfg.gps, 0, 0);
    ADD("  GPS port", F_CHOICE, cfg.com, sizeof cfg.com, COMS);
    ADD("  GPS baud", F_INT, &cfg.baud, 0, 0);
    ADD("  Set PC clock from GPS", F_BOOL, &cfg.gpsClock, 0, 0);
    ADD("Manual latitude", F_DBL, &cfg.lat, 0, 0);
    ADD("Manual longitude", F_DBL, &cfg.lon, 0, 0);
    ADD("Local time minus UTC (min)", F_INT, &cfg.utcOffMin, 0, 0);
    ADD("Options", F_LABEL, 0, 0, 0);
    ADD("Miles (off = km)", F_BOOL, &cfg.miles, 0, 0);
    ADD("Geofence alerts", F_BOOL, &cfg.geofence, 0, 0);
    ADD("Log CoT to LOGS\\", F_BOOL, &cfg.logCot, 0, 0);
    ADD("Remove stale after (min)", F_INT, &cfg.removeMin, 0, 0);
#ifdef DOSTAK32
    ADD("Big buttons", F_BOOL, &cfg.bigButtons, 0, 0);
    ADD("Dark theme", F_BOOL, &cfg.theme, 0, 0);
#endif
    ADD("Alerts and sounds", F_LABEL, 0, 0, 0);
    ADD("Sounds (all)", F_BOOL, &cfg.sounds, 0, 0);
    ADD("New TAK user", F_BOOL, &cfg.snd[A_USER], 0, 0);
    ADD("  Tone", F_CHOICE, cfg.tone[A_USER], sizeof cfg.tone[0], TONES);
    ADD("Chat message", F_BOOL, &cfg.snd[A_CHAT], 0, 0);
    ADD("  Tone", F_CHOICE, cfg.tone[A_CHAT], sizeof cfg.tone[0], TONES);
    ADD("Emergency alert", F_BOOL, &cfg.snd[A_ALERT], 0, 0);
    ADD("  Tone", F_CHOICE, cfg.tone[A_ALERT], sizeof cfg.tone[0], TONES);
    ADD("  Repeat until acknowledged", F_BOOL, &cfg.alertRepeat, 0, 0);
    ADD("Geofence enter/leave", F_BOOL, &cfg.snd[A_FENCE], 0, 0);
    ADD("  Tone", F_CHOICE, cfg.tone[A_FENCE], sizeof cfg.tone[0], TONES);
    ADD("  Geofence alerts for", F_CHOICE, cfg.fenceWho, sizeof cfg.fenceWho, FENCEWHO);
    {   /* contact list columns: a position number, or Hidden */
        int fl[LC_COUNT], nf = list_cols(formsText, fl), i, k;
        for (k = 0; k < LC_COUNT; k++) strcpy(colSel[k], "Hidden");
        for (i = 0; i < nf; i++) sprintf(colSel[fl[i]], "%d", i + 1);
        ADD("Contact list columns (position)", F_LABEL, 0, 0, 0);
        for (k = 0; k < LC_COUNT; k++)
            ADD(LC_NAME[k], F_CHOICE, colSel[k], sizeof colSel[k], k == LC_CS ? COLPOS + 1 : COLPOS);
    }
    return n;
}

void forms_settings_apply(const CONFIG *old)
{
    {   /* columns: sort by the chosen position; ties keep the field order */
        int pos[LC_COUNT], ord[LC_COUNT], n = 0, i, k, t;
        for (k = 0; k < LC_COUNT; k++) {
            pos[k] = strcmp(colSel[k], "Hidden") ? atoi(colSel[k]) : 0;
            if (pos[k] > 0) ord[n++] = k;
        }
        for (i = 1; i < n; i++)
            for (k = i; k > 0 && pos[ord[k - 1]] > pos[ord[k]]; k--) { t = ord[k]; ord[k] = ord[k - 1]; ord[k - 1] = t; }
        cfg.listCols[0] = 0;
        for (i = 0; i < n; i++) {
            if (i) strcat(cfg.listCols, ",");
            strcat(cfg.listCols, LC_KEY[ord[i]]);
        }
    }
    if (cfg.interval < 2) cfg.interval = 2;
    if (cfg.port <= 0) cfg.port = 8087;
    plat_tzoff = (long)cfg.utcOffMin * 60L;
    cfg_save();
    if (old->gps != cfg.gps || strcmp(old->com, cfg.com) || old->baud != cfg.baud) gps_restart();
    if (cfg.mesh != old->mesh || cfg.tcp != old->tcp || strcmp(cfg.host, old->host) || cfg.port != old->port ||
        cfg.tls != old->tls || strcmp(cfg.caFile, old->caFile) || strcmp(cfg.certFile, old->certFile) ||
        strcmp(cfg.keyFile, old->keyFile) || cfg.insecure != old->insecure || cfg.verifyName != old->verifyName)
        net_restart();
    send_sa_now();
    ui_notice("Settings saved.");
}

int forms_radio(FIELD *f)
{
    int n = 0;
    strcpy(fmtSel, FMT[cfg.radioFormat ? 1 : 0]);
    ADD("Packet radio (KISS TNC)", F_LABEL, 0, 0, 0);
    ADD("Radio on", F_BOOL, &cfg.radioOn, 0, 0);
    ADD("TNC port", F_CHOICE, cfg.radioCom, sizeof cfg.radioCom, COMS);
    ADD("TNC baud", F_INT, &cfg.radioBaud, 0, 0);
    ADD("Amateur mode", F_BOOL, &cfg.radioHam, 0, 0);
    ADD("Your callsign (amateur)", F_TEXT, cfg.radioCall, sizeof cfg.radioCall, 0);
    ADD("Destination", F_TEXT, cfg.radioDest, sizeof cfg.radioDest, 0);
    ADD("Digipeater path", F_TEXT, cfg.radioPath, sizeof cfg.radioPath, 0);
    ADD("Position every (s, 0=off)", F_INT, &cfg.radioInterval, 0, 0);
    ADD("Format", F_CHOICE, fmtSel, sizeof fmtSel, FMT);
    ADD("Send KISS ON at start", F_BOOL, &cfg.radioKissInit, 0, 0);
    ADD("Amateur mode: no encryption, your callsign on every frame.", F_LABEL, 0, 0, 0);
    return n;
}

void forms_radio_apply(const CONFIG *old)
{
    char rs[80];
    (void)old;
    cfg.radioFormat = !strcmp(fmtSel, FMT[1]);
    cfg_save();
    radio_start();
    radio_status(rs);
    ui_notice(rs[0] ? rs : "Radio off.");
}

#ifdef DOSTAK32
int forms_map(FIELD *f)
{
    int n = 0, i;
    for (i = 0; LAYERS[i]; i++) if (LAYERV[i] == cfg.layer) strcpy(layerSel, LAYERS[i]);
    strcpy(tmodeSel, TMODES[cfg.tileMode >= 0 && cfg.tileMode <= 2 ? cfg.tileMode : 0]);
    ADD("Map", F_LABEL, 0, 0, 0);
    ADD("Base map", F_CHOICE, layerSel, sizeof layerSel, LAYERS);
    ADD("Hydrography overlay", F_BOOL, &cfg.hydro, 0, 0);
    ADD("Tiles from", F_CHOICE, tmodeSel, sizeof tmodeSel, TMODES);
    ADD("  Tile URL ({layer} {z} {x} {y})", F_TEXT, tileUrl, sizeof tileUrl, 0);
    ADD("Show", F_LABEL, 0, 0, 0);
    strcpy(labelsSel, LABELS[cfg.mapLabels >= 0 && cfg.mapLabels <= 2 ? cfg.mapLabels : 0]);
    ADD("Names on the map", F_CHOICE, labelsSel, sizeof labelsSel, LABELS);
    ADD("Range rings", F_BOOL, &cfg.rings, 0, 0);
    ADD("Trails", F_BOOL, &cfg.trails, 0, 0);
    ADD("Contact list", F_BOOL, &cfg.showList, 0, 0);
    ADD("Chat panel", F_BOOL, &cfg.showChat, 0, 0);
    ADD("Contact list width (px)", F_INT, &cfg.listW, 0, 0);
    ADD("Chat panel height (px)", F_INT, &cfg.chatH, 0, 0);
    ADD("Tiles are cached in TILES\\ next to the program.", F_LABEL, 0, 0, 0);
    return n;
}

void forms_map_apply(const CONFIG *old)
{
    int i;
    for (i = 0; LAYERS[i]; i++) if (!strcmp(layerSel, LAYERS[i])) cfg.layer = LAYERV[i];
    for (i = 0; TMODES[i]; i++) if (!strcmp(tmodeSel, TMODES[i])) cfg.tileMode = i;
    for (i = 0; LABELS[i]; i++) if (!strcmp(labelsSel, LABELS[i])) cfg.mapLabels = i;
    if (cfg.listW < 120) cfg.listW = 120;
    if (cfg.listW > 400) cfg.listW = 400;
    if (cfg.chatH < 60) cfg.chatH = 60;
    if (cfg.chatH > 300) cfg.chatH = 300;
    ini_puts("TileURL", tileUrl);
    cfg_save();
    if (old->layer != cfg.layer || old->tileMode != cfg.tileMode || old->hydro != cfg.hydro) tiles_reset();
    else tiles_reset();
    ui_dirty();
}
#endif
#undef ADD
