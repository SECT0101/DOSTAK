/* DOS TAK 32-bit - map tiles: USGS The National Map over HTTPS (or your own tile server),
   memory cache, disk cache TILES\layer\z\x\y.T (8.3 names), bulk download for offline use */
#include "core.h"
#include "gfx.h"
#include "tiles32.h"

unsigned char *stbi_load_from_memory(const unsigned char *b, int len, int *x, int *y, int *comp, int req);
void stbi_image_free(void *p);

static const char *SERVICE[] = { "USGSTopo", "USGSImageryOnly", "None", "USGSShadedReliefOnly", "USGSHydroCached" };
static const char *DIRN[] = { "TOPO", "IMAGERY", "NONE", "RELIEF", "HYDRO" };
#define DIRECT_FMT "https://basemap.nationalmap.gov/arcgis/rest/services/%s/MapServer/tile/%d/%d/%d"

char tileUrl[200];                 /* custom template with {layer} {z} {x} {y} */
static char tileErr[100];
static long fetched, fromDisk, failed;

const char *layer_label(int l)
{
    static const char *L[] = { "USGS Topo", "USGS Imagery", "No map (grid)", "USGS Shaded Relief", "Hydrography" };
    return (l >= 0 && l < 5) ? L[l] : "?";
}

/* ---------------- memory cache ---------------- */
#define CACHE_N 40
typedef struct { int layer, z, x, y; } TKEY;
typedef struct { TKEY k; TILE t; int state; DWORD used, failedAt; } CENTRY;   /* state 0 empty, 1 ok, 2 missing, 3 failed */
static CENTRY *cache;

static int keq(const TKEY *a, const TKEY *b) { return a->layer == b->layer && a->z == b->z && a->x == b->x && a->y == b->y; }

static CENTRY *cache_find(const TKEY *k)
{
    int i;
    for (i = 0; i < CACHE_N; i++) if (cache[i].state && keq(&cache[i].k, k)) return &cache[i];
    return NULL;
}

static CENTRY *cache_slot(const TKEY *k)
{
    int i, best = 0;
    for (i = 0; i < CACHE_N; i++) {
        if (!cache[i].state) { best = i; break; }
        if ((long)(cache[i].used - cache[best].used) < 0) best = i;
    }
    if (cache[best].t.alpha) { free(cache[best].t.alpha); cache[best].t.alpha = NULL; }
    cache[best].k = *k;
    cache[best].state = 0;
    return &cache[best];
}

/* ---------------- queue ---------------- */
#define QMAX 96
static TKEY queue[QMAX];
static int qn;

static void enqueue(const TKEY *k)
{
    int i;
    for (i = 0; i < qn; i++) if (keq(&queue[i], k)) return;
    if (qn == QMAX) { memmove(queue, queue + 1, (QMAX - 1) * sizeof(TKEY)); qn--; }
    queue[qn++] = *k;
}

void tiles_clear_queue(void) { qn = 0; }

/* ---------------- disk ---------------- */
static void tile_path(const TKEY *k, char *p, int mk)
{
    path_join(p, "TILES");
    if (mk) plat_mkdir(p);
    sprintf(p + strlen(p), "\\%s", DIRN[k->layer]);
    if (mk) plat_mkdir(p);
    sprintf(p + strlen(p), "\\%d", k->z);
    if (mk) plat_mkdir(p);
    sprintf(p + strlen(p), "\\%d", k->x);
    if (mk) plat_mkdir(p);
}

static int decode_into(CENTRY *c, const unsigned char *d, int n)
{
    int w, h, comp, i;
    unsigned char *px = stbi_load_from_memory(d, n, &w, &h, &comp, 4);
    if (!px) return 0;
    if (w != 256 || h != 256) { stbi_image_free(px); return 0; }
    if (c->k.layer == LAYER_HYDRO) {
        c->t.alpha = (unsigned char *)malloc(65536);
        if (!c->t.alpha) { stbi_image_free(px); return 0; }
    }
    for (i = 0; i < 65536; i++) {
        c->t.px[i] = RGB565(px[i * 4], px[i * 4 + 1], px[i * 4 + 2]);
        if (c->t.alpha) c->t.alpha[i] = px[i * 4 + 3];
    }
    stbi_image_free(px);
    return 1;
}

static int load_disk(CENTRY *c)
{
    char p[MAX_PATH + 64];
    unsigned char *d;
    int n;
    tile_path(&c->k, p, 0);
    sprintf(p + strlen(p), "\\%d.NO", c->k.y);
    if (plat_exists(p)) { c->state = 2; return 1; }
    p[strlen(p) - 3] = 0;
    strcat(p, ".T");
    d = read_file(p, &n);
    if (!d) return 0;
    if (decode_into(c, d, n)) { c->state = 1; fromDisk++; }
    else { remove(p); c->state = 0; }
    free(d);
    return c->state != 0;
}

static void save_disk(const TKEY *k, const unsigned char *d, int n, int missing)
{
    char p[MAX_PATH + 64];
    FILE *f;
    tile_path(k, p, 1);
    sprintf(p + strlen(p), missing ? "\\%d.NO" : "\\%d.T", k->y);
    f = fopen(p, "wb");
    if (!f) return;
    if (!missing && n) fwrite(d, 1, n, f);
    fclose(f);
}

/* ---------------- network ---------------- */
static CONN *hc;
static char hcHost[128];
static int hcPort, hcTls;

static void build_url(const TKEY *k, char *url)
{
    if (cfg.tileMode == 1 && tileUrl[0]) {
        const char *s = tileUrl;
        char *o = url;
        while (*s && o - url < 380) {
            if (!strncmp(s, "{layer}", 7)) { o += sprintf(o, "%s", SERVICE[k->layer]); s += 7; }
            else if (!strncmp(s, "{z}", 3)) { o += sprintf(o, "%d", k->z); s += 3; }
            else if (!strncmp(s, "{x}", 3)) { o += sprintf(o, "%d", k->x); s += 3; }
            else if (!strncmp(s, "{y}", 3)) { o += sprintf(o, "%d", k->y); s += 3; }
            else *o++ = *s++;
        }
        *o = 0;
    } else sprintf(url, DIRECT_FMT, SERVICE[k->layer], k->z, k->y, k->x);
}

/* returns HTTP status, -1 on network failure */
static int fetch(const char *url, unsigned char **body, int *blen)
{
    char host[128], path[400];
    int tls, port, st, ka, attempt;
    if (!url_split(url, &tls, host, sizeof host, &port, path, sizeof path)) { strcpy(tileErr, "bad tile URL"); return -1; }
    for (attempt = 0; attempt < 2; attempt++) {
        if (hc && (strcmp(hcHost, host) || hcPort != port || hcTls != tls)) { conn_close(hc); hc = NULL; }
        if (!hc) {
            CONNOPT o;
            char err[100];
            memset(&o, 0, sizeof o);
            o.tls = tls; o.verifyName = 1; o.connectTimeoutMs = 10000;
            hc = conn_open(host, port, &o, err, sizeof err);
            if (!hc) { scopy(tileErr, err, sizeof tileErr); return -1; }
            scopy(hcHost, host, sizeof hcHost); hcPort = port; hcTls = tls;
        }
        st = http_get(hc, host, path, body, blen, &ka);
        if (st < 0) { conn_close(hc); hc = NULL; strcpy(tileErr, "connection lost"); continue; }
        if (!ka) { conn_close(hc); hc = NULL; }
        return st;
    }
    return -1;
}

static int fetch_tile(const TKEY *k, CENTRY *c)
{
    char url[420];
    unsigned char *body = NULL;
    int blen = 0, st;
    if (!netOk || cfg.tileMode == 2) return 0;
    build_url(k, url);
    st = fetch(url, &body, &blen);
    if (st == 200 && body && blen > 0) {
        int ok = 1;
        if (c) ok = decode_into(c, body, blen);
        if (ok) { save_disk(k, body, blen, 0); if (c) c->state = 1; fetched++; tileErr[0] = 0; }
        else { if (c) c->state = 3; failed++; strcpy(tileErr, "bad image from server"); }
        free(body);
        return ok;
    }
    free(body);
    if (st == 404 || st == 400) { save_disk(k, NULL, 0, 1); if (c) c->state = 2; return 1; }
    if (st > 0) sprintf(tileErr, "server said %d", st);
    if (c) { c->state = 3; c->failedAt = ms_now(); }
    failed++;
    return 0;
}

/* ---------------- public ---------------- */
const TILE *tile_get(int layer, int z, int x, int y, int request)
{
    TKEY k;
    CENTRY *c;
    if (!cache) {
        cache = (CENTRY *)calloc(CACHE_N, sizeof(CENTRY));
        if (!cache) return NULL;
    }
    k.layer = layer; k.z = z; k.x = x; k.y = y;
    c = cache_find(&k);
    if (c) {
        c->used = ms_now();
        if (c->state == 1) return &c->t;
        if (c->state == 3 && request && ms_now() - c->failedAt > 30000UL) { c->state = 0; enqueue(&k); }
        return NULL;
    }
    if (request) enqueue(&k);
    return NULL;
}

static double bN, bS, bW, bE;
static int bZ0, bZ1, bZ, bLayer, bHydro, bRun;
static long bX, bY, bX0, bX1, bY1, bDone, bTotal, bFailed;
static int *bList;                      /* list mode (tiles along a route): z,x,y triples */
static long bListN, bListI;

static void bulk_range(int z, long *x0, long *x1, long *y0, long *y1)
{
    double wx, wy;
    merc_world(bN, bW, z, &wx, &wy); *x0 = (long)(wx / 256); *y0 = (long)(wy / 256);
    merc_world(bS, bE, z, &wx, &wy); *x1 = (long)(wx / 256); *y1 = (long)(wy / 256);
}

long bulk_count(double n, double s, double w, double e, int z0, int z1)
{
    long total = 0, x0, x1, y0, y1;
    int z;
    double oN = bN, oS = bS, oW = bW, oE = bE;
    bN = n; bS = s; bW = w; bE = e;
    for (z = z0; z <= z1; z++) { bulk_range(z, &x0, &x1, &y0, &y1); total += (x1 - x0 + 1) * (y1 - y0 + 1); }
    bN = oN; bS = oS; bW = oW; bE = oE;
    return total;
}

/* tiles along a route: list = z,x,y triples (malloc'd; freed here) */
void bulk_start_list(int layer, int hydro, int *list, long n)
{
    free(bList);
    bList = list; bListN = n; bListI = 0; bLayer = layer; bHydro = hydro;
    bTotal = n * (hydro ? 2 : 1);
    bDone = bFailed = 0;
    bRun = n > 0;
    diag("route map download: %s, %ld tiles", layer_label(layer), bTotal);
}

void bulk_start(int layer, int hydro, double n, double s, double w, double e, int z0, int z1)
{
    long y0;
    free(bList); bList = NULL; bListN = 0;
    bN = n; bS = s; bW = w; bE = e; bZ0 = z0; bZ1 = z1; bLayer = layer; bHydro = hydro;
    bTotal = bulk_count(n, s, w, e, z0, z1) * (hydro ? 2 : 1);
    bDone = bFailed = 0;
    bZ = z0;
    bulk_range(bZ, &bX0, &bX1, &y0, &bY1);
    bX = bX0; bY = y0;
    bRun = 1;
    diag("bulk download: %s, zoom %d-%d, %ld tiles", layer_label(layer), z0, z1, bTotal);
}

void bulk_cancel(void) { bRun = 0; }
int  bulk_running(void) { return bRun; }
void bulk_progress(long *done, long *total, long *fails) { *done = bDone; *total = bTotal; *fails = bFailed; }

static void bulk_step(void)
{
    int pass;
    if (bList) {
        if (bListI >= bListN) { bRun = 0; diag("route map download done: %ld tiles, %ld failed", bDone, bFailed); ui_dirty(); return; }
        bZ = bList[bListI * 3]; bX = bList[bListI * 3 + 1]; bY = bList[bListI * 3 + 2];
    }
    for (pass = 0; pass < (bHydro ? 2 : 1); pass++) {
        TKEY k;
        char p[MAX_PATH + 64];
        k.layer = pass ? LAYER_HYDRO : bLayer; k.z = bZ; k.x = (int)bX; k.y = (int)bY;
        tile_path(&k, p, 0);
        sprintf(p + strlen(p), "\\%ld.T", bY);
        if (!plat_exists(p)) {
            p[strlen(p) - 2] = 0; strcat(p, ".NO");
            if (!plat_exists(p) && !fetch_tile(&k, NULL)) bFailed++;
        }
        bDone++;
    }
    if (bList) { bListI++; return; }
    if (++bY > bY1) {
        long y0, x1;
        bulk_range(bZ, &bX0, &x1, &y0, &bY1);
        bY = y0;
        if (++bX > x1) {
            if (++bZ > bZ1) { bRun = 0; diag("bulk download done: %ld tiles, %ld failed", bDone, bFailed); ui_dirty(); return; }
            bulk_range(bZ, &bX0, &x1, &y0, &bY1);
            bX = bX0; bY = y0;
        }
    }
}

/* one network fetch (or several disk loads) per call; returns 1 if something new arrived */
int tiles_poll(void)
{
    int got = 0, disk = 0;
    if (!cache) return 0;
    while (qn > 0) {
        TKEY k = queue[qn - 1];                 /* newest first: what the map just asked for */
        CENTRY *c;
        qn--;
        if (cache_find(&k)) continue;
        c = cache_slot(&k);
        c->used = ms_now();
        if (load_disk(c)) { got = 1; if (++disk >= 6) return got; continue; }
        if (k.layer == 2 || cfg.tileMode == 2 || !netOk) { c->state = 3; c->failedAt = ms_now(); continue; }
        fetch_tile(&k, c);
        return 1;
    }
    if (bRun && netOk) { bulk_step(); if ((bDone & 15) == 0) ui_dirty(); }
    return got;
}

void tiles_status(char *out)
{
    if (bRun) sprintf(out, "Downloading map: %ld of %ld", bDone, bTotal);
    else if (tileErr[0] && cfg.tileMode != 2) sprintf(out, "Map: %s", tileErr);
    else if (qn > 0) sprintf(out, "Map: loading %d", qn);
    else sprintf(out, "Map: %s%s", layer_label(cfg.layer), cfg.tileMode == 2 ? " (offline)" : "");
}

void tiles_reset(void)
{
    int i;
    qn = 0;
    if (hc) { conn_close(hc); hc = NULL; }
    if (!cache) return;
    for (i = 0; i < CACHE_N; i++) { free(cache[i].t.alpha); cache[i].t.alpha = NULL; cache[i].state = 0; }
    tileErr[0] = 0;
}
