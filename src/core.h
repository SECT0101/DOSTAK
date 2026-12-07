/* DOS TAK - shared TAK logic (both builds): settings, contacts, chat, alerts, drawings, CoT in/out */
#ifndef CORE_H
#define CORE_H
#include "dosplat.h"

#define SA_GROUP    "239.2.3.1"
#define SA_PORT     6969
#define CHAT_GROUP  "224.10.10.1"
#define CHAT_PORT   17012
#define DM_PORT     4242
#define ALLCHAT     "All Chat Rooms"

#ifdef DOSTAK32
#define MAXC        400
#define TRAIL_SELF  1500
#define TRAIL_OTHER 120
#define MAXSH       200
#define CHATLINES   300
#else
#define MAXC        40
#define TRAIL_SELF  0
#define TRAIL_OTHER 0
#define MAXSH       12
#define CHATLINES   60
#endif
#ifdef DOSTAK32
#define BIGBUF      12288
#define CHATW       160
#define MAXOV       64
#else
#define BIGBUF      3072
#define CHATW       100
#define MAXOV       1
#endif

/* colors are 0x00RRGGBB */
#define RGBV(r, g, b) (((unsigned long)(r) << 16) | ((unsigned long)(g) << 8) | (unsigned long)(b))
#define R_OF(c) ((int)(((c) >> 16) & 0xFF))
#define G_OF(c) ((int)(((c) >> 8) & 0xFF))
#define B_OF(c) ((int)((c) & 0xFF))

typedef struct {
    char   callsign[40], team[20], role[24], uid[48], device[40];
    int    mesh, tcp, tls, port, gps, baud, interval, miles;
    char   host[128], com[8];
    double lat, lon;
    char   caFile[MAX_PATH], certFile[MAX_PATH], keyFile[MAX_PATH];
    int    verifyName, insecure;
    int    layer, tileMode, hydro;
    int    sounds, logCot, night, follow, trackUp, rings, trails, removeMin, bigButtons;
    int    zoom;
    double cLat, cLon;
    int    gpsClock, gateway, gatewayAll, geofence;
    int    radioOn, radioBaud, radioHam, radioInterval, radioFormat, radioKissInit;
    char   radioCom[8], radioCall[16], radioDest[12], radioPath[40];
    int    utcOffMin;          /* local time minus UTC, minutes */
    int    listW, chatH, showList, showChat;
    int    apiPort;            /* TAK Server HTTPS API (channels), normally 8443 */
    int    theme;              /* map screen: 0 light, 1 dark (night mode overrides) */
    int    listTab;            /* 0 contacts (TAK users), 1 map items */
    int    mapLabels;          /* names on the map: 0 all, 1 auto (no overlaps), 2 off */
    char   listCols[96];       /* contact list columns in order, e.g. "cs,range,brg"; empty = default */
#define A_USER  0              /* alert kinds: new TAK user, chat, emergency, geofence */
#define A_CHAT  1
#define A_ALERT 2
#define A_FENCE 3
#define A_COUNT 4
    int    snd[A_COUNT];       /* this alert makes a sound */
    char   tone[A_COUNT][16];  /* which speaker tone (one of TONES) */
    char   fenceWho[24];       /* "TAK users only" / "Users and map items" */
    int    alertRepeat;        /* repeat the emergency tone until acknowledged */
    int    routeMode;          /* 0 automatic (online, else offline), 1 online only, 2 offline only */
    char   routeServer[160], mapDataServer[160];
    int    routeDriving;       /* routes I draw: driving (1) or on foot (0) */
} CONFIG;

typedef struct {
    char   uid[96], type[40], cs[48], team[20], role[24], endpoint[48], remarks[128];
    double lat, lon, course, speed;
    int    hastrack;
    DWORD  seen, stale, expire;
    char   via;               /* 'M' mesh, 'S' server, 'R' radio, 'I' imported, 'O' own marker */
    int    own;
    unsigned long color;
    int    hasColor;
    unsigned fenceIn, fenceKnown;
    int    fenceGen;
    double *trail;
    int    tn, tpos;
} CONTACT;

/* contact list columns (both screens): which fields, in which order */
enum { LC_CS, LC_TEAM, LC_RANGE, LC_BRG, LC_AGE, LC_SPEED, LC_COURSE, LC_GRID, LC_VIA, LC_TYPE, LC_COUNT };
extern const char *const LC_NAME[LC_COUNT];
extern const char *const LC_KEY[LC_COUNT];
int  list_cols(int text, int *f);       /* shown fields in display order (Callsign always in); returns how many */
void list_col_text(int f, const CONTACT *c, double la, double lo, char *out, int n);

typedef struct {
    char   uid[96], from[48], kind[48];
    double lat, lon;
    DWORD  since;
} ALERT;

#define SH_LINE   0
#define SH_POLY   1
#define SH_CIRCLE 2
typedef struct {
    char   uid[96], type[24], name[64];
    int    kind, npts, width, hasFill, own, fence;
    double *pts;
    double clat, clon, radius;
    unsigned long stroke, fill;
    DWORD  stale;
    char   via;
} SHAPE;

typedef struct { OVITEM it; } OVERLAY;

extern CONFIG cfg;
extern char iniPath[MAX_PATH];
extern CONTACT con[MAXC];
extern int ncon;
extern char selUid[96];
extern ALERT alerts[16];
extern int nalerts, alertsAcked;
extern SHAPE shapes[MAXSH];
extern int nshapes;
extern double *selfTrail;
extern int selfTn, selfTpos;
extern int emergencyOn;
extern char emergencyKind[32], emergencyType[16];
extern char chatLog[CHATLINES][CHATW];
extern int chatN, chatHead;            /* ring: oldest at chatHead when full */
extern int gpsSats, gpsHave;
extern double gpsLat, gpsLon, gpsAlt, gpsSpd, gpsCrs;
extern OVERLAY ovs[MAXOV];
extern int novs;
extern int navOn;
extern double navLat, navLon;
extern char navName[48], navUid[96];

/* core.c */
void   cfg_load(void);
void   cfg_save(void);
void   core_start(void);                 /* after net_init */
void   core_poll(void);                  /* GPS, timers, expiry, SA */
void   core_stop(void);
void   my_pos(double *lat, double *lon, const char **how);
int    gps_fresh(void);
int    gps_heading(double *hdg, double *spd);
int    contact_find(const char *uid);
void   contact_remove(int i);
void   chat_add(const char *who, const char *room, const char *text);
const char *chat_line(int i);            /* 0 = oldest */
void   iso_now(char *out, long addSecs);
void   handle_event(EVT *e, char via, const char *raw, int rawLen);
void   send_cot(const char *xml, int n);
void   send_sa_now(void);
void   send_chat(const char *text, int toIdx);     /* toIdx < 0 = All Chat Rooms */
void   alert_start(const char *kind, const char *type);
void   alert_cancel(void);
void   alert_remove(const char *uid);
void   drop_marker(double lat, double lon, const char *type, const char *name);
void   delete_own_marker(const char *uid);
void   markers_resend(void);
unsigned long team_color(const char *t);
void   cot_log(const char *dir, const char *xml, int n);
void   gps_restart(void);
void   nav_set(double lat, double lon, const char *name, const char *uid);
void   nav_clear(void);
int    import_file(const char *path, char *msg);
void   overlays_clear(void);
void   gateway_forward(const EVT *e, char via, const char *raw, int rawLen);
extern const char *TEAMS[];
extern const char *ROLES[];

/* shapes */
int    shape_put(const EVT *e, char via);
void   shape_remove_uid(const char *uid);
int    shape_find(const char *uid);
void   shapes_expire(void);
void   shapes_finish(int mode, const double *pts, int n, const char *name, unsigned long color, int fill, int fence);
void   shapes_resend(void);
void   shapes_load(void);
void   shapes_save(void);
void   shape_delete_own(const char *uid);
void   shape_toggle_fence(const char *uid);
int    fence_generation(void);
void   fences_check(const char *who, const char *uid, double lat, double lon, unsigned *in, unsigned *known);
extern const char *SHCOLN[];
extern const unsigned long SHCOLV[];

/* radio (core radio glue, radio.c does the framing) */
extern int radioOk;
void   radio_start(void);
void   radio_stop(void);
void   radio_poll(void);
void   radio_send_sa(void);
void   radio_send_chat(const char *msgid, const char *toUid, const char *text);
void   radio_send_marker(const CONTACT *m);
void   radio_send_alert(const char *uid, const char *callsign, const char *type, double lat, double lon);
void   radio_send_delete(const char *uid);
void   radio_status(char *out);

int    contact_is_user(const CONTACT *c);   /* TAK user (Contacts) or map item */
void   alert_sound(int kind);
extern const char *TONES[];        /* speaker tone names, for settings */
extern const char *FENCEWHO[];

/* dnet.c */
extern int netOk, meshOk, streamState;   /* streamState: 0 down, 1 connecting, 2 up */
extern char streamErr[160], myIp[20], netMsg[200];
int    net_init(void);
void   net_poll(void);
void   net_stop(void);
void   net_restart(void);                /* settings changed */
void   mesh_send_sa(const char *d, int n);
void   mesh_send_chat(const char *d, int n);
void   stream_send(const char *d, int n);
void   dm_send(const char *endpoint, const char *xml, int n);

#define ROUTE_SERVER_DEFAULT   "https://router.project-osrm.org"
#define MAPDATA_SERVER_DEFAULT "https://overpass.private.coffee/api/interpreter"
#define MAPDATA_SERVER_OLD     "https://overpass-api.de/api/interpreter"
#ifdef DOSTAK32
#include "route.h"
/* rt32.c: road directions, following routes */
typedef struct { int next, leg; double toNext, off, left, legDist, legBrg; } RTSTATE;
extern ROUTE rtAct;
extern int routeOn;
extern RTSTATE rtState;
void   rt_route_to(double lat, double lon, const char *name);
void   rt_follow_points(const double *pts, int n, const char *name);
void   rt_stop(void);
void   rt_tick(void);
int    rt_download(int region, const char *name, double s, double w, double n, double e, char *msg, int msgn);
void   ui_busy(const char *t);           /* show a message now (ui32.c) */
/* chan.c: TAK Server channels (groups) over HTTPS with the client certificate */
#define MAXCHAN 64
extern CHANINFO chans[MAXCHAN];
extern int nchans, chansKnown;
void   chan_refresh_soon(void);          /* fetch the list at the next poll */
void   chan_poll(void);
int    chan_fetch(char *err, int errn);  /* blocking; 1 = ok */
int    chan_apply(char *err, int errn);  /* send chans[].active; blocking; 1 = ok */
void   chan_status(char *out);           /* "CH 3/5" or "" */
void   cert_expiry_check(void);
#endif

/* provided by the screen (ui16.c / ui32.c) */
void   ui_dirty(void);                   /* something changed: redraw soon */
void   ui_notice(const char *msg);       /* one-line status message */
#endif
