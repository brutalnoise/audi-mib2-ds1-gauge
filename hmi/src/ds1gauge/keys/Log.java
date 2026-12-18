package ds1gauge.keys;

import java.io.FileOutputStream;

/** A few status lines to /tmp/ds1keys_log.txt (RAM disk, gone at restart). Never throws. */
final class Log {
    private static int lines;
    private Log() { }
    static synchronized void p(String s) { p(s, null); }
    static synchronized void p(String s, Throwable e) {
        if (lines++ > 300) return;
        try {
            StringBuffer b = new StringBuffer();
            b.append(System.currentTimeMillis() / 1000).append(" ds1keys: ").append(s);
            if (e != null) b.append(": ").append(e.toString());
            b.append('\n');
            FileOutputStream f = new FileOutputStream("/tmp/ds1keys_log.txt", true);
            f.write(b.toString().getBytes());
            f.close();
        } catch (Throwable x) { }
    }
}
