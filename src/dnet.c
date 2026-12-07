/* DOS TAK - networking on Watt-32: mesh multicast SA/chat, direct messages (TCP 4242),
   TAK Server stream (plain TCP; TLS in the 32-bit build through conn.c / BearSSL) */
#include "core.h"
#include <tcp.h>

int  netOk, meshOk, streamState;
char streamErr[160], myIp[20], netMsg[200];

#define ST(s) ((sock_type *)(s))
static EVT ev;                       /* one parse buffer for all network input */

/* ------------------------------------------------------------------ */
/* mesh                                                                 */
/* ------------------------------------------------------------------ */
static udp_Socket rxSA, rxChat, txSA, txChat;
#ifdef DOSTAK32
static char saBuf[16384], chatBuf[16384];
#else
static char saBuf[3072], chatBuf[3072];
#endif

static void mesh_stop(void)
{
    if (!meshOk) return;
    sock_close(ST(&rxSA)); sock_close(ST(&rxChat));
    sock_close(ST(&txSA)); sock_close(ST(&txChat));
    leave_mcast_group(aton(SA_GROUP));
    leave_mcast_group(aton(CHAT_GROUP));
    meshOk = 0;
}

static void mesh_start(void)
{
    mesh_stop();
    if (!netOk || !cfg.mesh) return;
    if (!udp_listen(&rxSA, SA_PORT, 0, 0, NULL) || !udp_listen(&rxChat, CHAT_PORT, 0, 0, NULL)) {
        ui_notice("Mesh: could not open the multicast ports");
        return;
    }
    sock_recv_init(ST(&rxSA), saBuf, sizeof saBuf);
    sock_recv_init(ST(&rxChat), chatBuf, sizeof chatBuf);
    join_mcast_group(aton(SA_GROUP));
    join_mcast_group(aton(CHAT_GROUP));
    udp_open(&txSA, 0, aton(SA_GROUP), SA_PORT, NULL);
    udp_open(&txChat, 0, aton(CHAT_GROUP), CHAT_PORT, NULL);
    meshOk = 1;
}

void mesh_send_sa(const char *d, int n)   { if (meshOk && cfg.mesh) sock_write(ST(&txSA), (const BYTE *)d, n); }
void mesh_send_chat(const char *d, int n) { if (meshOk && cfg.mesh) sock_write(ST(&txChat), (const BYTE *)d, n); }

static void packet_in(char *buf, int n, char via)
{
#define e ev
    if (n >= 3 && (unsigned char)buf[0] == 0xbf && (unsigned char)buf[2] == 0xbf) {
        if (pb_takmsg((const unsigned char *)buf + 3, n - 3, &e)) handle_event(&e, via, NULL, 0);
        return;
    }
    buf[n] = 0;
    if (parse_xml_event(buf, &e)) handle_event(&e, via, buf, n);
#undef e
}

static void mesh_poll(void)
{
#ifdef DOSTAK32
    static char pkt[4097];
#else
    static char pkt[2049];
#endif
    int n, guard = 0;
    if (!meshOk) return;
    while (guard++ < 16 && (n = sock_recv(ST(&rxSA), pkt, sizeof pkt - 1)) > 0) packet_in(pkt, n, 'M');
    guard = 0;
    while (guard++ < 16 && (n = sock_recv(ST(&rxChat), pkt, sizeof pkt - 1)) > 0) packet_in(pkt, n, 'M');
}

/* ------------------------------------------------------------------ */
/* direct messages: listen on TCP 4242, send one at a time              */
/* ------------------------------------------------------------------ */
static tcp_Socket dmL;
static int dmListening;
static DWORD dmSince;
#ifdef DOSTAK32
#define DMBUF 16384
#else
#define DMBUF 2048
#endif
static char dmRx[DMBUF + 1];
static int dmRxLen;

static void events_in_buffer(char *buf, int len, char via)
{
#define e ev
    char *p = buf, *end = buf + len;
    buf[len] = 0;
    while (p < end) {
        char *st = strstr(p, "<event"), *en, save;
        if (!st) break;
        en = strstr(st, "</event>");
        if (!en) break;
        en += 8;
        save = *en; *en = 0;
        if (parse_xml_event(st, &e)) handle_event(&e, via, st, (int)(en - st));
        *en = save;
        p = en;
    }
#undef e
}

static void dm_listen(void)
{
    dmRxLen = 0;
    dmListening = tcp_listen(&dmL, DM_PORT, 0, 0, NULL, 0) != 0;
    dmSince = 0;
}

static void dm_poll_listen(void)
{
    if (!dmListening) return;
    if (sock_established(ST(&dmL)) && !dmSince) dmSince = ms_now();
    while (sock_dataready(ST(&dmL)) && dmRxLen < DMBUF) {
        int n = sock_fastread(ST(&dmL), (BYTE *)dmRx + dmRxLen, DMBUF - dmRxLen);
        if (n <= 0) break;
        dmRxLen += n;
    }
    if (!tcp_tick(ST(&dmL)) || (dmSince && ms_now() - dmSince > 20000UL)) {
        if (dmRxLen > 0) events_in_buffer(dmRx, dmRxLen, 'M');
        if (dmSince && sock_established(ST(&dmL))) sock_abort(ST(&dmL));
        dm_listen();
    }
}

typedef struct DMJOB { struct DMJOB *next; DWORD ip; int port, n; char d[1]; } DMJOB;
static DMJOB *dmQ;
static tcp_Socket dmS;
static int dmState;              /* 0 idle, 1 connecting, 2 closing */
static DWORD dmT0;

void dm_send(const char *endpoint, const char *xml, int n)
{
    char ip[20];
    int port = DM_PORT, i = 0;
    DMJOB *j, **pp;
    DWORD a;
    if (!netOk) return;
    while (endpoint[i] && endpoint[i] != ':' && i < 19) { ip[i] = endpoint[i]; i++; }
    ip[i] = 0;
    if (endpoint[i] == ':') port = atoi(endpoint + i + 1);
    if (!ip[0] || ip[0] == '*' || port <= 0) return;
    a = aton(ip);
    if (!a) return;
    j = (DMJOB *)malloc(sizeof(DMJOB) + n);
    if (!j) return;
    j->next = NULL; j->ip = a; j->port = port; j->n = n;
    memcpy(j->d, xml, n);
    for (pp = &dmQ; *pp; pp = &(*pp)->next) ;
    *pp = j;
}

static void dm_poll_send(void)
{
    DMJOB *j = dmQ;
    if (!j) return;
    if (dmState == 0) {
        if (!tcp_open(&dmS, 0, j->ip, (WORD)j->port, NULL)) {
            ui_notice("Direct message: no route to that address");
            dmQ = j->next; free(j);
            return;
        }
        dmState = 1; dmT0 = ms_now();
        return;
    }
    if (dmState == 1) {
        if (!tcp_tick(ST(&dmS))) {
            ui_notice("Direct message: the other device refused the connection");
            dmQ = j->next; free(j); dmState = 0;
            return;
        }
        if (sock_established(ST(&dmS))) {
            sock_write(ST(&dmS), (const BYTE *)j->d, j->n);
            sock_close(ST(&dmS));
            dmState = 2; dmT0 = ms_now();
        } else if (ms_now() - dmT0 > 8000UL) {
            sock_abort(ST(&dmS));
            ui_notice("Direct message: timed out");
            dmQ = j->next; free(j); dmState = 0;
        }
        return;
    }
    if (!tcp_tick(ST(&dmS)) || ms_now() - dmT0 > 4000UL) {
        if (tcp_tick(ST(&dmS))) sock_abort(ST(&dmS));
        dmQ = j->next; free(j); dmState = 0;
    }
}

/* ------------------------------------------------------------------ */
/* TAK Server stream                                                    */
/* ------------------------------------------------------------------ */
#ifdef DOSTAK32
#define RXMAX 65536
static CONN *sc;
#else
#define RXMAX 4096
static tcp_Socket ts;
static int tsOpen;
#endif
static char rx[RXMAX + 1];
static int rxlen;
static DWORD sT0, retryAt;

static void stream_process(void)
{
#define e ev
    for (;;) {
        if (rxlen <= 0) return;
        if ((unsigned char)rx[0] == 0xbf) {
            const unsigned char *p = (const unsigned char *)rx + 1, *end = (const unsigned char *)rx + rxlen;
            unsigned long long L;
            int used;
            if (!pb_varint(&p, end, &L)) return;
            if (L > RXMAX - 16) { rxlen = 0; return; }
            if ((unsigned long long)(end - p) < L) return;
            if (pb_takmsg(p, (int)L, &e)) handle_event(&e, 'S', NULL, 0);
            used = (int)((p - (const unsigned char *)rx) + (int)L);
            memmove(rx, rx + used, rxlen - used);
            rxlen -= used;
            continue;
        }
        {
            char *st, *en, save;
            int used;
            rx[rxlen] = 0;
            st = strstr(rx, "<event");
            if (!st) {
                if (rxlen > 32) { memmove(rx, rx + rxlen - 16, 16); rxlen = 16; }
                return;
            }
            en = strstr(st, "</event>");
            if (!en) {
                if (st > rx) { memmove(rx, st, rxlen - (st - rx)); rxlen -= (int)(st - rx); }
                if (rxlen > RXMAX - 1024) rxlen = 0;
                return;
            }
            en += 8;
            save = *en; *en = 0;
            if (parse_xml_event(st, &e)) handle_event(&e, 'S', st, (int)(en - st));
            *en = save;
            used = (int)(en - rx);
            memmove(rx, rx + used, rxlen - used);
            rxlen -= used;
        }
    }
#undef e
}

static void stream_down(const char *whyIn, int retryMs)
{
    char why[160];              /* copy first: whyIn may live inside the connection freed below */
    scopy(why, whyIn ? whyIn : "", sizeof why);
#ifdef DOSTAK32
    if (sc) { conn_close(sc); sc = NULL; }
#else
    if (tsOpen) { sock_abort(ST(&ts)); tsOpen = 0; }
#endif
    if (why[0] && strcmp(streamErr, why)) diag("server: %s", why);
    scopy(streamErr, why, sizeof streamErr);
    streamState = 0;
    rxlen = 0;
    retryAt = ms_now() + (DWORD)retryMs;
    ui_dirty();
}

static void stream_stop(void) { stream_down("", 0); retryAt = 0; }

static void stream_try(void)
{
    char err[160];
    if (!netOk || !cfg.tcp || !cfg.host[0]) return;
    err[0] = 0;
#ifdef DOSTAK32
    ui_notice("Connecting to the TAK Server...");
    sc = conn_begin(cfg.host, cfg.port, err, sizeof err);
    if (!sc) { stream_down(err, 10000); return; }
#else
    {
        DWORD ip = resolve(cfg.host);
        if (!ip) { stream_down("name lookup failed", 10000); return; }
        if (!tcp_open(&ts, 0, ip, (WORD)cfg.port, NULL)) { stream_down("no route to the server", 10000); return; }
        tsOpen = 1;
    }
#endif
    streamState = 1;
    sT0 = ms_now();
    ui_dirty();
}

void stream_send(const char *d, int n)
{
    if (streamState != 2) return;
#ifdef DOSTAK32
    if (conn_write(sc, d, n) < 0) stream_down("send failed", 5000);
#else
    if (sock_write(ST(&ts), (const BYTE *)d, n) < n) stream_down("send failed", 5000);
#endif
}

static void stream_poll(void)
{
    if (!cfg.tcp || !cfg.host[0] || !netOk) return;
    if (streamState == 0) {
        if ((long)(ms_now() - retryAt) >= 0) stream_try();
        return;
    }
#ifdef DOSTAK32
    if (streamState == 1) {
        int r = conn_poll_connect(sc, 0);
        if (r < 0) { stream_down(conn_last_error(sc), 10000); return; }
        if (r == 0) { if (ms_now() - sT0 > 15000UL) stream_down("connect timed out", 10000); return; }
        if (cfg.tls) {
            CONNOPT o;
            memset(&o, 0, sizeof o);
            o.tls = 1;
            o.verifyName = cfg.verifyName;
            o.insecure = cfg.insecure;
            o.caFile = cfg.caFile;
            o.certFile = cfg.certFile;
            o.keyFile = cfg.keyFile;
            ui_notice("TLS handshake with the TAK Server...");
            if (conn_start_tls(sc, cfg.host, &o) < 0) { stream_down(conn_last_error(sc), 15000); return; }
        }
        streamState = 2;
        streamErr[0] = 0;
        diag("server: connected to %s:%d%s", cfg.host, cfg.port, cfg.tls ? " (TLS)" : "");
        ui_notice("Connected to the TAK Server");
#ifdef DOSTAK32
        if (cfg.tls) { cert_expiry_check(); chan_refresh_soon(); }
#endif
        send_sa_now();
        markers_resend();
        ui_dirty();
        return;
    }
    {
        static char buf[8192];
        int guard = 0, n;
        while (guard++ < 8 && (n = conn_read(sc, buf, sizeof buf, 0)) != 0) {
            if (n < 0) { stream_down("connection closed", 5000); return; }
            if (rxlen + n > RXMAX) rxlen = 0;
            memcpy(rx + rxlen, buf, n);
            rxlen += n;
            stream_process();
            if (!sc) return;
        }
    }
#else
    if (!tcp_tick(ST(&ts))) { tsOpen = 0; stream_down(streamState == 1 ? "connection refused" : "connection closed", streamState == 1 ? 10000 : 5000); return; }
    if (streamState == 1) {
        if (sock_established(ST(&ts))) {
            streamState = 2;
            streamErr[0] = 0;
            diag("server: connected to %s:%d", cfg.host, cfg.port);
            ui_notice("Connected to the TAK Server");
            send_sa_now();
            markers_resend();
            ui_dirty();
        } else if (ms_now() - sT0 > 15000UL) stream_down("connect timed out", 10000);
        return;
    }
    while (sock_dataready(ST(&ts))) {
        int n;
        if (rxlen >= RXMAX) rxlen = 0;
        n = sock_fastread(ST(&ts), (BYTE *)rx + rxlen, RXMAX - rxlen);
        if (n <= 0) break;
        rxlen += n;
        stream_process();
    }
#endif
}

/* ------------------------------------------------------------------ */
int net_init(void)
{
    int rc;
    netMsg[0] = 0;
    _watt_do_exit = 0;
    _multicast_on = 1;
    rc = sock_init();
    if (rc) {
        sprintf(netMsg, "No network (%s). Mesh and server are off; radio and GPS still work.", sock_init_err(rc));
        diag("network: %s", sock_init_err(rc));
        netOk = 0;
        return 0;
    }
    netOk = 1;
    _inet_ntoa(myIp, my_ip_addr);
    sprintf(netMsg, "Network up, this PC is %s", myIp);
    diag("network: %s", netMsg);
    mesh_start();
    dm_listen();
    retryAt = 0;
    return 1;
}

void net_poll(void)
{
    if (!netOk) return;
    tcp_tick(NULL);
    mesh_poll();
    dm_poll_listen();
    dm_poll_send();
    stream_poll();
}

void net_restart(void)
{
    if (!netOk) return;
    stream_stop();
    mesh_start();
}

void net_stop(void)
{
    if (!netOk) return;
    stream_stop();
    mesh_stop();
    if (dmListening) sock_abort(ST(&dmL));
}
