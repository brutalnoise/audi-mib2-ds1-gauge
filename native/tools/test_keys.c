/* PC test of the star-button controls: the same request -> ui_handle path as the MMI service,
 * against tools/mock_recorder.py (keys) and tools/mock_dtc.py (DS1). Prints every screen change. */
#include <stdio.h>
#include <stdlib.h>
#include <unistd.h>
#include "core.h"
int main(int argc, char **argv) {
    core_init("127.0.0.1"); core_config(getenv("DS1CFG") ? getenv("DS1CFG") : "");
    render_init();
    Ui u = { 0, 0 }; long t0 = plat_ms(); int secs = argc > 1 ? atoi(argv[1]) : 30, lastArmed = 0;
    while (plat_ms() - t0 < secs * 1000L) {
        core_poll(); keys_set_shown(u.shown); keys_poll();
        int r = core_take_request();
        int act = r ? ui_handle(&u, r) : UI_NONE;
        double t = (plat_ms() - t0) / 1000.0;
        if (act == UI_SHOW) { u.shown = 1; printf("%5.1fs  SCREEN: show, page %d\n", t, pageList[u.page]); if (pageList[u.page] == PAGE_CODES) core_dtc_read(); }
        if (act == UI_HIDE) { u.shown = 0; printf("%5.1fs  SCREEN: hide\n", t); }
        if (act == UI_PAGE) { printf("%5.1fs  SCREEN: page %d\n", t, pageList[u.page]); if (pageList[u.page] == PAGE_CODES) core_dtc_read(); }
        static int cl = 0;
        if (act == UI_CLUSTER) { cl = !cl; keys_set_cluster(cl); printf("%5.1fs  CLUSTER: %s\n", t, cl ? "on" : "off (map)"); }
        if (r && act == UI_NONE) printf("%5.1fs  (request %d: no screen change%s)\n", t, r, dtc.armed ? ", clear ARMED" : "");
        if (dtc.armed != lastArmed) { lastArmed = dtc.armed; if (!dtc.armed) printf("%5.1fs  clear disarmed\n", t); }
        fflush(stdout); usleep(3000);
    }
    return 0;
}
