/* Star button and MMI knob, through our own key add-on in Audi's menu software.
 *
 * The keys add-on (hmi/ds1keys.jar, enabled with mmi/keys_enable) puts a key filter into
 * the menu software and listens on 127.0.0.1:<key_port> (31339, loopback only).
 *
 * gauge -> add-on: "shown 0|1" when it changes and every second (keep-alive). While the
 *                  keep-alive arrives, the add-on keeps the star button for the gauge, and
 *                  while the gauge is shown also the knob (turn / press) and joystick, so the
 *                  hidden menu never reacts to them. If the gauge stops, the menu gets every
 *                  key back within 3 s.
 * gauge -> add-on: "cluster on <context>" / "cluster off": show our context on the cluster
 *                  screen, or the map again (the add-on also restores the map if the gauge stops).
 * add-on -> gauge: "key <id> <source> <code> <direction> <clicks> <passed>" for every key.
 *                  id 10401 pressed, 10402 released, 10403 turned; source 0 MMI, 1 wheel;
 *                  direction 0 right, 1 left.
 *
 * Controls: star = show / hide (on release); star held = cluster view on / off;
 * knob turn = page; knob press = page action (Codes page:
 * clear codes, with a second press to confirm); any other MMI key (MENU, BACK, ...) = hide.
 * Without the add-on this retries quietly every 5 s. */
#include "core.h"

#define KEY_STAR     50
#define KEY_KNOB     17
#define KEY_VOLUME   16
#define ID_PRESSED   10401
#define ID_TURNED    10403

static int sock = -1, state = 0;             /* 0 closed, 1 connecting, 2 linked */
static long tState, tRetry, tPing;
static int failsLogged = 0, shownNow = 0, shownSent = -1;
static char line[256]; static int lineLen = 0;
static int starDown = 0, holdSent = 0; static long tStarDown;
static int clusterWant = 0, clusterSent = 0;

int keys_connected(void) { return state == 2; }
void keys_set_shown(int on) { shownNow = on ? 1 : 0; }
void keys_set_cluster(int on) { clusterWant = on ? 1 : 0; }

static int num(const char **s) {
    while (**s == ' ') (*s)++;
    int v = 0, neg = 0; if (**s == '-') { neg = 1; (*s)++; }
    while (**s >= '0' && **s <= '9') v = v * 10 + (*(*s)++ - '0');
    return neg ? -v : v;
}

static void handle_line(const char *l) {
    if (health_line(l)) return;
    if (!(l[0] == 'k' && l[1] == 'e' && l[2] == 'y' && l[3] == ' ')) return;
    const char *p = l + 4;
    int id = num(&p), src = num(&p), code = num(&p), dir = num(&p);
    if (code == KEY_STAR) {                                   /* short press = REQ_STAR on release, held = REQ_STAR_HOLD */
        if (id == ID_PRESSED) { starDown = 1; holdSent = 0; tStarDown = plat_ms(); }
        else if (starDown) { starDown = 0; if (!holdSent) core_request(REQ_STAR, "star button"); }
        return;
    }
    if (src != 0 || code == KEY_VOLUME) return;                 /* steering-wheel keys, volume: ignore */
    if (code == KEY_KNOB) {
        if (id == ID_TURNED) core_request(dir == 1 ? REQ_KNOB_PREV : REQ_KNOB_NEXT, dir == 1 ? "knob left" : "knob right");
        else if (id == ID_PRESSED) core_request(REQ_KNOB_PRESS, "knob press");
        return;
    }
    if (id == ID_PRESSED) core_request(REQ_MMI_KEY, "MMI key");  /* MENU, BACK, corner keys, ... */
}

static void closeit(long now, const char *why) {
    if (sock >= 0) plat_close(sock);
    sock = -1; state = 0; tRetry = now + 5000; lineLen = 0; shownSent = -1; clusterSent = 0; starDown = 0;
    if (why) plat_log(why);
}

static int send_line(const char *s) { int n = u_len(s); return plat_send(sock, (const unsigned char *)s, n) == n; }

void keys_poll(void) {
    if (!trig.keys) return;
    long now = plat_ms();
    if (starDown && !holdSent && now - tStarDown >= trig.starHoldMs) { holdSent = 1; core_request(REQ_STAR_HOLD, "star button held"); }
    if (state == 0) {
        if (now < tRetry) return;
        sock = plat_connect_local("127.0.0.1", trig.keyPort);
        if (sock < 0) { tRetry = now + 5000; return; }
        state = 1; tState = now;
    }
    if (state == 1) {                         /* non-blocking connect: the first send goes once it is up */
        if (send_line(shownNow ? "shown 1\n" : "shown 0\n")) {
            state = 2; shownSent = shownNow; tPing = now; failsLogged = 0;
            plat_log("keys: connected to the ds1keys add-on (star button and knob)");
            return;
        }
        if (now - tState > 3000) {
            closeit(now, failsLogged ? 0 : "keys: ds1keys add-on not reachable (not enabled, or the menu is still starting) - retrying every 5 s");
            failsLogged = 1;
        }
        return;
    }
    if (shownNow != shownSent || now - tPing >= 1000) {         /* state change, or keep-alive */
        if (!send_line(shownNow ? "shown 1\n" : "shown 0\n")) { if (now - tPing > 3000) { closeit(now, "keys: add-on link lost - reconnecting"); return; } }
        else { shownSent = shownNow; tPing = now; }
    }
    if (clusterWant != clusterSent) {                           /* cluster view on / off */
        char l[40] = "cluster off\n";
        if (clusterWant) { l[0] = 0; u_app(l, 40, "cluster on "); u_appi(l, 40, clusterContext); u_app(l, 40, "\n"); }
        if (send_line(l)) { clusterSent = clusterWant; plat_log(clusterWant ? "cluster: on" : "cluster: off (map)"); }
    }
    static unsigned char buf[512];
    for (int guard = 0; guard < 8; guard++) {
        int r = plat_recv(sock, buf, sizeof buf);
        if (r < 0) { closeit(now, "keys: add-on closed the link - reconnecting"); return; }
        if (r == 0) return;
        for (int i = 0; i < r; i++) {
            char c = (char)buf[i];
            if (c == '\n' || c == '\r') { if (lineLen) { line[lineLen] = 0; handle_line(line); lineLen = 0; } }
            else if (lineLen < (int)sizeof line - 1) line[lineLen++] = c;
        }
    }
}
