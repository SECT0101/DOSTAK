/* DOS TAK - shared TAK logic: settings, GPS, contacts, chat, alerts, markers, drawings, radio, gateway.
   Carried over from TAK98 2.1.0 with the Windows calls replaced. */
#include "core.h"
#include <time.h>

CONFIG  cfg;
char    iniPath[MAX_PATH];
CONTACT con[MAXC];
int     ncon;
char    selUid[96];
ALERT   alerts[16];
int     nalerts, alertsAcked;
SHAPE   shapes[MAXSH];
int     nshapes;
double *selfTrail;
int     selfTn, selfTpos;
int     emergencyOn;
char    emergencyKind[32], emergencyType[16];
char    chatLog[CHATLINES][CHATW];
int     chatN, chatHead;
int     gpsSats, gpsHave;
double  gpsLat, gpsLon, gpsAlt, gpsSpd = -1, gpsCrs = -1;
OVERLAY ovs[MAXOV];
int     novs;
int     navOn;
double  navLat, navLon;
char    navName[48], navUid[96];
int     radioOk;

static char chatSeen[64][96];
static int  chatSeenPos, markerSeq;
static DWORD lastSa, lastAlert, lastExpire, lastNewBeep, gpsTick, lastClockSet, lastResend;
static double lastHdg;
static int clockSetOnce;
static unsigned selfFenceIn, selfFenceKnown;
static int selfFenceGen;

const char *TEAMS[] = { "Cyan", "White", "Yellow", "Orange", "Magenta", "Red",
    "Maroon", "Purple", "Dark Blue", "Blue", "Teal", "Green", "Dark Green", "Brown", NULL };
static const unsigned long TEAMCOL[] = { RGBV(0,255,255), RGBV(255,255,255), RGBV(255,255,0),
    RGBV(255,128,0), RGBV(255,0,255), RGBV(255,0,0), RGBV(128,0,0), RGBV(128,0,128),
    RGBV(0,0,139), RGBV(0,0,255), RGBV(0,128,128), RGBV(0,255,0), RGBV(0,100,0), RGBV(165,42,42) };
const char *ROLES[] = { "Team Member", "Team Lead", "HQ", "Sniper", "Medic",
    "Forward Observer", "RTO", "K9", NULL };

unsigned long team_color(const char *t)
{
    int i;
    for (i = 0; TEAMS[i]; i++) if (!stricmp(TEAMS[i], t)) return TEAMCOL[i];
    return RGBV(0, 255, 255);
}

const char *FENCEWHO[] = { "TAK users only", "Users and map items", NULL };
static const char *const ADEF[A_COUNT] = { "Beep", "Chirp", "Siren", "Low double" };

void alert_sound(int kind)
{
    int t;
    if (kind < 0 || kind >= A_COUNT || !cfg.sounds || !cfg.snd[kind]) return;
    for (t = 0; TONES[t]; t++) if (!stricmp(TONES[t], cfg.tone[kind])) break;
    if (!TONES[t]) for (t = 0; TONES[t]; t++) if (!stricmp(TONES[t], ADEF[kind])) break;
    snd_pattern(t);
}

/* TAK users (SA with a contact endpoint, or a team) go in Contacts; everything else is a map item */
int contact_is_user(const CONTACT *c)
{
    if (c->own || c->via == 'I') return 0;
    return c->endpoint[0] || (c->team[0] && !strncmp(c->type, "a-f-G", 5));
}

/* ------------------------------------------------------------------ */
/* settings (DOSTAK.INI next to the program)                           */
/* ------------------------------------------------------------------ */
void cfg_save(void)
{
    ini_puts("Callsign", cfg.callsign); ini_puts("Team", cfg.team); ini_puts("Role", cfg.role);
    ini_puts("UID", cfg.uid); ini_puts("Device", cfg.device);
    ini_puti("Mesh", cfg.mesh); ini_puti("TCP", cfg.tcp); ini_puti("TLS", cfg.tls);
    ini_puts("Host", cfg.host); ini_puti("Port", cfg.port); ini_puti("ApiPort", cfg.apiPort);
    ini_puts("CAFile", cfg.caFile); ini_puts("CertFile", cfg.certFile); ini_puts("KeyFile", cfg.keyFile);
    ini_puti("VerifyName", cfg.verifyName); ini_puti("Insecure", cfg.insecure);
    ini_puti("GPS", cfg.gps); ini_puts("COM", cfg.com); ini_puti("Baud", cfg.baud);
    ini_putd("Lat", cfg.lat); ini_putd("Lon", cfg.lon);
    ini_puti("Interval", cfg.interval); ini_puti("Miles", cfg.miles);
    ini_puti("Layer", cfg.layer); ini_puti("TileMode", cfg.tileMode); ini_puti("Hydro", cfg.hydro);
    {
        int k;
        char key[16];
        for (k = 0; k < A_COUNT; k++) {
            sprintf(key, "Sound%d", k); ini_puti(key, cfg.snd[k]);
            sprintf(key, "Tone%d", k); ini_puts(key, cfg.tone[k]);
        }
        ini_puti("Theme", cfg.theme); ini_puti("ListTab", cfg.listTab); ini_puti("MapLabels", cfg.mapLabels); ini_puts("ListColumns", cfg.listCols);
        ini_puts("FenceFor", cfg.fenceWho); ini_puti("AlertRepeat", cfg.alertRepeat);
        ini_puti("RouteMode", cfg.routeMode); ini_puts("RouteServer", cfg.routeServer);
        ini_puts("MapDataServer", cfg.mapDataServer); ini_puti("RouteDriving", cfg.routeDriving);
    }
    ini_puti("Sounds", cfg.sounds); ini_puti("LogCoT", cfg.logCot); ini_puti("BigButtons", cfg.bigButtons);
    ini_puti("Night", cfg.night); ini_puti("Follow", cfg.follow); ini_puti("TrackUp", cfg.trackUp);
    ini_puti("Rings", cfg.rings); ini_puti("Trails", cfg.trails); ini_puti("RemoveMin", cfg.removeMin);
    ini_puti("Zoom", cfg.zoom); ini_putd("ViewLat", cfg.cLat); ini_putd("ViewLon", cfg.cLon);
    ini_puti("GPSClock", cfg.gpsClock); ini_puti("Gateway", cfg.gateway); ini_puti("GatewayAll", cfg.gatewayAll);
    ini_puti("Geofence", cfg.geofence);
    ini_puti("Radio", cfg.radioOn); ini_puts("RadioCOM", cfg.radioCom); ini_puti("RadioBaud", cfg.radioBaud);
    ini_puti("RadioHam", cfg.radioHam); ini_puts("RadioCall", cfg.radioCall); ini_puts("RadioDest", cfg.radioDest);
    ini_puts("RadioPath", cfg.radioPath); ini_puti("RadioInterval", cfg.radioInterval);
    ini_puti("RadioFormat", cfg.radioFormat); ini_puti("RadioKissInit", cfg.radioKissInit);
    ini_puti("UTCOffsetMin", cfg.utcOffMin);
    ini_puti("ListWidth", cfg.listW); ini_puti("ChatHeight", cfg.chatH);
    ini_puti("ShowList", cfg.showList); ini_puti("ShowChat", cfg.showChat);
    ini_save();
}

void cfg_load(void)
{
    path_join(iniPath, APP_NAME ".INI");
    if (!plat_exists(iniPath)) {          /* first run after the rename: take over TAKDOS.INI's settings */
        char old[MAX_PATH];
        path_join(old, "TAKDOS.INI");
        if (plat_exists(old)) ini_load(old);
    }
    ini_load(iniPath);                    /* also makes DOSTAK.INI the file that settings are saved to */
    ini_gets("UID", "", cfg.uid, sizeof cfg.uid);
    if (!cfg.uid[0]) {
        unsigned char r[32];
        plat_entropy(r);
        sprintf(cfg.uid, "DOSTAK-%02X%02X%02X%02X%02X%02X", r[0], r[1], r[2], r[3], r[4], r[5]);
    }
    ini_gets("Callsign", "DOS", cfg.callsign, sizeof cfg.callsign);
    ini_gets("Team", "Cyan", cfg.team, sizeof cfg.team);
    ini_gets("Role", "Team Member", cfg.role, sizeof cfg.role);
    ini_gets("Device", "DOS PC", cfg.device, sizeof cfg.device);
    cfg.mesh = ini_geti("Mesh", 1);
    cfg.tcp = ini_geti("TCP", 0);
#ifdef DOSTAK32
    cfg.tls = ini_geti("TLS", 0);
#else
    cfg.tls = 0;                                   /* 16-bit: plain TCP only */
#endif
    ini_gets("Host", "", cfg.host, sizeof cfg.host);
    cfg.port = ini_geti("Port", 8087);
    cfg.apiPort = ini_geti("ApiPort", 8443);
    ini_gets("CAFile", "", cfg.caFile, sizeof cfg.caFile);
    ini_gets("CertFile", "", cfg.certFile, sizeof cfg.certFile);
    ini_gets("KeyFile", "", cfg.keyFile, sizeof cfg.keyFile);
    cfg.verifyName = ini_geti("VerifyName", 1);
    cfg.insecure = ini_geti("Insecure", 0);
    cfg.gps = ini_geti("GPS", 0);
    ini_gets("COM", "COM1", cfg.com, sizeof cfg.com);
    cfg.baud = ini_geti("Baud", 4800);
    cfg.lat = ini_getd("Lat", 39.2311);
    cfg.lon = ini_getd("Lon", -105.9789);
    cfg.interval = ini_geti("Interval", 15);
    if (cfg.interval < 2) cfg.interval = 2;
    cfg.miles = ini_geti("Miles", 1);
    cfg.layer = ini_geti("Layer", 0);
    cfg.tileMode = ini_geti("TileMode", 0);
    cfg.hydro = ini_geti("Hydro", 0);
    cfg.sounds = ini_geti("Sounds", 1);
    {
        int k;
        char key[16];
        for (k = 0; k < A_COUNT; k++) {
            sprintf(key, "Sound%d", k); cfg.snd[k] = ini_geti(key, 1);
            sprintf(key, "Tone%d", k); ini_gets(key, ADEF[k], cfg.tone[k], sizeof cfg.tone[k]);
        }
        cfg.theme = ini_geti("Theme", 0) ? 1 : 0;
        cfg.listTab = ini_geti("ListTab", 0) ? 1 : 0;
        cfg.mapLabels = ini_geti("MapLabels", 0);
        if (cfg.mapLabels < 0 || cfg.mapLabels > 2) cfg.mapLabels = 0;
        ini_gets("ListColumns", "", cfg.listCols, sizeof cfg.listCols);
        ini_gets("FenceFor", FENCEWHO[1], cfg.fenceWho, sizeof cfg.fenceWho);
        cfg.alertRepeat = ini_geti("AlertRepeat", 0);
        cfg.routeMode = ini_geti("RouteMode", 0);
        if (cfg.routeMode < 0 || cfg.routeMode > 2) cfg.routeMode = 0;
        ini_gets("RouteServer", ROUTE_SERVER_DEFAULT, cfg.routeServer, sizeof cfg.routeServer);
        ini_gets("MapDataServer", MAPDATA_SERVER_DEFAULT, cfg.mapDataServer, sizeof cfg.mapDataServer);
        if (!strcmp(cfg.mapDataServer, MAPDATA_SERVER_OLD)) strcpy(cfg.mapDataServer, MAPDATA_SERVER_DEFAULT);  /* old default: overloaded */
        cfg.routeDriving = ini_geti("RouteDriving", 1);
    }
    cfg.logCot = ini_geti("LogCoT", 0);
    cfg.bigButtons = ini_geti("BigButtons", 1);
    cfg.night = ini_geti("Night", 0);
    cfg.follow = ini_geti("Follow", 0);
    cfg.trackUp = ini_geti("TrackUp", 0);
    cfg.rings = ini_geti("Rings", 0);
    cfg.trails = ini_geti("Trails", 1);
    cfg.removeMin = ini_geti("RemoveMin", 10);
    cfg.zoom = ini_geti("Zoom", 13);
    cfg.cLat = ini_getd("ViewLat", cfg.lat);
    cfg.cLon = ini_getd("ViewLon", cfg.lon);
    cfg.gpsClock = ini_geti("GPSClock", 0);
    cfg.gateway = ini_geti("Gateway", 0);
    cfg.gatewayAll = ini_geti("GatewayAll", 0);
    cfg.geofence = ini_geti("Geofence", 1);
    cfg.radioOn = ini_geti("Radio", 0);
    ini_gets("RadioCOM", "COM2", cfg.radioCom, sizeof cfg.radioCom);
    cfg.radioBaud = ini_geti("RadioBaud", 9600);
    cfg.radioHam = ini_geti("RadioHam", 1);
    ini_gets("RadioCall", "", cfg.radioCall, sizeof cfg.radioCall);
    ini_gets("RadioDest", "TAK", cfg.radioDest, sizeof cfg.radioDest);
    ini_gets("RadioPath", "", cfg.radioPath, sizeof cfg.radioPath);
    cfg.radioInterval = ini_geti("RadioInterval", 300);
    cfg.radioFormat = ini_geti("RadioFormat", 0);
    cfg.radioKissInit = ini_geti("RadioKissInit", 0);
    cfg.utcOffMin = ini_geti("UTCOffsetMin", 0);
    cfg.listW = ini_geti("ListWidth", 250);
    cfg.chatH = ini_geti("ChatHeight", 110);
    cfg.showList = ini_geti("ShowList", 1);
    cfg.showChat = ini_geti("ShowChat", 1);
    plat_tzoff = (long)cfg.utcOffMin * 60L;
    cfg_save();
}

/* ------------------------------------------------------------------ */
/* time                                                                 */
/* ------------------------------------------------------------------ */
void iso_now(char *out, long addSecs)
{
    time_t t = (time_t)(plat_utc() + (addSecs > 0 ? addSecs : 0));
    struct tm *g = gmtime(&t);
    sprintf(out, "%04d-%02d-%02dT%02d:%02d:%02d.%03dZ", g->tm_year + 1900, g->tm_mon + 1, g->tm_mday,
            g->tm_hour, g->tm_min, g->tm_sec, (int)(ms_now() % 1000));
}

/* ------------------------------------------------------------------ */
/* GPS: NMEA 0183 on serial slot 0                                      */
/* ------------------------------------------------------------------ */
static char nmea[128];
static int nmeaLen;

static void gps_clock(const char *hhmmss, const char *ddmmyy)
{
    struct tm g;
    long utc, diff;
    if (!cfg.gpsClock || strlen(hhmmss) < 6 || strlen(ddmmyy) != 6) return;
    if (clockSetOnce && ms_now() - lastClockSet < 600000UL) return;
    memset(&g, 0, sizeof g);
    g.tm_hour = (hhmmss[0] - '0') * 10 + hhmmss[1] - '0';
    g.tm_min = (hhmmss[2] - '0') * 10 + hhmmss[3] - '0';
    g.tm_sec = (hhmmss[4] - '0') * 10 + hhmmss[5] - '0';
    g.tm_mday = (ddmmyy[0] - '0') * 10 + ddmmyy[1] - '0';
    g.tm_mon = (ddmmyy[2] - '0') * 10 + ddmmyy[3] - '0' - 1;
    g.tm_year = 100 + (ddmmyy[4] - '0') * 10 + ddmmyy[5] - '0';
    /* old receivers with the week rollover bug report dates ~19.6 years back: ignore them */
    if (g.tm_year < 124 || g.tm_mon < 0 || g.tm_mon > 11 || g.tm_mday < 1 || g.tm_mday > 31 || g.tm_hour > 23) return;
    utc = (long)mktime(&g);                   /* TZ=UTC0, so mktime is timegm */
    lastClockSet = ms_now();
    clockSetOnce = 1;
    diff = utc - plat_utc();
    if (diff > -2 && diff < 2) return;
    plat_set_utc(utc);
    {
        char t[120];
        sprintf(t, "PC clock set from GPS (it was off by %ld seconds).", diff);
        chat_add(APP_TITLE, "", t);
        diag("%s", t);
    }
}

int gps_fresh(void) { return gpsHave && (ms_now() - gpsTick) < 10000UL; }

int gps_heading(double *hdg, double *spd)
{
    *spd = (cfg.gps && gps_fresh()) ? gpsSpd : -1;
    if (*spd > 1.0 && gpsCrs >= 0) lastHdg = gpsCrs;
    *hdg = lastHdg;
    return *spd > 1.0;
}

void my_pos(double *lat, double *lon, const char **how)
{
    if (cfg.gps && gpsHave) {
        *lat = gpsLat; *lon = gpsLon;
        *how = gps_fresh() ? "m-g" : "h-g-i-g-o";
    } else { *lat = cfg.lat; *lon = cfg.lon; *how = "h-e"; }
}

void gps_restart(void)
{
    ser_close(0);
    gpsHave = 0; nmeaLen = 0;
    if (cfg.gps && !ser_open(0, cfg.com, cfg.baud)) {
        char t[80];
        sprintf(t, "GPS: no serial port at %s", cfg.com);
        ui_notice(t);
        diag("%s", t);
    }
}

static double nmea_deg(const char *v, const char *hemi)
{
    double x = atof(v), d = floor(x / 100.0), r = d + (x - d * 100.0) / 60.0;
    return (*hemi == 'S' || *hemi == 'W') ? -r : r;
}

static void trail_add_self(void)
{
#if TRAIL_SELF > 0
    double km, b;
    if (!selfTrail) { selfTrail = (double *)malloc(TRAIL_SELF * 2 * sizeof(double)); if (!selfTrail) return; }
    if (selfTn > 0) {
        int last = (selfTpos - 1 + TRAIL_SELF) % TRAIL_SELF;
        dist_brg(selfTrail[last * 2], selfTrail[last * 2 + 1], gpsLat, gpsLon, &km, &b);
        if (km < 0.015) return;
    }
    selfTrail[selfTpos * 2] = gpsLat;
    selfTrail[selfTpos * 2 + 1] = gpsLon;
    selfTpos = (selfTpos + 1) % TRAIL_SELF;
    if (selfTn < TRAIL_SELF) selfTn++;
#endif
}

static void nmea_line(char *s)
{
    char *f[24], *star, *q;
    int n = 0;
    if (s[0] != '$') return;
    star = strchr(s, '*');
    if (star) {
        unsigned char ck = 0;
        char *p;
        for (p = s + 1; p < star; p++) ck ^= (unsigned char)*p;
        if (strtol(star + 1, NULL, 16) != ck) return;
        *star = 0;
    }
    q = s + 1;
    f[n++] = q;
    while (*q && n < 24) { if (*q == ',') { *q = 0; f[n++] = q + 1; } q++; }
    if (strlen(f[0]) < 5) return;
    if (!strcmp(f[0] + 2, "GGA") && n >= 10) {
        if (atoi(f[6]) > 0 && f[2][0] && f[4][0]) {
            gpsLat = nmea_deg(f[2], f[3]); gpsLon = nmea_deg(f[4], f[5]);
            gpsSats = atoi(f[7]); gpsAlt = atof(f[9]);
            gpsHave = 1; gpsTick = ms_now();
            trail_add_self();
        }
    } else if (!strcmp(f[0] + 2, "RMC") && n >= 9) {
        if (f[2][0] == 'A' && f[3][0] && f[5][0]) {
            gpsLat = nmea_deg(f[3], f[4]); gpsLon = nmea_deg(f[5], f[6]);
            gpsSpd = f[7][0] ? atof(f[7]) * 0.514444 : -1;
            gpsCrs = f[8][0] ? atof(f[8]) : -1;
            gpsHave = 1; gpsTick = ms_now();
            trail_add_self();
            if (n >= 10) gps_clock(f[1], f[9]);
        }
    } else if (!strcmp(f[0] + 2, "VTG") && n >= 8) {
        if (f[1][0]) gpsCrs = atof(f[1]);
        if (f[7][0]) gpsSpd = atof(f[7]) / 3.6;
    }
}

static int gps_poll(void)
{
    unsigned char b[256];
    int got, i, lines = 0;
    if (!ser_isopen(0)) return 0;
    while ((got = ser_read(0, b, sizeof b)) > 0) {
        for (i = 0; i < got; i++) {
            char c = (char)b[i];
            if (c == '$') { nmeaLen = 0; nmea[nmeaLen++] = c; }
            else if (c == '\r' || c == '\n') {
                if (nmeaLen > 6) { nmea[nmeaLen] = 0; nmea_line(nmea); lines++; }
                nmeaLen = 0;
            } else if (nmeaLen > 0 && nmeaLen < (int)sizeof nmea - 1) nmea[nmeaLen++] = c;
        }
    }
    return lines;
}

/* ------------------------------------------------------------------ */
/* contacts                                                             */
/* ------------------------------------------------------------------ */
int contact_find(const char *uid)
{
    int i;
    for (i = 0; i < ncon; i++) if (!strcmp(con[i].uid, uid)) return i;
    return -1;
}

void contact_remove(int i)
{
    if (i < 0 || i >= ncon) return;
    free(con[i].trail);
    memmove(&con[i], &con[i + 1], (ncon - i - 1) * sizeof(CONTACT));
    ncon--;
    ui_dirty();
}

static int contact_put(const EVT *e, char via)
{
    int i = contact_find(e->uid), isNew = 0;
    long st = e->staleSecs;
    DWORD now = ms_now();
    CONTACT *c;
    if (!e->haspt) return -1;
    if (e->lat < -90 || e->lat > 90 || e->lon < -180 || e->lon > 180) return -1;
    if (e->lat == 0 && e->lon == 0) return -1;
    if (i < 0) {
        if (ncon < MAXC) i = ncon++;
        else {
            int k;
            i = 0;
            for (k = 1; k < ncon; k++) if (!con[k].own && (long)(con[k].seen - con[i].seen) < 0) i = k;
            free(con[i].trail);
        }
        memset(&con[i], 0, sizeof con[i]);
        scopy(con[i].uid, e->uid, sizeof con[i].uid);
        isNew = 1;
    }
    c = &con[i];
#if TRAIL_OTHER > 0
    if (c->trail || (!isNew && cfg.trails)) {
        double km, b;
        dist_brg(c->lat, c->lon, e->lat, e->lon, &km, &b);
        if (km > 0.01) {
            if (!c->trail) c->trail = (double *)malloc(TRAIL_OTHER * 2 * sizeof(double));
            if (c->trail) {
                if (c->tn == 0) { c->trail[0] = c->lat; c->trail[1] = c->lon; c->tpos = 1; c->tn = 1; }
                c->trail[c->tpos * 2] = e->lat;
                c->trail[c->tpos * 2 + 1] = e->lon;
                c->tpos = (c->tpos + 1) % TRAIL_OTHER;
                if (c->tn < TRAIL_OTHER) c->tn++;
            }
        }
    }
#endif
    scopy(c->type, e->type, sizeof c->type);
    if (e->cs[0]) scopy(c->cs, e->cs, sizeof c->cs);
    else if (!c->cs[0]) scopy(c->cs, e->uid, sizeof c->cs);
    if (e->team[0]) scopy(c->team, e->team, sizeof c->team);
    if (e->role[0]) scopy(c->role, e->role, sizeof c->role);
    if (e->endpoint[0]) scopy(c->endpoint, e->endpoint, sizeof c->endpoint);
    if (e->remarks[0]) scopy(c->remarks, e->remarks, sizeof c->remarks);
    if (e->hastrack) { c->course = e->course; c->speed = e->speed; c->hastrack = 1; }
    if (e->hasColor) { c->color = e->color; c->hasColor = 1; }
    c->lat = e->lat; c->lon = e->lon;
    c->seen = now;
    if (via == 'I') st = 86400L * 20;
    if (st < 20) st = 20;
    if (st > 86400L * 20) st = 86400L * 20;
    c->stale = now + (DWORD)st * 1000UL;
    c->expire = c->stale + (DWORD)cfg.removeMin * 60000UL;
    c->via = via;
    if (cfg.geofence && via != 'I' && via != 'O' && (contact_is_user(c) || stricmp(cfg.fenceWho, FENCEWHO[0]))) {
        int g = fence_generation();
        if (c->fenceGen != g) { c->fenceGen = g; c->fenceIn = c->fenceKnown = 0; }
        fences_check(c->cs, c->uid, c->lat, c->lon, &c->fenceIn, &c->fenceKnown);
    }
    if (isNew && via != 'I' && via != 'O' && contact_is_user(c) && now - lastNewBeep > 3000UL) {
        alert_sound(A_USER);
        lastNewBeep = now;
    }
    ui_dirty();
    return i;
}

static void contacts_expire(void)
{
    int i;
    DWORD now = ms_now();
    for (i = ncon - 1; i >= 0; i--)
        if (!con[i].own && con[i].via != 'I' && (long)(now - con[i].expire) > 0) contact_remove(i);
}

/* ------------------------------------------------------------------ */
/* chat                                                                 */
/* ------------------------------------------------------------------ */
void chat_add(const char *who, const char *room, const char *text)
{
    char tmp[CHATW];
    int y, mo, d, h, mi, s, i, slot;
    plat_local(&y, &mo, &d, &h, &mi, &s);
    if (room && room[0] && strcmp(room, ALLCHAT))
        sprintf(tmp, "%02d:%02d [%.30s] %.30s: ", h, mi, room, who);
    else
        sprintf(tmp, "%02d:%02d %.30s: ", h, mi, who);
    i = (int)strlen(tmp);
    for (; *text && i < CHATW - 1; text++) tmp[i++] = (*text == '\r' || *text == '\n' || *text == '\t') ? ' ' : *text;
    tmp[i] = 0;
    if (chatN < CHATLINES) slot = (chatHead + chatN++) % CHATLINES;
    else { slot = chatHead; chatHead = (chatHead + 1) % CHATLINES; }
    strcpy(chatLog[slot], tmp);
    ui_dirty();
}

const char *chat_line(int i)
{
    if (i < 0 || i >= chatN) return "";
    return chatLog[(chatHead + i) % CHATLINES];
}

static int chat_seen(const char *uid)
{
    int i;
    for (i = 0; i < 64; i++) if (!strncmp(chatSeen[i], uid, sizeof chatSeen[0] - 1)) return 1;
    scopy(chatSeen[chatSeenPos], uid, sizeof chatSeen[0]);
    chatSeenPos = (chatSeenPos + 1) % 64;
    return 0;
}

/* ------------------------------------------------------------------ */
/* CoT log: LOGS\COTyymmdd.LOG                                          */
/* ------------------------------------------------------------------ */
void cot_log(const char *dir, const char *xml, int n)
{
    char path[MAX_PATH + 24];
    FILE *f;
    int y, mo, d, h, mi, s;
    if (!cfg.logCot) return;
    plat_local(&y, &mo, &d, &h, &mi, &s);
    path_join(path, "LOGS");
    plat_mkdir(path);
    sprintf(path + strlen(path), "\\COT%02d%02d%02d.LOG", y % 100, mo, d);
    f = fopen(path, "ab");
    if (!f) return;
    fprintf(f, "%02d:%02d:%02d %s ", h, mi, s, dir);
    fwrite(xml, 1, n, f);
    fputs("\r\n", f);
    fclose(f);
}

/* ------------------------------------------------------------------ */
/* events in                                                            */
/* ------------------------------------------------------------------ */
void alert_remove(const char *uid)
{
    int i;
    for (i = 0; i < nalerts; i++) if (!strcmp(alerts[i].uid, uid)) {
        memmove(&alerts[i], &alerts[i + 1], (nalerts - i - 1) * sizeof(ALERT));
        nalerts--;
        ui_dirty();
        return;
    }
}

void handle_event(EVT *e, char via, const char *raw, int rawLen)
{
    int oi;
    if (raw) cot_log(via == 'R' ? "RADIO-RX" : "RX", raw, rawLen);
    else if (cfg.logCot) {
        char s[300];
        sprintf(s, "[protobuf] uid=%.90s type=%.30s lat=%.6f lon=%.6f cs=%.40s", e->uid, e->type, e->lat, e->lon, e->cs);
        cot_log("RX", s, (int)strlen(s));
    }
    if (!strcmp(e->type, "t-x-g-c")) {          /* TAK Server: your channels were changed elsewhere */
#ifdef DOSTAK32
        if (via == 'S') chan_refresh_soon();
#endif
        return;
    }
    if (!strcmp(e->uid, cfg.uid) || !strncmp(e->uid, cfg.uid, strlen(cfg.uid))) return;
    if (strstr(e->uid, cfg.uid) && !strncmp(e->uid, "GeoChat.", 8)) return;
    oi = contact_find(e->uid);
    if (oi >= 0 && con[oi].own) return;
    gateway_forward(e, via, raw, rawLen);
    if (!strncmp(e->type, "u-d-", 4) || !strcmp(e->type, "b-m-r") || !strcmp(e->type, "u-rb-a")) {
        shape_put(e, via);
        ui_dirty();
        return;
    }
    if (!strncmp(e->type, "b-a-o-", 6) || !strncmp(e->type, "b-a-g", 5)) {
        if (!strcmp(e->type, "b-a-o-can") || e->emergCancel) {
            alert_remove(e->uid);
            chat_add("ALERT", "", "Alert cancelled.");
        } else {
            int i;
            ALERT *a;
            for (i = 0; i < nalerts; i++) if (!strcmp(alerts[i].uid, e->uid)) break;
            if (i == nalerts) {
                if (nalerts == 16) { memmove(alerts, alerts + 1, 15 * sizeof(ALERT)); nalerts--; i = 15; }
                nalerts++;
                alerts[i].since = ms_now();
                alertsAcked = 0;
                alert_sound(A_ALERT);
            }
            a = &alerts[i];
            scopy(a->uid, e->uid, sizeof a->uid);
            a->lat = e->lat; a->lon = e->lon;
            {
                int ci = e->linkUid[0] ? contact_find(e->linkUid) : -1;
                if (ci >= 0) scopy(a->from, con[ci].cs, sizeof a->from);
                else if (e->cs[0]) {
                    char *x;
                    scopy(a->from, e->cs, sizeof a->from);
                    x = strstr(a->from, "-Alert");
                    if (x) *x = 0;
                } else scopy(a->from, "unknown", sizeof a->from);
            }
            if (e->emergency[0] && strcmp(e->emergency, "Alert")) scopy(a->kind, e->emergency, sizeof a->kind);
            else scopy(a->kind, !strcmp(e->type, "b-a-o-tbl") ? "911 Alert" : !strcmp(e->type, "b-a-o-opn") ? "In Contact" :
                                !strcmp(e->type, "b-a-o-pan") ? "Ring The Bell" : !strncmp(e->type, "b-a-g", 5) ? "Geo-fence" : "Alert",
                       sizeof a->kind);
            if (i == nalerts - 1 && ms_now() - a->since < 1000UL) {
                char t[160];
                sprintf(t, "%s from %s", a->kind, a->from);
                chat_add("!! ALERT", "", t);
            }
        }
        ui_dirty();
        return;
    }
    if (!strncmp(e->type, "b-t-f", 5)) {
        if (!strncmp(e->type, "b-t-f-", 6)) return;
        if (chat_seen(e->uid)) return;
        {
            int direct = !strcmp(e->chatRoom, cfg.callsign) || !strcmp(e->chatId, cfg.uid);
            chat_add(e->chatFrom[0] ? e->chatFrom : (e->cs[0] ? e->cs : "?"), direct ? "DM" : e->chatRoom, e->chatText);
        }
        alert_sound(A_CHAT);
        return;
    }
    if (!strncmp(e->type, "b-f-t-", 6)) {
        if (!strcmp(e->type, "b-f-t-r")) {
            char t[200];
            sprintf(t, "%.40s sent a data package (%.60s) - open it in TAK98 or ATAK.", e->fsFrom[0] ? e->fsFrom : "Someone",
                    e->fsName[0] ? e->fsName : e->fsFile);
            chat_add(APP_TITLE, "", t);
        }
        return;
    }
    if (!strcmp(e->type, "t-x-d-d")) {
        int i = e->linkUid[0] ? contact_find(e->linkUid) : -1;
        if (i >= 0 && !con[i].own) contact_remove(i);
        if (e->linkUid[0]) shape_remove_uid(e->linkUid);
        if (navOn && navUid[0] && !strcmp(navUid, e->linkUid)) navUid[0] = 0;
        ui_dirty();
        return;
    }
    if (e->type[0] == 't') return;
    contact_put(e, via);
}

/* ------------------------------------------------------------------ */
/* events out                                                           */
/* ------------------------------------------------------------------ */
static int build_sa(char *out, const char *endpoint)
{
    char t[32], s[32], cs[128], team[64], role[64], dev[96], track[96] = "";
    double lat, lon, hdg, spd;
    const char *how;
    int fresh = cfg.gps && gps_fresh();
    my_pos(&lat, &lon, &how);
    iso_now(t, 0);
    iso_now(s, cfg.interval * 3 + 30);
    xesc(cfg.callsign, cs, sizeof cs);
    xesc(cfg.team, team, sizeof team);
    xesc(cfg.role, role, sizeof role);
    xesc(cfg.device, dev, sizeof dev);
    if (fresh && gpsSpd >= 0) { gps_heading(&hdg, &spd); sprintf(track, "<track course=\"%.1f\" speed=\"%.2f\"/>", hdg, gpsSpd); }
    return sprintf(out,
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<event version=\"2.0\" uid=\"%s\" type=\"a-f-G-U-C\" time=\"%s\" start=\"%s\" stale=\"%s\" how=\"%s\">"
        "<point lat=\"%.7f\" lon=\"%.7f\" hae=\"%.1f\" ce=\"%s\" le=\"9999999.0\"/>"
        "<detail><takv device=\"%s\" platform=\"DOS TAK\" os=\"DOS\" version=\"" APP_VER "\"/>"
        "<contact callsign=\"%s\" endpoint=\"%s\"/>"
        "<uid Droid=\"%s\"/><__group name=\"%s\" role=\"%s\"/>%s</detail></event>",
        cfg.uid, t, t, s, how, lat, lon, fresh ? gpsAlt : 9999999.0, fresh ? "10.0" : "9999999.0",
        dev, cs, endpoint, cs, team, role, track);
}

void send_cot(const char *xml, int n)
{
    mesh_send_sa(xml, n);
    stream_send(xml, n);
    cot_log("TX", xml, n);
}

void send_sa_now(void)
{
    static char buf[2048];
    int n;
    char ep[40];
    if (cfg.mesh && meshOk) {
        if (myIp[0]) sprintf(ep, "%s:%d:tcp", myIp, DM_PORT); else strcpy(ep, "*:-1:stcp");
        n = build_sa(buf, ep);
        mesh_send_sa(buf, n);
    }
    n = build_sa(buf, "*:-1:stcp");
    stream_send(buf, n);
    cot_log("TX", buf, n);
    lastSa = ms_now();
}

static int build_chat(char *out, const char *text, const CONTACT *to, char *evuid)
{
    char t[32], s[32], cs[128], msg[1200], mid[40], toCs[128];
    double lat, lon;
    const char *how;
    my_pos(&lat, &lon, &how);
    iso_now(t, 0);
    iso_now(s, 86400L);
    make_guid(mid);
    xesc(cfg.callsign, cs, sizeof cs);
    xesc(text, msg, sizeof msg);
    if (!to) {
        sprintf(evuid, "GeoChat.%s." ALLCHAT ".%s", cfg.uid, mid);
        return sprintf(out,
            "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
            "<event version=\"2.0\" uid=\"%s\" type=\"b-t-f\" time=\"%s\" start=\"%s\" stale=\"%s\" how=\"h-g-i-g-o\">"
            "<point lat=\"%.7f\" lon=\"%.7f\" hae=\"9999999.0\" ce=\"9999999.0\" le=\"9999999.0\"/>"
            "<detail><__chat parent=\"RootContactGroup\" groupOwner=\"false\" messageId=\"%s\" "
            "chatroom=\"" ALLCHAT "\" id=\"" ALLCHAT "\" senderCallsign=\"%s\">"
            "<chatgrp uid0=\"%s\" uid1=\"" ALLCHAT "\" id=\"" ALLCHAT "\"/></__chat>"
            "<link uid=\"%s\" type=\"a-f-G-U-C\" relation=\"p-p\"/>"
            "<remarks source=\"BAO.F.ATAK.%s\" to=\"" ALLCHAT "\" time=\"%s\">%s</remarks>"
            "</detail></event>",
            evuid, t, t, s, lat, lon, mid, cs, cfg.uid, cfg.uid, cfg.uid, t, msg);
    }
    xesc(to->cs, toCs, sizeof toCs);
    sprintf(evuid, "GeoChat.%s.%s.%s", cfg.uid, to->uid, mid);
    return sprintf(out,
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<event version=\"2.0\" uid=\"%s\" type=\"b-t-f\" time=\"%s\" start=\"%s\" stale=\"%s\" how=\"h-g-i-g-o\">"
        "<point lat=\"%.7f\" lon=\"%.7f\" hae=\"9999999.0\" ce=\"9999999.0\" le=\"9999999.0\"/>"
        "<detail><__chat parent=\"RootContactGroup\" groupOwner=\"false\" messageId=\"%s\" "
        "chatroom=\"%s\" id=\"%s\" senderCallsign=\"%s\">"
        "<chatgrp uid0=\"%s\" uid1=\"%s\" id=\"%s\"/></__chat>"
        "<link uid=\"%s\" type=\"a-f-G-U-C\" relation=\"p-p\"/>"
        "<remarks source=\"BAO.F.ATAK.%s\" to=\"%s\" time=\"%s\">%s</remarks>"
        "<marti><dest callsign=\"%s\"/></marti>"
        "</detail></event>",
        evuid, t, t, s, lat, lon, mid, toCs, to->uid, cs, cfg.uid, to->uid, to->uid,
        cfg.uid, cfg.uid, to->uid, t, msg, toCs);
}

void send_chat(const char *text, int toIdx)
{
    static char buf[3072];
    char evuid[200];
    int n;
    CONTACT *to = (toIdx >= 0 && toIdx < ncon) ? &con[toIdx] : NULL;
    if (!text[0]) return;
    if (!(cfg.mesh && meshOk) && streamState != 2 && !radioOk) {
        ui_notice("Not connected: turn on Mesh, the radio, or connect to a server first.");
        return;
    }
    n = build_chat(buf, text, to, evuid);
    chat_seen(evuid);
    if (!to) {
        mesh_send_chat(buf, n);
        stream_send(buf, n);
        if (radioOk) radio_send_chat(evuid + strlen(evuid) - 12, NULL, text);
        chat_add(cfg.callsign, ALLCHAT, text);
    } else {
        int sent = 0;
        char room[64];
        if (to->via == 'R') {
            if (!radioOk) { ui_notice("The radio is not running."); return; }
            radio_send_chat(evuid + strlen(evuid) - 12, to->uid, text);
            sent = 1;
        }
        if (streamState == 2 && to->via == 'S') { stream_send(buf, n); sent = 1; }
        if (to->via == 'M' && to->endpoint[0] && to->endpoint[0] != '*') { dm_send(to->endpoint, buf, n); sent = 1; }
        if (!sent && to->via != 'R' && streamState == 2) { stream_send(buf, n); sent = 1; }
        if (!sent) { ui_notice("No route to that contact (it did not share a direct-message address)."); return; }
        sprintf(room, "to %.40s", to->cs);
        chat_add(cfg.callsign, room, text);
    }
    cot_log("TX", buf, n);
}

static int build_marker(char *out, const CONTACT *m)
{
    char t[32], s[32], cs[128], nm[128], rem[300];
    iso_now(t, 0);
    iso_now(s, 86400L);
    xesc(cfg.callsign, cs, sizeof cs);
    xesc(m->cs, nm, sizeof nm);
    xesc(m->remarks, rem, sizeof rem);
    return sprintf(out,
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<event version=\"2.0\" uid=\"%s\" type=\"%s\" time=\"%s\" start=\"%s\" stale=\"%s\" how=\"h-g-i-g-o\">"
        "<point lat=\"%.7f\" lon=\"%.7f\" hae=\"9999999.0\" ce=\"9999999.0\" le=\"9999999.0\"/>"
        "<detail><contact callsign=\"%s\"/><link uid=\"%s\" production_time=\"%s\" type=\"a-f-G-U-C\" "
        "parent_callsign=\"%s\" relation=\"p-p\"/><archive/><remarks>%s</remarks></detail></event>",
        m->uid, m->type, t, t, s, m->lat, m->lon, nm, cfg.uid, t, cs, rem);
}

static int build_delete(char *out, const char *uid, double lat, double lon)
{
    char t[32], s[32], g[40];
    iso_now(t, 0);
    iso_now(s, 60);
    make_guid(g);
    return sprintf(out,
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<event version=\"2.0\" uid=\"%s\" type=\"t-x-d-d\" time=\"%s\" start=\"%s\" stale=\"%s\" how=\"h-g-i-g-o\">"
        "<point lat=\"%.7f\" lon=\"%.7f\" hae=\"9999999.0\" ce=\"9999999.0\" le=\"9999999.0\"/>"
        "<detail><link uid=\"%s\" relation=\"none\" type=\"none\"/><__forcedelete/></detail></event>",
        g, t, t, s, lat, lon, uid);
}

static void send_alert(int cancel)
{
    static char buf[2048];
    char t[32], s[32], cs[128], typeAttr[80];
    double lat, lon;
    const char *how;
    int n;
    my_pos(&lat, &lon, &how);
    iso_now(t, 0);
    iso_now(s, 120);
    xesc(cfg.callsign, cs, sizeof cs);
    if (cancel) strcpy(typeAttr, "cancel=\"true\"");
    else sprintf(typeAttr, "type=\"%s\"", emergencyKind);
    n = sprintf(buf,
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<event version=\"2.0\" uid=\"%s-9-1-1\" type=\"%s\" time=\"%s\" start=\"%s\" stale=\"%s\" how=\"%s\">"
        "<point lat=\"%.7f\" lon=\"%.7f\" hae=\"9999999.0\" ce=\"9999999.0\" le=\"9999999.0\"/>"
        "<detail><link uid=\"%s\" type=\"a-f-G-U-C\" relation=\"p-p\"/><contact callsign=\"%s-Alert\"/>"
        "<emergency %s>%s</emergency></detail></event>",
        cfg.uid, cancel ? "b-a-o-can" : emergencyType, t, t, s, how, lat, lon, cfg.uid, cs, typeAttr, cs);
    send_cot(buf, n);
    radio_send_alert(cfg.uid, cfg.callsign, cancel ? "b-a-o-can" : emergencyType, lat, lon);
    lastAlert = ms_now();
}

void alert_start(const char *kind, const char *type)
{
    scopy(emergencyKind, kind, sizeof emergencyKind);
    scopy(emergencyType, type, sizeof emergencyType);
    emergencyOn = 1;
    send_alert(0);
    chat_add(cfg.callsign, "", "*** ALERT SENT ***");
    diag("alert sent: %s", kind);
    ui_dirty();
}

void alert_cancel(void)
{
    if (!emergencyOn) return;
    send_alert(1);
    emergencyOn = 0;
    chat_add(cfg.callsign, "", "Alert cancelled.");
    ui_dirty();
}

/* ------------------------------------------------------------------ */
/* own markers (MARKERS.TXT)                                            */
/* ------------------------------------------------------------------ */
static void markers_save(void)
{
    char path[MAX_PATH + 16];
    FILE *f;
    int i;
    path_join(path, "MARKERS.TXT");
    f = fopen(path, "w");
    if (!f) return;
    for (i = 0; i < ncon; i++) if (con[i].own)
        fprintf(f, "%s|%s|%.7f|%.7f|%s|%s|\n", con[i].uid, con[i].type, con[i].lat, con[i].lon, con[i].cs, con[i].remarks);
    fclose(f);
}

static void markers_load(void)
{
    char path[MAX_PATH + 16], line[600];
    FILE *f;
    path_join(path, "MARKERS.TXT");
    f = fopen(path, "r");
    if (!f) return;
    while (fgets(line, sizeof line, f) && ncon < MAXC) {
        char *fld[7], *p = line;
        int n = 0;
        CONTACT *c;
        fld[n++] = p;
        while (*p && n < 7) { if (*p == '|') { *p = 0; fld[n++] = p + 1; } p++; }
        if (n < 5) continue;
        p = fld[n - 1] + strlen(fld[n - 1]);
        while (p > fld[n - 1] && (p[-1] == '\n' || p[-1] == '\r')) *--p = 0;
        c = &con[ncon++];
        memset(c, 0, sizeof *c);
        scopy(c->uid, fld[0], sizeof c->uid);
        scopy(c->type, fld[1], sizeof c->type);
        c->lat = atof(fld[2]); c->lon = atof(fld[3]);
        scopy(c->cs, fld[4], sizeof c->cs);
        if (n > 5) scopy(c->remarks, fld[5], sizeof c->remarks);
        c->own = 1; c->via = 'O';
        c->seen = ms_now();
        c->stale = c->expire = c->seen + 0x7FFFFFFFUL;
        markerSeq++;
    }
    fclose(f);
}

void markers_resend(void)
{
    static char buf[2048];
    int i;
    for (i = 0; i < ncon; i++) if (con[i].own) {
        con[i].seen = ms_now();
        send_cot(buf, build_marker(buf, &con[i]));
    }
    shapes_resend();
    lastResend = ms_now();
}

void drop_marker(double lat, double lon, const char *type, const char *name)
{
    static char buf[2048];
    CONTACT *c;
    char g[40], nm[48];
    const char *pre = !strcmp(type, "a-h-G") ? "H" : !strcmp(type, "a-h-G-E-V") ? "HV" : !strcmp(type, "a-u-G") ? "U" :
                      !strcmp(type, "a-n-G") ? "N" : !strcmp(type, "a-f-G") ? "F" : "WP";
    if (ncon >= MAXC) { ui_notice("Contact list is full."); return; }
    if (name && name[0]) scopy(nm, name, sizeof nm);
    else sprintf(nm, "%s-%d", pre, markerSeq + 1);
    markerSeq++;
    c = &con[ncon++];
    memset(c, 0, sizeof *c);
    make_guid(g);
    sprintf(c->uid, "%s-M-%.8s", cfg.uid, g);
    scopy(c->type, type, sizeof c->type);
    scopy(c->cs, nm, sizeof c->cs);
    c->lat = lat; c->lon = lon;
    c->own = 1; c->via = 'O';
    c->seen = ms_now();
    c->stale = c->expire = c->seen + 0x7FFFFFFFUL;
    send_cot(buf, build_marker(buf, c));
    radio_send_marker(c);
    markers_save();
    diag("marker dropped: %s (%s)", c->cs, c->type);
    ui_dirty();
}

void delete_own_marker(const char *uid)
{
    static char buf[1024];
    int i = contact_find(uid);
    if (i < 0 || !con[i].own) return;
    send_cot(buf, build_delete(buf, uid, con[i].lat, con[i].lon));
    radio_send_delete(uid);
    contact_remove(i);
    markers_save();
}

/* ------------------------------------------------------------------ */
/* navigation target                                                    */
/* ------------------------------------------------------------------ */
void nav_set(double lat, double lon, const char *name, const char *uid)
{
    navOn = 1; navLat = lat; navLon = lon;
    scopy(navName, name ? name : "point", sizeof navName);
    scopy(navUid, uid ? uid : "", sizeof navUid);
    ui_dirty();
}
void nav_clear(void) { navOn = 0; navUid[0] = 0; ui_dirty(); }

/* ------------------------------------------------------------------ */
/* overlays (32-bit: KML/KMZ/CoT files/data packages)                   */
/* ------------------------------------------------------------------ */
#ifdef DOSTAK32
static void ov_add(void *ctx, const OVITEM *it)
{
    (void)ctx;
    if (novs >= MAXOV) return;
    ovs[novs].it = *it;
    ovs[novs].it.pts = (double *)malloc(it->npts * 2 * sizeof(double));
    if (!ovs[novs].it.pts) return;
    memcpy(ovs[novs].it.pts, it->pts, it->npts * 2 * sizeof(double));
    novs++;
}

static void ov_cot(void *ctx, const char *xml)
{
    static EVT e;
    (void)ctx;
    if (parse_xml_event(xml, &e) && e.haspt && e.type[0] != 't' && strncmp(e.type, "b-t-f", 5)) contact_put(&e, 'I');
}

int import_file(const char *path, char *msg)
{
    int len, n;
    unsigned char *d = read_file(path, &len);
    msg[0] = 0;
    if (!d) { strcpy(msg, "could not read the file"); return -1; }
    n = ov_load_buffer(path, d, len, ov_add, ov_cot, NULL);
    free(d);
    sprintf(msg, "%d item(s)", n);
    ui_dirty();
    return n;
}
#else
int import_file(const char *path, char *msg) { (void)path; strcpy(msg, "map overlays need the 32-bit DOS TAK"); return -1; }
#endif

void overlays_clear(void)
{
    int i;
    for (i = 0; i < novs; i++) free(ovs[i].it.pts);
    novs = 0;
    for (i = ncon - 1; i >= 0; i--) if (con[i].via == 'I') contact_remove(i);
    ui_dirty();
}

/* ------------------------------------------------------------------ */
/* drawings and geofences                                               */
/* ------------------------------------------------------------------ */
static int fenceGen = 1;
int fence_generation(void) { return fenceGen; }
const char *SHCOLN[] = { "Red", "Orange", "Yellow", "Green", "Cyan", "Blue", "Magenta", "White", "Black", NULL };
const unsigned long SHCOLV[] = { RGBV(255,0,0), RGBV(255,140,0), RGBV(255,255,0), RGBV(0,200,0), RGBV(0,255,255),
                                 RGBV(0,0,255), RGBV(255,0,255), RGBV(255,255,255), RGBV(0,0,0) };

int shape_find(const char *uid)
{
    int i;
    for (i = 0; i < nshapes; i++) if (!strcmp(shapes[i].uid, uid)) return i;
    return -1;
}

static void shape_free(int i)
{
    if (shapes[i].fence) fenceGen++;
    free(shapes[i].pts);
    memmove(&shapes[i], &shapes[i + 1], (nshapes - i - 1) * sizeof(SHAPE));
    nshapes--;
}

void shape_remove_uid(const char *uid)
{
    int i = shape_find(uid);
    if (i >= 0 && !shapes[i].own) shape_free(i);
}

int shape_put(const EVT *e, char via)
{
    int i = shape_find(e->uid), kind, n = e->nsp;
    SHAPE *s;
    DWORD now = ms_now();
    long st = e->staleSecs;
    double pts[4];
    if (!strncmp(e->type, "u-d-c", 5) || e->hasEllipse) { kind = SH_CIRCLE; if (!e->haspt || e->ellMajor <= 0) return -1; }
    else if (!strcmp(e->type, "u-rb-a") && e->hasRB && e->haspt) {
        kind = SH_LINE;
        pts[0] = e->lat; pts[1] = e->lon;
        dest_point(e->lat, e->lon, e->rbBearing, e->rbRange / 1000.0, &pts[2], &pts[3]);
        n = 2;
    } else {
        if (n < 2) return -1;
        kind = !strcmp(e->type, "u-d-r") ? SH_POLY : SH_LINE;
        if (kind == SH_LINE && n > 2 && fabs(e->spts[0] - e->spts[(n - 1) * 2]) < 1e-7 &&
            fabs(e->spts[1] - e->spts[(n - 1) * 2 + 1]) < 1e-7) kind = SH_POLY;
    }
    if (i < 0) {
        if (nshapes >= MAXSH) return -1;
        i = nshapes++;
        memset(&shapes[i], 0, sizeof shapes[i]);
        scopy(shapes[i].uid, e->uid, sizeof shapes[i].uid);
    } else if (shapes[i].own) return i;
    s = &shapes[i];
    free(s->pts);
    s->pts = NULL;
    s->npts = 0;
    s->kind = kind;
    scopy(s->type, e->type, sizeof s->type);
    scopy(s->name, e->cs, sizeof s->name);
    if (kind == SH_CIRCLE) { s->clat = e->lat; s->clon = e->lon; s->radius = e->ellMajor; }
    else {
        const double *src = (!strcmp(e->type, "u-rb-a") && e->hasRB) ? pts : e->spts;
        s->pts = (double *)malloc(n * 2 * sizeof(double));
        if (s->pts) { memcpy(s->pts, src, n * 2 * sizeof(double)); s->npts = n; }
    }
    s->stroke = e->hasStroke ? (e->stroke & 0xFFFFFFUL) : RGBV(255, 140, 0);
    s->hasFill = e->hasFill && ((e->fill >> 24) & 0xFF) > 0 && kind != SH_LINE;
    s->fill = e->fill & 0xFFFFFFUL;
    s->width = e->strokeW > 0 ? (int)(e->strokeW + 0.5) : 3;
    if (s->width > 8) s->width = 8;
    if (st < 60) st = 60;
    if (st > 86400L * 20) st = 86400L * 20;
    s->stale = now + (DWORD)st * 1000UL;
    s->via = via;
    return i;
}

void shapes_expire(void)
{
    int i;
    DWORD now = ms_now();
    for (i = nshapes - 1; i >= 0; i--)
        if (!shapes[i].own && !shapes[i].fence && (long)(now - shapes[i].stale) > 0) { shape_free(i); ui_dirty(); }
}

static int build_shape(char *out, int max, const SHAPE *sh)
{
    char t[32], s[32], cs[128], nm[160], fill[64] = "";
    int n, k;
#ifdef DOSTAK32
    if (!strcmp(sh->type, "b-m-r") && sh->npts >= 2) {     /* ATAK route: linked waypoints */
        ROUTE r;
        iso_now(t, 0);
        iso_now(s, 86400L);
        if (!route_from_points(&r, sh->pts, sh->npts, NULL, sh->name)) { route_free(&r); return -1; }
        n = route_cot(&r, sh->uid, cfg.uid, cfg.callsign, t, s, cfg.routeDriving, out, max);
        route_free(&r);
        return n;
    }
#endif
    double lat = sh->kind == SH_CIRCLE ? sh->clat : sh->pts[0], lon = sh->kind == SH_CIRCLE ? sh->clon : sh->pts[1];
    iso_now(t, 0);
    iso_now(s, 86400L);
    xesc(cfg.callsign, cs, sizeof cs);
    xesc(sh->name, nm, sizeof nm);
    if (sh->kind != SH_CIRCLE && sh->npts > 0) {
        double a = 0, b = 0;
        for (k = 0; k < sh->npts; k++) { a += sh->pts[k * 2]; b += sh->pts[k * 2 + 1]; }
        lat = a / sh->npts; lon = b / sh->npts;
    }
    n = sprintf(out,
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<event version=\"2.0\" uid=\"%s\" type=\"%s\" time=\"%s\" start=\"%s\" stale=\"%s\" how=\"h-e\">"
        "<point lat=\"%.7f\" lon=\"%.7f\" hae=\"9999999.0\" ce=\"9999999.0\" le=\"9999999.0\"/><detail>",
        sh->uid, sh->type, t, t, s, lat, lon);
    if (sh->kind == SH_CIRCLE)
        n += sprintf(out + n, "<shape><ellipse major=\"%.1f\" minor=\"%.1f\" angle=\"360\"/></shape>", sh->radius, sh->radius);
    else {
        for (k = 0; k < sh->npts && n < max - 600; k++)
            n += sprintf(out + n, "<link point=\"%.7f,%.7f,0\"/>", sh->pts[k * 2], sh->pts[k * 2 + 1]);
        if (sh->kind == SH_POLY && strcmp(sh->type, "u-d-r") && n < max - 600)
            n += sprintf(out + n, "<link point=\"%.7f,%.7f,0\"/>", sh->pts[0], sh->pts[1]);
    }
    if (sh->hasFill) sprintf(fill, "<fillColor value=\"%ld\"/>", (long)(0x60000000UL | (sh->fill & 0xFFFFFFUL)));
    n += sprintf(out + n,
        "<strokeColor value=\"%ld\"/><strokeWeight value=\"%d.0\"/>%s"
        "<contact callsign=\"%s\"/><remarks/><archive/><labels_on value=\"true\"/>"
        "<creator uid=\"%s\" callsign=\"%s\" time=\"%s\" type=\"a-f-G-U-C\"/>"
        "<link uid=\"%s\" type=\"a-f-G-U-C\" parent_callsign=\"%s\" relation=\"p-p\"/></detail></event>",
        (long)(0xFF000000UL | (sh->stroke & 0xFFFFFFUL)), sh->width, fill, nm, cfg.uid, cs, t, cfg.uid, cs);
    return n;
}

void shapes_resend(void)
{
    static char buf[BIGBUF];
    int i, n;
    for (i = 0; i < nshapes; i++) if (shapes[i].own && (n = build_shape(buf, sizeof buf, &shapes[i])) > 0) send_cot(buf, n);
}

void shapes_save(void)
{
    char path[MAX_PATH + 16];
    FILE *f;
    int i, k;
    path_join(path, "SHAPES.TXT");
    f = fopen(path, "w");
    if (!f) return;
    for (i = 0; i < nshapes; i++) {
        SHAPE *s = &shapes[i];
        if (!s->own) continue;
        fprintf(f, "%s|%s|%s|%lu|%lu|%d|%d|%d|%.1f|%.7f|%.7f|%d|", s->uid, s->type, s->name,
                s->stroke, s->fill, s->hasFill | (s->kind == SH_POLY ? 2 : 0), s->width, s->fence, s->radius,
                s->clat, s->clon, s->npts);
        for (k = 0; k < s->npts; k++) fprintf(f, "%s%.7f,%.7f", k ? ";" : "", s->pts[k * 2], s->pts[k * 2 + 1]);
        fprintf(f, "\n");
    }
    fclose(f);
}

void shapes_load(void)
{
    char path[MAX_PATH + 16];
    static char line[BIGBUF];
    FILE *f;
    path_join(path, "SHAPES.TXT");
    f = fopen(path, "r");
    if (!f) return;
    while (fgets(line, sizeof line, f) && nshapes < MAXSH) {
        char *fl[13], *p = line;
        int n = 0, k;
        SHAPE *s;
        fl[n++] = p;
        while (*p && n < 13) { if (*p == '|') { *p = 0; fl[n++] = p + 1; } p++; }
        if (n < 13) continue;
        s = &shapes[nshapes];
        memset(s, 0, sizeof *s);
        scopy(s->uid, fl[0], sizeof s->uid);
        scopy(s->type, fl[1], sizeof s->type);
        scopy(s->name, fl[2], sizeof s->name);
        s->stroke = strtoul(fl[3], NULL, 10);
        s->fill = strtoul(fl[4], NULL, 10);
        s->hasFill = atoi(fl[5]); s->width = atoi(fl[6]); s->fence = atoi(fl[7]);
        s->radius = atof(fl[8]); s->clat = atof(fl[9]); s->clon = atof(fl[10]);
        s->npts = atoi(fl[11]);
        s->kind = !strncmp(s->type, "u-d-c", 5) ? SH_CIRCLE : (!strcmp(s->type, "u-d-r") || (s->hasFill & 2)) ? SH_POLY : SH_LINE;
        if (s->hasFill & 2) s->hasFill &= 1;
        if (s->npts > 0) {
            s->pts = (double *)malloc(s->npts * 2 * sizeof(double));
            p = fl[12];
            for (k = 0; s->pts && k < s->npts && *p; k++) {
                char *e;
                s->pts[k * 2] = pdouble(p, &e);
                p = e + (*e == ',' ? 1 : 0);
                s->pts[k * 2 + 1] = pdouble(p, &e);
                p = e + (*e == ';' ? 1 : 0);
            }
            s->npts = k;
        }
        s->own = 1; s->via = 'O';
        s->stale = ms_now() + 0x7FFFFFFFUL;
        nshapes++;
    }
    fclose(f);
}

void shapes_finish(int mode, const double *pts, int n, const char *name, unsigned long color, int fill, int fence)
{
    static char buf[BIGBUF];
    SHAPE *s;
    char g[40];
    int len, kind = (mode == 1 || mode == 5) ? SH_LINE : mode == 4 ? SH_CIRCLE : SH_POLY;
    if (nshapes >= MAXSH) { ui_notice("Too many drawings - delete some first."); return; }
    if ((kind == SH_LINE && n < 2) || (mode == 2 && n < 3) || ((mode == 3 || mode == 4) && n < 2)) return;
    s = &shapes[nshapes];
    memset(s, 0, sizeof *s);
    make_guid(g);
    sprintf(s->uid, "%s-D-%.8s", cfg.uid, g);
    scopy(s->name, name && name[0] ? name : "Drawing", sizeof s->name);
    s->kind = kind;
    s->stroke = color;
    s->fill = color;
    s->hasFill = fill && kind != SH_LINE;
    s->width = 3;
    s->own = 1; s->via = 'O';
    s->fence = fence && kind != SH_LINE;
    if (s->fence) fenceGen++;
    s->stale = ms_now() + 0x7FFFFFFFUL;
    if (mode == 4) {
        double km, b;
        strcpy(s->type, "u-d-c-c");
        s->clat = pts[0]; s->clon = pts[1];
        dist_brg(pts[0], pts[1], pts[2], pts[3], &km, &b);
        s->radius = km * 1000.0;
        if (s->radius < 1) return;
    } else if (mode == 3) {
        strcpy(s->type, "u-d-r");
        s->pts = (double *)malloc(8 * sizeof(double));
        if (!s->pts) return;
        s->pts[0] = pts[0]; s->pts[1] = pts[1];
        s->pts[2] = pts[0]; s->pts[3] = pts[3];
        s->pts[4] = pts[2]; s->pts[5] = pts[3];
        s->pts[6] = pts[2]; s->pts[7] = pts[1];
        s->npts = 4;
    } else {
        strcpy(s->type, mode == 5 ? "b-m-r" : "u-d-f");
        s->pts = (double *)malloc(n * 2 * sizeof(double));
        if (!s->pts) return;
        memcpy(s->pts, pts, n * 2 * sizeof(double));
        s->npts = n;
    }
    nshapes++;
    len = build_shape(buf, sizeof buf, s);
    if (len > 0) send_cot(buf, len);
    shapes_save();
    diag("drawing sent: %s (%s, %d points)", s->name, s->type, s->npts);
    if (s->fence) chat_add(APP_TITLE, "", "Geofence alerts are on for this drawing.");
    ui_dirty();
}

void shape_delete_own(const char *uid)
{
    static char buf[1024];
    int i = shape_find(uid), n;
    double lat, lon;
    if (i < 0) return;
    if (shapes[i].own) {
        lat = shapes[i].kind == SH_CIRCLE ? shapes[i].clat : shapes[i].pts[0];
        lon = shapes[i].kind == SH_CIRCLE ? shapes[i].clon : shapes[i].pts[1];
        n = build_delete(buf, uid, lat, lon);
        send_cot(buf, n);
    }
    shape_free(i);
    shapes_save();
    ui_dirty();
}

void shape_toggle_fence(const char *uid)
{
    int i = shape_find(uid);
    char t[160];
    if (i < 0 || shapes[i].kind == SH_LINE) return;
    shapes[i].fence = !shapes[i].fence;
    fenceGen++;
    if (shapes[i].own) shapes_save();
    sprintf(t, "Geofence alerts %s for \"%.60s\".", shapes[i].fence ? "ON" : "OFF", shapes[i].name);
    chat_add(APP_TITLE, "", t);
    if (!cfg.geofence && shapes[i].fence) chat_add(APP_TITLE, "", "Note: turn on geofence alerts in Settings.");
    ui_dirty();
}

void fences_check(const char *who, const char *uid, double lat, double lon, unsigned *in, unsigned *known)
{
    int i, bit = 0;
    if (!cfg.geofence) return;
    for (i = 0; i < nshapes && bit < 16; i++) {
        SHAPE *s = &shapes[i];
        int inside;
        unsigned mask;
        if (!s->fence) continue;
        mask = 1u << bit++;
        if (s->kind == SH_CIRCLE) {
            double km, b;
            dist_brg(s->clat, s->clon, lat, lon, &km, &b);
            inside = km * 1000.0 <= s->radius;
        } else inside = s->npts >= 3 && point_in_poly(lat, lon, s->pts, s->npts);
        if ((*known & mask) && (((*in & mask) != 0) != inside)) {
            char t[200];
            ALERT *a;
            sprintf(t, "%.40s %s %.60s", who, inside ? "entered" : "left", s->name);
            chat_add("GEOFENCE", "", t);
            diag("geofence: %s", t);
            alert_sound(A_FENCE);
            if (nalerts == 16) { memmove(alerts, alerts + 1, 15 * sizeof(ALERT)); nalerts--; }
            a = &alerts[nalerts++];
            memset(a, 0, sizeof *a);
            sprintf(a->uid, "fence-%.40s-%d", uid, i);
            scopy(a->from, who, sizeof a->from);
            sprintf(a->kind, "%s %.30s", inside ? "Entered" : "Left", s->name);
            a->lat = lat; a->lon = lon;
            a->since = ms_now();
            alertsAcked = 0;
        }
        if (inside) *in |= mask; else *in &= ~mask;
        *known |= mask;
    }
}

/* ------------------------------------------------------------------ */
/* packet radio: KISS TNC on serial slot 1                              */
/* ------------------------------------------------------------------ */
static KISSDEC kd;
static char rseen[48][48];
static int rseenPos;
static DWORD rLastSa;
static long rxFrames, txFrames;
static char rErr[80];

static int callsign_ok(const char *c)
{
    int letters = 0, digits = 0;
    for (; *c && *c != '-'; c++) {
        if ((*c >= 'A' && *c <= 'Z') || (*c >= 'a' && *c <= 'z')) letters++;
        else if (*c >= '0' && *c <= '9') digits++;
        else return 0;
    }
    return letters >= 2 && digits >= 1 && letters + digits <= 6;
}

void radio_stop(void) { ser_close(1); radioOk = 0; }

void radio_start(void)
{
    radio_stop();
    rErr[0] = 0;
    if (!cfg.radioOn) return;
    if (cfg.gps && !stricmp(cfg.radioCom, cfg.com)) { strcpy(rErr, "same COM port as the GPS"); diag("radio: %s", rErr); return; }
    if (cfg.radioHam && !callsign_ok(cfg.radioCall)) { strcpy(rErr, "amateur mode needs your callsign"); diag("radio: %s", rErr); return; }
    if (!ser_open(1, cfg.radioCom, cfg.radioBaud)) { sprintf(rErr, "%s will not open", cfg.radioCom); diag("radio: %s", rErr); return; }
    if (cfg.radioKissInit) {
        static const char init[] = "\r\r\rKISS ON\rRESTART\r";
        unsigned char junk[256];
        ser_write(1, (const unsigned char *)init, sizeof init - 1);
        plat_delay(800);
        while (ser_read(1, junk, sizeof junk) > 0) ;
    }
    memset(&kd, 0, sizeof kd);
    radioOk = 1;
    rLastSa = 0;
    diag("radio: %s open at %d baud, %s mode, %s format", cfg.radioCom, cfg.radioBaud,
         cfg.radioHam ? "amateur" : "government", cfg.radioFormat ? "CoT XML" : "compact");
}

static void radio_send_text(const char *info)
{
    static unsigned char frame[1400];
    char src[16];
    int n, len = (int)strlen(info);
    if (!radioOk) return;
    if (len > 600) len = 600;
    scopy(src, cfg.radioCall[0] ? cfg.radioCall : "DOSTAK", sizeof src);
    n = kiss_frame(src, cfg.radioDest[0] ? cfg.radioDest : "TAK", cfg.radioPath, (const unsigned char *)info, len, frame, sizeof frame);
    if (n <= 0) return;
    if (ser_write(1, frame, n) != n) { diag("radio: write failed"); return; }
    txFrames++;
    if (cfg.logCot) cot_log("RADIO-TX", info, len);
}

static void rclean(const char *in, char *out, int n)
{
    int i = 0;
    for (; *in && i < n - 1; in++) out[i++] = (*in == '|' || *in == '\r' || *in == '\n') ? '/' : *in;
    out[i] = 0;
}

void radio_send_sa(void)
{
    char t[300], cs[48], team[24], role[24];
    double lat, lon, hdg, spd;
    const char *how;
    if (!radioOk) return;
    my_pos(&lat, &lon, &how);
    rclean(cfg.callsign, cs, sizeof cs);
    rclean(cfg.team, team, sizeof team);
    rclean(cfg.role, role, sizeof role);
    if (cfg.radioFormat) {
        static char xml[1024];
        char tm[32], st[32];
        iso_now(tm, 0); iso_now(st, (long)cfg.radioInterval * 3);
        sprintf(xml, "<event version=\"2.0\" uid=\"%s\" type=\"a-f-G-U-C\" time=\"%s\" start=\"%s\" stale=\"%s\" how=\"%s\">"
                     "<point lat=\"%.6f\" lon=\"%.6f\" hae=\"9999999\" ce=\"9999999\" le=\"9999999\"/>"
                     "<detail><contact callsign=\"%s\"/><__group name=\"%s\" role=\"%s\"/></detail></event>",
                cfg.uid, tm, tm, st, how, lat, lon, cs, team, role);
        radio_send_text(xml);
    } else {
        if (gps_heading(&hdg, &spd) && spd >= 0)
            sprintf(t, "T98S|%s|%s|%.5f|%.5f|%s|%s|%.0f|%.1f", cfg.uid, cs, lat, lon, team, role, hdg, spd);
        else
            sprintf(t, "T98S|%s|%s|%.5f|%.5f|%s|%s||", cfg.uid, cs, lat, lon, team, role);
        radio_send_text(t);
    }
    rLastSa = ms_now();
}

void radio_send_chat(const char *msgid, const char *toUid, const char *text)
{
    char t[400], cs[48], tx[260];
    if (!radioOk) return;
    rclean(cfg.callsign, cs, sizeof cs);
    rclean(text, tx, sizeof tx);
    sprintf(t, "T98C|%.20s|%s|%s|%s|%s", msgid, cfg.uid, cs, toUid && toUid[0] ? toUid : "*", tx);
    radio_send_text(t);
}

void radio_send_marker(const CONTACT *m)
{
    char t[300], nm[60];
    if (!radioOk) return;
    rclean(m->cs, nm, sizeof nm);
    sprintf(t, "T98M|%s|%s|%.5f|%.5f|%s|%s", m->uid, m->type, m->lat, m->lon, nm, cfg.uid);
    radio_send_text(t);
}

void radio_send_alert(const char *uid, const char *callsign, const char *type, double lat, double lon)
{
    char t[260], cs[48];
    if (!radioOk) return;
    rclean(callsign, cs, sizeof cs);
    sprintf(t, "T98A|%.80s|%s|%s|%.5f|%.5f", uid, cs, type, lat, lon);
    radio_send_text(t);
}

void radio_send_delete(const char *uid)
{
    char t[160];
    if (!radioOk) return;
    sprintf(t, "T98D|%s", uid);
    radio_send_text(t);
}

static int rseen_before(const char *key)
{
    int i;
    for (i = 0; i < 48; i++) if (!strcmp(rseen[i], key)) return 1;
    scopy(rseen[rseenPos], key, sizeof rseen[0]);
    rseenPos = (rseenPos + 1) % 48;
    return 0;
}

void radio_poll(void)
{
    unsigned char b[256], *frame;
    int got, i, flen;
    static EVT e;
    if (!radioOk) return;
    if (cfg.radioInterval > 0 && ms_now() - rLastSa > (DWORD)cfg.radioInterval * 1000UL) radio_send_sa();
    while ((got = ser_read(1, b, sizeof b)) > 0) {
        for (i = 0; i < got; i++) {
            if (kiss_feed(&kd, b[i], &frame, &flen)) {
                char src[16], dst[16], mid[48], key[64];
                const unsigned char *info;
                int il;
                if (!ax25_parse(frame, flen, src, dst, &info, &il)) continue;
                rxFrames++;
                if (!radio_parse((const char *)info, il, &e, mid, sizeof mid)) continue;
                sprintf(key, "%.40s|%.20s", e.uid, mid[0] ? mid : "");
                if (!strncmp(e.type, "a-", 2)) sprintf(key, "%.30s|%.5f|%.5f", e.uid, e.lat, e.lon);
                if (rseen_before(key)) continue;
                handle_event(&e, 'R', (const char *)info, il);
            }
        }
    }
}

void radio_status(char *out)
{
    if (!cfg.radioOn) { out[0] = 0; return; }
    if (!radioOk) sprintf(out, "Radio: %s", rErr[0] ? rErr : "off");
    else sprintf(out, "Radio %s rx %ld tx %ld", cfg.radioCom, rxFrames, txFrames);
}

/* ------------------------------------------------------------------ */
/* gateway: mesh <-> server <-> radio                                   */
/* ------------------------------------------------------------------ */
static unsigned long gwSeen[128];
static int gwPos;

static int gw_dup(unsigned long key)
{
    int i;
    for (i = 0; i < 128; i++) if (gwSeen[i] == key) return 1;
    gwSeen[gwPos] = key;
    gwPos = (gwPos + 1) % 128;
    return 0;
}

static int gw_build(const EVT *e, char *out)
{
    char t[32], s[32], cs[128], team[64], role[64], txt[1200], from[128], room[160];
    iso_now(t, 0);
    iso_now(s, e->staleSecs > 0 ? e->staleSecs : 300);
    xesc(e->cs, cs, sizeof cs);
    if (!strcmp(e->type, "b-t-f")) {
        xesc(e->chatText, txt, sizeof txt);
        xesc(e->chatFrom, from, sizeof from);
        xesc(e->chatRoom[0] ? e->chatRoom : ALLCHAT, room, sizeof room);
        return sprintf(out,
            "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
            "<event version=\"2.0\" uid=\"%s\" type=\"b-t-f\" time=\"%s\" start=\"%s\" stale=\"%s\" how=\"h-g-i-g-o\">"
            "<point lat=\"0\" lon=\"0\" hae=\"9999999.0\" ce=\"9999999.0\" le=\"9999999.0\"/>"
            "<detail><__chat parent=\"RootContactGroup\" groupOwner=\"false\" chatroom=\"%s\" id=\"%s\" senderCallsign=\"%s\"/>"
            "<remarks to=\"%s\">%s</remarks></detail></event>",
            e->uid, t, t, s, room, e->chatId[0] ? e->chatId : room, from, room, txt);
    }
    xesc(e->team, team, sizeof team);
    xesc(e->role, role, sizeof role);
    return sprintf(out,
        "<?xml version=\"1.0\" encoding=\"UTF-8\" standalone=\"yes\"?>"
        "<event version=\"2.0\" uid=\"%s\" type=\"%s\" time=\"%s\" start=\"%s\" stale=\"%s\" how=\"%s\">"
        "<point lat=\"%.7f\" lon=\"%.7f\" hae=\"9999999.0\" ce=\"9999999.0\" le=\"9999999.0\"/>"
        "<detail><contact callsign=\"%s\"/>%s%s%s%s%s</detail></event>",
        e->uid, e->type, t, t, s, e->how[0] ? e->how : "m-g", e->lat, e->lon, cs,
        e->team[0] ? "<__group name=\"" : "", e->team[0] ? team : "", e->team[0] ? "\" role=\"" : "",
        e->team[0] ? role : "", e->team[0] ? "\"/>" : "");
}

void gateway_forward(const EVT *e, char via, const char *raw, int rawLen)
{
    static char buf[BIGBUF / 2];
    int n, person;
    unsigned long key;
    if (!cfg.gateway) return;
    person = !strncmp(e->type, "a-f-G-U-C", 9) || !strncmp(e->type, "b-t-f", 5) || !strncmp(e->type, "b-a-", 4) ||
             !strcmp(e->type, "t-x-d-d") || e->linkUid[0] || !strncmp(e->type, "u-d-", 4) || !strcmp(e->type, "b-m-r");
    if (!person && !cfg.gatewayAll) return;
    if (!strncmp(e->type, "b-f-t-", 6)) return;
    key = crc32_buf((const unsigned char *)e->uid, (int)strlen(e->uid)) ^ (unsigned long)(e->lat * 1e5) ^ ((unsigned long)(e->lon * 1e5) << 7);
    if (raw && rawLen > 0) key ^= crc32_buf((const unsigned char *)raw, rawLen > 4096 ? 4096 : rawLen);
    if (gw_dup(key)) return;
    if (raw && rawLen > 6 && rawLen < (int)sizeof buf - 1 && raw[0] == '<' && strstr(raw, "<event")) {
        memcpy(buf, raw, rawLen); buf[rawLen] = 0; n = rawLen;
    } else if (strlen(e->chatText) < BIGBUF / 4) {
        n = gw_build(e, buf);
        if (n <= 0) return;
    } else return;
    if ((via == 'M' || via == 'R') && streamState == 2) stream_send(buf, n);
    if ((via == 'S' || via == 'R') && cfg.mesh) {
        if (!strncmp(e->type, "b-t-f", 5)) mesh_send_chat(buf, n); else mesh_send_sa(buf, n);
    }
    if ((via == 'S' || via == 'M') && radioOk) {
        if (!strcmp(e->type, "b-t-f") && (!e->chatRoom[0] || !strcmp(e->chatRoom, ALLCHAT))) {
            char mid[24], txt[300];
            sprintf(mid, "g%08lx", key);
            sprintf(txt, "%.40s: %.240s", e->chatFrom, e->chatText);
            radio_send_chat(mid, NULL, txt);
        } else if (!strncmp(e->type, "b-a-o-", 6)) {
            char who[48], *x;
            scopy(who, e->cs, sizeof who);
            x = strstr(who, "-Alert");
            if (x) *x = 0;
            radio_send_alert(e->linkUid[0] ? e->linkUid : e->uid, who, e->type, e->lat, e->lon);
        }
    }
}

/* ------------------------------------------------------------------ */
/* lifecycle                                                            */
/* ------------------------------------------------------------------ */
void core_start(void)
{
    markers_load();
    shapes_load();
    gps_restart();
    radio_start();
    lastSa = 0;
    lastResend = ms_now();
    diag("%s %s started, uid %s", APP_TITLE, APP_VER, cfg.uid);
}

void core_poll(void)
{
    DWORD now = ms_now();
    if (gps_poll() > 0) {
        if (cfg.geofence) {
            int g = fence_generation();
            if (selfFenceGen != g) { selfFenceGen = g; selfFenceIn = selfFenceKnown = 0; }
            fences_check(cfg.callsign, cfg.uid, gpsLat, gpsLon, &selfFenceIn, &selfFenceKnown);
        }
        ui_dirty();
    }
    radio_poll();
    if (now - lastSa > (DWORD)cfg.interval * 1000UL || lastSa == 0) send_sa_now();
    if (emergencyOn && now - lastAlert > 30000UL) send_alert(0);
    if (now - lastResend > 300000UL) markers_resend();
    if (now - lastExpire > 5000UL) { contacts_expire(); shapes_expire(); lastExpire = now; ui_dirty(); }
    {
        static DWORD lastRep;
        if (nalerts && !alertsAcked && cfg.alertRepeat && now - lastRep > 10000UL) { lastRep = now; alert_sound(A_ALERT); }
    }
#ifdef DOSTAK32
    chan_poll();
#endif
}

void core_stop(void)
{
    if (emergencyOn) alert_cancel();
    radio_stop();
    ser_close(0);
    cfg_save();
}

/* ------------------------------------------------------------------ */
/* contact list columns                                                 */
/* ------------------------------------------------------------------ */
const char *const LC_NAME[LC_COUNT] = { "Callsign", "Team", "Range", "Brg", "Age", "Speed", "Course", "Grid", "Via", "Type" };
const char *const LC_KEY[LC_COUNT]  = { "cs", "team", "range", "brg", "age", "spd", "crs", "grid", "via", "type" };

int list_cols(int text, int *f)
{
    const char *p = cfg.listCols[0] ? cfg.listCols : text ? "cs,team,range,brg,age,via,type" : "cs,range,brg";
    int n = 0, k, seen[LC_COUNT], hasCs = 0;
    memset(seen, 0, sizeof seen);
    while (*p && n < LC_COUNT) {
        char key[12];
        int l = 0;
        while (*p == ',' || *p == ' ') p++;
        while (*p && *p != ',' && *p != ':' && l < 11) key[l++] = *p++;
        key[l] = 0;
        while (*p && *p != ',') p++;                  /* skip ":width" (TAK98 style) */
        for (k = 0; k < LC_COUNT; k++)
            if (!strcmp(key, LC_KEY[k]) && !seen[k]) { seen[k] = 1; f[n++] = k; if (k == LC_CS) hasCs = 1; break; }
    }
    if (!hasCs) {                                     /* the callsign column can't be hidden */
        for (k = n; k > 0; k--) f[k] = f[k - 1];
        f[0] = LC_CS; n++;
    }
    return n;
}

void list_col_text(int f, const CONTACT *c, double la, double lo, char *out, int n)
{
    char t[48];
    double km, br;
    t[0] = 0;
    switch (f) {
    case LC_CS: scopy(t, c->cs, sizeof t); break;
    case LC_TEAM:
        if (c->own) strcpy(t, "marker");
        else if (c->team[0]) scopy(t, c->team, sizeof t);
        else if (c->type[0] == 'a' && c->type[1] == '-')
            strcpy(t, c->type[2] == 'h' ? "HOSTILE" : c->type[2] == 'n' ? "neutral" : c->type[2] == 'u' ? "unknown" : "friend");
        else scopy(t, !strncmp(c->type, "b-m-p", 5) ? "waypoint" : c->type, sizeof t);
        break;
    case LC_RANGE: dist_brg(la, lo, c->lat, c->lon, &km, &br); fmt_dist(km, cfg.miles, t); break;
    case LC_BRG: dist_brg(la, lo, c->lat, c->lon, &km, &br); sprintf(t, "%03.0f", br); break;
    case LC_AGE: {
        DWORD s = (ms_now() - c->seen) / 1000UL;
        if (c->own) strcpy(t, "mine");
        else if (c->via == 'I') strcpy(t, "file");
        else if (s < 60) sprintf(t, "%lus", s);
        else if (s < 3600) sprintf(t, "%lum", s / 60);
        else sprintf(t, "%luh", s / 3600);
        break; }
    case LC_SPEED:
        if (c->hastrack) sprintf(t, "%.0f%s", cfg.miles ? c->speed * 2.23694 : c->speed * 3.6, cfg.miles ? "mph" : "kmh");
        else strcpy(t, "-");
        break;
    case LC_COURSE: if (c->hastrack) sprintf(t, "%03.0f", c->course); else strcpy(t, "-"); break;
    case LC_GRID: to_mgrs(c->lat, c->lon, t); break;
    case LC_VIA:
        strcpy(t, c->via == 'M' ? "mesh" : c->via == 'S' ? "srv" : c->via == 'R' ? "radio" : c->via == 'I' ? "file" : "own");
        break;
    case LC_TYPE: scopy(t, c->type, sizeof t); break;
    }
    scopy(out, t, n);
}
