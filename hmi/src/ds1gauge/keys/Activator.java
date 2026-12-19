package ds1gauge.keys;

import de.audi.atip.activator.AbstractActivator;
import de.audi.atip.hmi.HMIService;
import de.audi.atip.hmi.event.EventDispatcherAdmin;
import org.osgi.framework.BundleContext;

/**
 * ds1keys: a tiny add-on bundle for Audi's MIB2 menu software (lsd.jxe).
 *
 * It installs one key filter (Gate) and a loopback-only link (Link, 127.0.0.1:31339) to
 * the native ds1gauge service. While the gauge service is connected and alive, the star
 * button belongs to the gauge, and while the gauge is on screen so do the MMI knob
 * (turn / press) and joystick. Every other key, and every key when the gauge service is
 * not alive, goes to the menu exactly as before.
 *
 * Written for the J9 / Foundation 1.1 runtime of the MMI: Java 1.4 language level only
 * (no generics, boxing, StringBuilder or class literals). start() only starts a thread,
 * so the menu software's start-up never waits on this bundle.
 */
public class Activator extends AbstractActivator implements Runnable {
    private volatile boolean stopping;
    private EventDispatcherAdmin admin;
    private Gate gate;
    private Link link;

    public void start(BundleContext ctx) {
        try {
            super.start(ctx);
            Cluster.ctx = ctx;
            CarData.ctx = ctx;
            Thread t = new Thread(this, "ds1keys");
            t.setDaemon(true);
            t.start();
        } catch (Throwable e) {
            Log.p("start failed", e);
        }
    }

    public void stop(BundleContext ctx) {
        stopping = true;
        try { if (admin != null && gate != null) admin.removeEventFilter(gate); } catch (Throwable e) { }
        try { CarData.stop(); } catch (Throwable e) { }
        try { Cluster.off("cluster: add-on stopping - map back"); } catch (Throwable e) { }
        try { if (link != null) link.close(); } catch (Throwable e) { }
        try { super.stop(ctx); } catch (Throwable e) { }
    }

    public void run() {
        try {
            Log.p("ds1keys starting");
            link = new Link();
            gate = new Gate(link);
            Cluster.link = link;
            CarData.link = link;
            Cluster.startWatchdog();
            for (int i = 0; i < 150 && !stopping; i++) {          /* up to 5 minutes for the HMI */
                HMIService h = framework == null ? null : framework.getHMIService();
                if (h != null) admin = h.getEventDispatcherAdmin();
                if (admin != null) break;
                Thread.sleep(2000);
            }
            if (admin == null) { Log.p("no event dispatcher - add-on not active"); return; }
            admin.addEventFilter(gate);
            Log.p("key filter installed");
            Thread cd = new Thread("ds1keys-cardata") { public void run() { try { CarData.start(); } catch (Throwable e) { } } };
            cd.setDaemon(true);
            cd.start();
            link.serve();                                          /* until stop() */
        } catch (Throwable e) {
            if (!stopping) Log.p("stopped", e);
        }
    }
}
