package ds1gauge.keys;

import java.lang.reflect.Field;
import java.lang.reflect.InvocationHandler;
import java.lang.reflect.Method;
import java.lang.reflect.Proxy;
import org.osgi.framework.BundleContext;
import org.osgi.framework.ServiceReference;

/**
 * Car data from the menu software's own services, passed on to the gauge:
 *   oil level  (DSICarVehicleStates, attribute OILLEVELDATA = 2)
 *       -> "oil <level> <warnings> <oilsystem 0|1>"
 *   GPS        (DSINavigation, attribute SOPOSPOSITION = 28)
 *       -> "gps <state> <speed> <height> <usedSatellites> <hdop x10>"
 *          (raw values, units as the navigation delivers them; no position is passed on)
 *   car clock  (DSICarTimeUnitsLanguage, attributes CLOCKDATE = 2 and CLOCKTIME = 3)
 *       -> "clock <year> <month> <day> <hour> <minute> <second> <age ms>" (for dated log files)
 *
 * The listeners are java.lang.reflect.Proxy objects (the menu software uses Proxy too), so
 * this code needs no Audi types: the interfaces are looked up by name, the data objects are
 * read by field name. Only reading: the services' setNotification() is the same call Audi's
 * own screens use to receive updates. Every step is wrapped so a failure only means "no data".
 */
final class CarData implements InvocationHandler {
    static final int ATTR_OILLEVELDATA = 2, ATTR_SOPOSPOSITION = 28, ATTR_CLOCKDATE = 2, ATTR_CLOCKTIME = 3;
    static BundleContext ctx;
    static Link link;
    private static Object oilSvc, oilListener, navSvc, navListener, clkSvc, clkListener;
    private static int year = -1, month, day, hh = -1, mi, ss;   /* the car sends date and time separately, in any order */
    private static long timeMs;
    private static boolean loggedDate, loggedTime;
    private static String lastClock, lastOil;          /* resent when the gauge (re)connects */
    private static long lastClockMs;

    /** a gauge has just connected: give it the latest clock and oil level */
    static void resend() {
        if (link == null) return;
        if (lastOil != null) link.line(lastOil);
        if (lastClock != null) link.line(new StringBuffer(lastClock).append(' ').append(System.currentTimeMillis() - lastClockMs).toString());
    }
    private static long lastGps;
    private final int kind;                 /* 1 oil, 2 gps */

    private CarData(int kind) { this.kind = kind; }

    /** called from the add-on's start thread; retries until both services are there (up to 5 min) */
    static void start() {
        for (int i = 0; i < 60 && (oilListener == null || navListener == null || clkListener == null); i++) {
            if (clkListener == null) {
                clkListener = subscribe("org.dsi.ifc.cartimeunitslanguage.DSICarTimeUnitsLanguage",
                                        "org.dsi.ifc.cartimeunitslanguage.DSICarTimeUnitsLanguageListener", ATTR_CLOCKDATE, 3);
                if (clkListener != null) addAttr("org.dsi.ifc.cartimeunitslanguage.DSICarTimeUnitsLanguage", clkSvc, clkListener, ATTR_CLOCKTIME);
            }
            if (oilListener == null)
                oilListener = subscribe("org.dsi.ifc.carvehiclestates.DSICarVehicleStates",
                                        "org.dsi.ifc.carvehiclestates.DSICarVehicleStatesListener", ATTR_OILLEVELDATA, 1);
            if (navListener == null)
                navListener = subscribe("org.dsi.ifc.navigation.DSINavigation",
                                        "org.dsi.ifc.navigation.DSINavigationListener", ATTR_SOPOSPOSITION, 2);
            if (oilListener != null && navListener != null && clkListener != null) break;
            try { Thread.sleep(5000); } catch (Throwable e) { return; }
        }
    }

    static void stop() {
        unsubscribe("org.dsi.ifc.carvehiclestates.DSICarVehicleStates", oilSvc, oilListener, ATTR_OILLEVELDATA);
        unsubscribe("org.dsi.ifc.navigation.DSINavigation", navSvc, navListener, ATTR_SOPOSPOSITION);
        unsubscribe("org.dsi.ifc.cartimeunitslanguage.DSICarTimeUnitsLanguage", clkSvc, clkListener, ATTR_CLOCKDATE);
        unsubscribe("org.dsi.ifc.cartimeunitslanguage.DSICarTimeUnitsLanguage", clkSvc, clkListener, ATTR_CLOCKTIME);
    }

    private static Object service(String name) {
        try {
            ServiceReference[] r = ctx == null ? null : ctx.getServiceReferences(name, null);
            return r == null || r.length == 0 ? null : ctx.getService(r[0]);
        } catch (Throwable e) { return null; }
    }

    private static Object subscribe(String svcName, String listenerName, int attr, int kind) {
        try {
            Object svc = service(svcName);
            if (svc == null) return null;
            Class li = Class.forName(listenerName);
            Class base = Class.forName("org.dsi.ifc.base.DSIListener");
            Object l = Proxy.newProxyInstance(li.getClassLoader(), new Class[] { li }, new CarData(kind));
            Method sn = Class.forName(svcName).getMethod("setNotification", new Class[] { Integer.TYPE, base });
            sn.invoke(svc, new Object[] { new Integer(attr), l });
            if (kind == 1) oilSvc = svc; else if (kind == 2) navSvc = svc; else clkSvc = svc;
            Log.p(kind == 1 ? "car data: oil level subscribed" : (kind == 2 ? "car data: GPS position subscribed" : "car data: clock subscribed"));
            return l;
        } catch (Throwable e) {
            Log.p(kind == 1 ? "car data: oil level not available" : (kind == 2 ? "car data: GPS not available" : "car data: clock not available"), e);
            return null;
        }
    }

    /** the same listener for one more attribute of the same service */
    private static void addAttr(String svcName, Object svc, Object l, int attr) {
        try {
            Class base = Class.forName("org.dsi.ifc.base.DSIListener");
            Method sn = Class.forName(svcName).getMethod("setNotification", new Class[] { Integer.TYPE, base });
            sn.invoke(svc, new Object[] { new Integer(attr), l });
        } catch (Throwable e) { Log.p("car data: clock time not available", e); }
    }

    private static void unsubscribe(String svcName, Object svc, Object l, int attr) {
        if (svc == null || l == null) return;
        try {
            Class base = Class.forName("org.dsi.ifc.base.DSIListener");
            Method cn = Class.forName(svcName).getMethod("clearNotification", new Class[] { Integer.TYPE, base });
            cn.invoke(svc, new Object[] { new Integer(attr), l });
        } catch (Throwable e) { }
    }

    private static int i(Object o, String f) {
        try { Field x = o.getClass().getField(f); return ((Number) x.get(o)).intValue(); } catch (Throwable e) { return -1; }
    }
    private static double d(Object o, String f) {
        try { Field x = o.getClass().getField(f); return ((Number) x.get(o)).doubleValue(); } catch (Throwable e) { return -1; }
    }
    private static boolean b(Object o, String f) {
        try { Field x = o.getClass().getField(f); return ((Boolean) x.get(o)).booleanValue(); } catch (Throwable e) { return false; }
    }

    public Object invoke(Object proxy, Method m, Object[] a) {
        String n = m.getName();
        try {
            if (n.equals("hashCode") && (a == null || a.length == 0)) return new Integer(System.identityHashCode(proxy));
            if (n.equals("equals") && a != null && a.length == 1) return proxy == a[0] ? Boolean.TRUE : Boolean.FALSE;
            if (n.equals("toString") && (a == null || a.length == 0)) return kind == 1 ? "ds1keys oil listener" : (kind == 2 ? "ds1keys gps listener" : "ds1keys clock listener");
            if (kind == 3 && n.equals("updateClockDate") && a != null && a.length > 0 && a[0] != null) {
                year = i(a[0], "year"); month = i(a[0], "month"); day = i(a[0], "day");
                if (!loggedDate) { loggedDate = true; Log.p(new StringBuffer("car data: clock date ").append(year).append('-').append(month).append('-').append(day).toString()); }
                clockOut();
            } else if (kind == 3 && n.equals("updateClockTime") && a != null && a.length > 0 && a[0] != null) {
                hh = i(a[0], "hours"); mi = i(a[0], "minutes"); ss = i(a[0], "seconds"); timeMs = System.currentTimeMillis();
                if (!loggedTime) { loggedTime = true; Log.p(new StringBuffer("car data: clock time ").append(hh).append(':').append(mi).toString()); }
                clockOut();
            }
            if (kind == 1 && n.equals("updateOilLevelData") && a != null && a.length > 0 && a[0] != null) {
                Object o = a[0];
                StringBuffer s = new StringBuffer("oil ");
                s.append(i(o, "level")).append(' ').append(i(o, "warnings")).append(' ').append(b(o, "oilsystem") ? 1 : 0);
                lastOil = s.toString();
                if (link != null) link.line(lastOil);
            } else if (kind == 2 && n.equals("updateSoPosPosition") && a != null && a.length > 0 && a[0] != null) {
                long now = System.currentTimeMillis();
                if (now - lastGps >= 90) {                 /* at most about 10 per second */
                    lastGps = now;
                    Object o = a[0];
                    StringBuffer s = new StringBuffer("gps ");
                    s.append(i(o, "state")).append(' ').append(i(o, "speed")).append(' ').append(i(o, "height")).append(' ')
                     .append(i(o, "usedSatellites")).append(' ').append((int) (d(o, "hdop") * 10));
                    if (link != null) link.line(s.toString());
                }
            }
        } catch (Throwable e) { }
        return defaultFor(m.getReturnType());
    }

    /** both halves of the clock known: pass them on (the age moves the time on to "now") */
    private static void clockOut() {
        if (year < 2000 || month < 1 || day < 1 || hh < 0 || hh > 23 || mi < 0 || ss < 0) return;
        StringBuffer s = new StringBuffer("clock ");
        s.append(year).append(' ').append(month).append(' ').append(day).append(' ')
         .append(hh).append(' ').append(mi).append(' ').append(ss);
        lastClock = s.toString(); lastClockMs = timeMs;
        if (link != null) link.line(new StringBuffer(lastClock).append(' ').append(System.currentTimeMillis() - timeMs).toString());
    }

    private static Object defaultFor(Class t) {
        if (t == null || t == Void.TYPE || !t.isPrimitive()) return null;
        if (t == Boolean.TYPE) return Boolean.FALSE;
        if (t == Integer.TYPE) return new Integer(0);
        if (t == Long.TYPE) return new Long(0);
        if (t == Double.TYPE) return new Double(0);
        if (t == Float.TYPE) return new Float(0);
        if (t == Short.TYPE) return new Short((short) 0);
        if (t == Byte.TYPE) return new Byte((byte) 0);
        return new Character((char) 0);
    }
}
