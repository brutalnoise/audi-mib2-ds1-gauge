package ds1gauge.keys;

import de.audi.atip.hmi.event.KeyEvent;
import de.audi.atip.hmi.event.WheelButtonEvent;
import de.esolutions.fw.util.commons.job.BaseJobFilter;
import de.esolutions.fw.util.commons.job.Job;

/**
 * Key filter in the menu software's event queue. Calling super.enqueue() passes an event
 * on to the menu; not calling it drops the event (the same mechanism Audi's own filters use).
 *
 * Source = KeyEvent.getTerminalID(): 0 = MMI console (keys, knob), 1 = steering wheel.
 * Kept for the gauge (only while the gauge service is alive):
 *   - the star button (code 50), always;
 *   - while the gauge is on screen: the MMI knob press (17), knob turns, joystick moves.
 * A release is kept exactly when its press was kept, so the menu never sees half a key.
 * Every key event (kept or not) is reported to the gauge service.
 */
class Gate extends BaseJobFilter {
    static final int PRESSED = 10401, RELEASED = 10402, TURNED = 10403, MOVED = 10404;
    static final int KEY_STAR = 50, KEY_KNOB = 17, SRC_MMI = 0;

    private final Link link;
    private final int[] held = new int[8];          /* codes whose press was kept, until released */
    private int nHeld;

    Gate(Link link) { this.link = link; }

    public void enqueue(Job job, int n) {
        boolean pass = true;
        try {
            Object p = job.getPayload();
            if (p instanceof KeyEvent) {
                KeyEvent k = (KeyEvent) p;
                int id = k.getID(), code = k.getKeyCode(), src = k.getTerminalID();   /* 0 MMI console, 1 steering wheel */
                int dir = -1, clicks = 0;
                if (k instanceof WheelButtonEvent) {
                    WheelButtonEvent w = (WheelButtonEvent) k;
                    dir = w.getDirection(); clicks = w.getClickCount();
                }
                pass = decide(id, code, src);
                link.report(id, src, code, dir, clicks, pass);
            }
        } catch (Throwable e) {
            pass = true;                             /* never lose a key because of this code */
        }
        if (pass) super.enqueue(job, n);
    }

    private synchronized boolean decide(int id, int code, int src) {
        if (id == RELEASED) {
            for (int i = 0; i < nHeld; i++) if (held[i] == code) { held[i] = held[--nHeld]; return false; }
            return true;
        }
        if (!link.alive()) return true;
        boolean mine = code == KEY_STAR
                || (link.shown() && src == SRC_MMI && (code == KEY_KNOB || id == MOVED));
        if (!mine) return true;
        if (id == PRESSED) {
            boolean already = false;
            for (int i = 0; i < nHeld; i++) if (held[i] == code) already = true;
            if (!already && nHeld < held.length) held[nHeld++] = code;
        }
        return false;
    }
}
