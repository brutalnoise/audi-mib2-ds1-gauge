package ds1gauge.keys;

import org.dsi.ifc.displaymanagement.DSIDisplayManagement;
import org.osgi.framework.BundleContext;
import org.osgi.framework.ServiceReference;

/**
 * Cluster test: shows a display context on the cluster screen for a limited time, the
 * way the menu software's own navigation code does it (DSIDisplayManagement.switchContext
 * on display 4 with session 9876), then always switches back to the map context 73.
 *
 * From the gauge link:
 *   "cluster on <context>"  show that context (77..127) on the cluster until "cluster off";
 *   "cluster off"            the map context 73 again;
 *   "cluster <ctx> <secs>"   test: show it for 1..30 s, then the map again.
 * The context must already exist (the gauge declares it with dmdt); this code never
 * declares contexts. A watchdog puts the map back within about 3 s if the gauge stops.
 */
final class Cluster {
    static final int DISPLAY = 4, SESSION = 9876, MAP_CONTEXT = 73;
    static BundleContext ctx;
    private static volatile boolean busy;
    private static boolean on;
    private static DSIDisplayManagement dm;
    static Link link;

    private static synchronized boolean sw(int context) {
        if (dm == null) dm = find();
        if (dm == null) return false;
        try {
            dm.switchContext(context, DISPLAY, SESSION);
            Log.p(new StringBuffer("cluster: context ").append(context).toString());
            return true;
        } catch (Throwable e) { Log.p("cluster: switch failed", e); dm = null; return false; }
    }

    private static synchronized void setOn(int c) { if (sw(c)) on = true; }

    static synchronized void off(String why) {
        if (!on) return;
        on = false;
        Log.p(why);
        sw(MAP_CONTEXT);
    }

    /** watchdog: the map comes back if the gauge stops sending */
    static void startWatchdog() {
        Thread t = new Thread("ds1keys-cluster-watch") {
            public void run() {
                while (true) {
                    try { Thread.sleep(500); } catch (Throwable e) { return; }
                    if (on && (link == null || !link.alive())) off("cluster: gauge stopped - map back");
                }
            }
        };
        t.setDaemon(true);
        t.start();
    }
    private Cluster() { }

    static DSIDisplayManagement find() {
        try {
            ServiceReference[] r = ctx == null ? null
                : ctx.getServiceReferences("org.dsi.ifc.displaymanagement.DSIDisplayManagement", null);
            if (r == null || r.length == 0) { Log.p("cluster: no DSIDisplayManagement service"); return null; }
            for (int i = 0; i < r.length; i++) {
                StringBuffer b = new StringBuffer("cluster: service ").append(i).append(':');
                String[] k = r[i].getPropertyKeys();
                for (int j = 0; k != null && j < k.length; j++) b.append(' ').append(k[j]).append('=').append(r[i].getProperty(k[j]));
                Log.p(b.toString());
            }
            Object o = ctx.getService(r[0]);
            return o instanceof DSIDisplayManagement ? (DSIDisplayManagement) o : null;
        } catch (Throwable e) {
            Log.p("cluster: lookup failed", e);
            return null;
        }
    }

    static void request(String line) {
        if (line.startsWith("cluster off")) { off("cluster: off"); return; }
        if (line.startsWith("cluster on ")) {
            int c;
            try { c = Integer.parseInt(line.substring(11).trim()); } catch (Throwable e) { Log.p("cluster: bad command"); return; }
            if (c < 77 || c > 127) { Log.p("cluster: context out of range"); return; }
            setOn(c);
            return;
        }
        if (busy || on) { Log.p("cluster: busy"); return; }
        int context = 0, secs = 0;
        try {
            String s = line.substring(8).trim();
            int sp = s.indexOf(' ');
            context = Integer.parseInt(sp < 0 ? s : s.substring(0, sp));
            secs = sp < 0 ? 10 : Integer.parseInt(s.substring(sp + 1).trim());
        } catch (Throwable e) { Log.p("cluster: bad command"); return; }
        if (secs < 1) secs = 1;
        if (secs > 30) secs = 30;
        final int c = context, ms = secs * 1000;
        busy = true;
        Thread t = new Thread("ds1keys-cluster") {
            public void run() {
                DSIDisplayManagement dm = null;
                try {
                    dm = find();
                    if (dm == null) return;
                    Log.p(new StringBuffer("cluster: switchContext(").append(c).append(", 4, 9876)").toString());
                    dm.switchContext(c, DISPLAY, SESSION);
                    Log.p(new StringBuffer("cluster: switched, map comes back in ").append(ms / 1000).append(" s").toString());
                    Thread.sleep(ms);
                } catch (Throwable e) {
                    Log.p("cluster: switch failed", e);
                } finally {
                    try { if (dm != null) { dm.switchContext(MAP_CONTEXT, DISPLAY, SESSION); Log.p("cluster: map context 73 restored"); } }
                    catch (Throwable e) { Log.p("cluster: restore failed", e); }
                    busy = false;
                }
            }
        };
        t.setDaemon(true);
        t.start();
    }
}
