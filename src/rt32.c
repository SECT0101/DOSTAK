/* DOS TAK (32-bit) - road directions (online / offline) and following routes. Routing itself: route.c, roaddl.c.
   DOS runs one thing at a time, so routing and downloads pause the screen briefly. */
#include "core.h"
#include "ui.h"

ROUTE  rtAct;
int    routeOn;
RTSTATE rtState;
static DWORD lastReroute, offSince, lastTick;
static int arrived, legIdx;

static void roads_dir(char *out) { path_join(out, "ROADS\\"); }

static void arrive_tone(void) { if (cfg.sounds) snd_pattern(5); }     /* "High triple" */

static int compute(double la2, double lo2, ROUTE *r, char *err, int errn)
{
    double la1, lo1;
    const char *how;
    char e1[160] = "", e2[160] = "", dir[MAX_PATH + 8];
    int ok = 0;
    my_pos(&la1, &lo1, &how);
    if (cfg.routeMode != 2) ok = osrm_fetch(cfg.routeServer, la1, lo1, la2, lo2, r, e1, sizeof e1);
    if (!ok && cfg.routeMode != 1) {
        roads_dir(dir);
        if (!roads_loaded()) roads_load_dir(dir, e2, sizeof e2);
        if (roads_loaded()) { memset(r, 0, sizeof *r); ok = roads_route(la1, lo1, la2, lo2, r, e2, sizeof e2); }
    }
    if (!ok) {
        if (cfg.routeMode == 0) _snprintf(err, errn, "online: %.70s; offline: %.70s", e1, e2);
        else scopy(err, cfg.routeMode == 1 ? e1 : e2, errn);
        err[errn - 1] = 0;
    }
    return ok;
}

static void fmt_time(double s, char *out)
{
    long m = (long)(s / 60 + 0.5);
    if (m < 60) sprintf(out, "%ld min", m < 1 ? 1L : m);
    else sprintf(out, "%ld h %02ld min", m / 60, m % 60);
}

void rt_route_to(double lat, double lon, const char *name)
{
    ROUTE r;
    char err[300], t[240], d[24], tm[24];
    ui_busy("Finding a route...");
    memset(&r, 0, sizeof r);
    if (!compute(lat, lon, &r, err, sizeof err)) {
        sprintf(t, "No route: %.200s", err);
        chat_add(APP_TITLE, "", t);
        ui_notice(t);
        route_free(&r);
        return;
    }
    route_free(&rtAct);
    rtAct = r;
    scopy(rtAct.destName, name && name[0] ? name : "point", sizeof rtAct.destName);
    scopy(rtAct.name, rtAct.destName, sizeof rtAct.name);
    rtAct.destLat = lat; rtAct.destLon = lon;
    routeOn = 1; arrived = 0; offSince = 0; legIdx = 0;
    if (navOn) nav_clear();
    fmt_dist(rtAct.totalM / 1000.0, cfg.miles, d);
    fmt_time(rtAct.totalS, tm);
    sprintf(t, "Route to %.30s: %s, about %s (%s). F11 > Directions for the turns.", rtAct.destName, d, tm, rtAct.source);
    chat_add(APP_TITLE, "", t);
    ui_notice(t);
    diag("route %s: %.0f m, %d steps, %s", rtAct.destName, rtAct.totalM, rtAct.nsteps, rtAct.source);
    ui_dirty();
}

void rt_follow_points(const double *pts, int n, const char *name)
{
    char t[160], d[24];
    double la, lo, best = 1e18, km, b;
    const char *how;
    int i;
    if (n < 2) return;
    route_free(&rtAct);
    if (!route_from_points(&rtAct, pts, n, NULL, name)) { route_free(&rtAct); return; }
    rtAct.destLat = pts[(n - 1) * 2]; rtAct.destLon = pts[(n - 1) * 2 + 1];
    scopy(rtAct.destName, name, sizeof rtAct.destName);
    routeOn = 1; arrived = 0; legIdx = 0;
    my_pos(&la, &lo, &how);
    for (i = 0; i < n; i++) { dist_brg(la, lo, pts[i * 2], pts[i * 2 + 1], &km, &b); if (km < best) { best = km; legIdx = i; } }
    if (legIdx < n - 1 && legIdx > 0) legIdx++;
    else if (legIdx == 0 && best * 1000 < 40) legIdx = 1;
    if (navOn) nav_clear();
    fmt_dist(rtAct.totalM / 1000.0, cfg.miles, d);
    sprintf(t, "Following %.30s: %d points, %s.", name, n, d);
    chat_add(APP_TITLE, "", t);
    ui_dirty();
}

void rt_stop(void)
{
    routeOn = 0;
    route_free(&rtAct);
    memset(&rtState, 0, sizeof rtState);
    ui_dirty();
}

/* once a second from the main loop */
void rt_tick(void)
{
    double la, lo, hdg, spd;
    const char *how;
    int moving;
    if (!routeOn || ms_now() - lastTick < 1000UL) return;
    lastTick = ms_now();
    my_pos(&la, &lo, &how);
    moving = gps_heading(&hdg, &spd);
    route_follow(&rtAct, la, lo, &rtState.next, &rtState.toNext, &rtState.off, &rtState.left);
    if (rtAct.kind == RT_LEGS) {
        double km, b;
        dist_brg(la, lo, rtAct.wp[legIdx].lat, rtAct.wp[legIdx].lon, &km, &b);
        if (km * 1000 < 30 && legIdx < rtAct.nwp - 1) {
            char t[120];
            sprintf(t, "Reached %.30s. Next: %.30s.", rtAct.wp[legIdx].name, rtAct.wp[legIdx + 1].name);
            chat_add(APP_TITLE, "", t);
            arrive_tone();
            legIdx++;
            dist_brg(la, lo, rtAct.wp[legIdx].lat, rtAct.wp[legIdx].lon, &km, &b);
        }
        rtState.leg = legIdx; rtState.legDist = km * 1000; rtState.legBrg = b;
        if (legIdx == rtAct.nwp - 1 && km * 1000 < 30 && !arrived) { arrived = 1; arrive_tone(); chat_add(APP_TITLE, "", "Arrived at the end of the route."); }
        ui_dirty();
        return;
    }
    if (rtState.left < 30 && !arrived) { arrived = 1; arrive_tone(); chat_add(APP_TITLE, "", "Arrived at the destination."); }
    if (rtState.off > 80 && moving && !arrived) {
        if (!offSince) offSince = ms_now();
        if (ms_now() - offSince > 10000UL && ms_now() - lastReroute > 30000UL) {
            ROUTE r;
            char err[300];
            lastReroute = ms_now();
            ui_busy("Off the route - finding a new one...");
            memset(&r, 0, sizeof r);
            if (compute(rtAct.destLat, rtAct.destLon, &r, err, sizeof err)) {
                char keep[48];
                double dla = rtAct.destLat, dlo = rtAct.destLon;
                scopy(keep, rtAct.destName, sizeof keep);
                route_free(&rtAct);
                rtAct = r;
                rtAct.destLat = dla; rtAct.destLon = dlo;
                scopy(rtAct.destName, keep, sizeof rtAct.destName);
                chat_add(APP_TITLE, "", "New route found.");
            } else { route_free(&r); chat_add(APP_TITLE, "", "Could not reroute."); }
            offSince = 0;
        }
    } else offSince = 0;
    ui_dirty();
}

/* F11 > Download road data. region: 0 = all roads in the box, 1 = main roads for a named region */
static void dl_progress(const char *t) { ui_busy(t); }

int rt_download(int region, const char *name, double s, double w, double n, double e, char *msg, int msgn)
{
    char dir[MAX_PATH + 8], err[300] = "";
    int files;
    roads_dir(dir);
    {
        char dd[MAX_PATH + 8];
        scopy(dd, dir, sizeof dd);
        dd[strlen(dd) - 1] = 0;
        plat_mkdir(dd);
    }
    roads_unload();
    files = roads_download(cfg.mapDataServer, dir, 0, region ? name : "", s, w, n, e, dl_progress, err, sizeof err);
    if (files > 0) _snprintf(msg, msgn, "Road data: %d file%s saved in ROADS.%s%.120s", files, files == 1 ? "" : "s", err[0] ? " Stopped early: " : "", err);
    else _snprintf(msg, msgn, "Road data download failed: %.250s", err[0] ? err : "no road data");
    msg[msgn - 1] = 0;
    diag("%s", msg);
    return files;
}
