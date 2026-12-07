/* DOS TAK - TAK Server channels (32-bit program): list them and turn them on or off, like ATAK */
#include "core.h"

CHANINFO chans[MAXCHAN];
int nchans, chansKnown;
static int wantFetch;

static int request(const char *method, const char *path, const char *body, char **resp, char *err, int errn)
{
    CONNOPT o;
    CONN *c;
    unsigned char *r = NULL;
    int rl = 0, ka, st;
    memset(&o, 0, sizeof o);
    o.tls = 1;
    o.verifyName = cfg.verifyName;
    o.insecure = cfg.insecure;
    o.caFile = cfg.caFile; o.certFile = cfg.certFile; o.keyFile = cfg.keyFile;
    o.connectTimeoutMs = 10000;
    *resp = NULL;
    c = conn_open(cfg.host, cfg.apiPort, &o, err, errn);
    if (!c) return -1;
    st = http_request(c, method, cfg.host, path, body ? "application/json" : NULL,
                      (const unsigned char *)body, body ? (int)strlen(body) : 0, &r, &rl, &ka);
    conn_close(c);
    if (st < 0) { scopy(err, "no answer from the server", errn); free(r); return -1; }
    *resp = (char *)malloc(rl + 1);
    if (*resp) { memcpy(*resp, r, rl); (*resp)[rl] = 0; }
    free(r);
    return st;
}

int chan_fetch(char *err, int errn)
{
    char *resp;
    int st, n;
    err[0] = 0;
    st = request("GET", "/Marti/api/groups/all?useCache=true", NULL, &resp, err, errn);
    if (st != 200 || !resp) {
        if (st > 0) sprintf(err, "server answered HTTP %d", st);
        if (st == 403 || st == 404) chansKnown = 0;
        free(resp);
        return 0;
    }
    n = parse_groups(resp, chans, MAXCHAN);
    free(resp);
    if (n < 0) { scopy(err, "could not read the channel list", errn); return 0; }
    nchans = n;
    chansKnown = 1;
    ui_dirty();
    return 1;
}

int chan_apply(char *err, int errn)
{
    char *body, *resp;
    int st, sz = nchans * (int)sizeof chans[0].raw + 16;
    body = (char *)malloc(sz);
    if (!body || build_groups_put(chans, nchans, body, sz) < 0) { free(body); scopy(err, "too many channels", errn); return 0; }
    {
        char path[120];
        sprintf(path, "/Marti/api/groups/active?clientUid=%s", cfg.uid);
        st = request("PUT", path, body, &resp, err, errn);
    }
    free(body);
    free(resp);
    if (st == 400) { scopy(err, "server refused (it must allow channel selection: x509 group cache)", errn); return 0; }
    if (st != 200) { if (st > 0) sprintf(err, "server answered HTTP %d", st); return 0; }
    chat_add(APP_TITLE, "", "Server channels changed.");
    return chan_fetch(err, errn);
}

void chan_status(char *out)
{
    int i, k, names = 0, on = 0;
    out[0] = 0;
    if (!chansKnown || !nchans) return;
    for (i = 0; i < nchans; i++) {
        int seen = 0, act = 0;
        for (k = 0; k < i; k++) if (!strcmp(chans[k].name, chans[i].name)) seen = 1;
        if (seen) continue;
        names++;
        for (k = i; k < nchans; k++) if (!strcmp(chans[k].name, chans[i].name) && chans[k].active) act = 1;
        on += act;
    }
    sprintf(out, "CH %d/%d", on, names);
}

void chan_refresh_soon(void) { wantFetch = 1; }

/* runs from the main loop: a short pause while it talks to the server */
void chan_poll(void)
{
    char err[160];
    if (!wantFetch) return;
    wantFetch = 0;
    if (!cfg.tcp || !cfg.tls || !cfg.certFile[0] || streamState != 2) return;
    if (!chan_fetch(err, sizeof err) && err[0]) diag("channels: %s", err);
}

/* warn when the client certificate is close to expiring (once per run) */
void cert_expiry_check(void)
{
    static int warned;
    long days;
    char t[200];
    if (warned || !cfg.tcp || !cfg.tls || !cfg.certFile[0] || !conn_cert_days_left(cfg.certFile, &days)) return;
    if (days > 30) return;
    warned = 1;
    if (days < 0) sprintf(t, "Your client certificate EXPIRED %ld day%s ago. Ask for a new one.", -days, days == -1 ? "" : "s");
    else if (days == 0) strcpy(t, "Your client certificate expires TODAY. Ask for a new one.");
    else sprintf(t, "Your client certificate expires in %ld day%s.", days, days == 1 ? "" : "s");
    chat_add(APP_TITLE, "", t);
    diag("client certificate: %ld days left", days);
}
