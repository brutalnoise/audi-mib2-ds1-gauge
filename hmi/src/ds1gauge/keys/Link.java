package ds1gauge.keys;

import java.io.InputStream;
import java.io.OutputStream;
import java.net.InetAddress;
import java.net.ServerSocket;
import java.net.Socket;
import java.util.Vector;

/**
 * Loopback-only link to the native ds1gauge service: 127.0.0.1:31339, one client.
 *
 * gauge -> here: "shown 0" / "shown 1", sent at least once a second (doubles as keep-alive).
 * here -> gauge: "key <id> <source> <code> <direction> <clicks> <passed>" per key event.
 *
 * alive() is true only while a client is connected and has sent a line within 3 s, so if
 * the gauge service stops or hangs, every key goes back to the menu by itself.
 * report() is called on the menu's event thread and never blocks: lines go to a small
 * queue that a writer thread sends.
 */
class Link {
    static final int PORT = 31339;
    static final long ALIVE_MS = 3000;

    private ServerSocket server;
    private volatile Socket client;
    private volatile long lastRx;
    private volatile boolean shown;
    private volatile boolean closed;
    private final Vector queue = new Vector();

    boolean alive() { return client != null && System.currentTimeMillis() - lastRx < ALIVE_MS; }
    boolean shown() { return shown && alive(); }

    void report(int id, int src, int code, int dir, int clicks, boolean passed) {
        if (client == null) return;
        StringBuffer b = new StringBuffer(48);
        b.append("key ").append(id).append(' ').append(src).append(' ').append(code).append(' ')
         .append(dir).append(' ').append(clicks).append(' ').append(passed ? 1 : 0).append('\n');
        synchronized (queue) {
            if (queue.size() < 200) queue.addElement(b.toString());
            queue.notifyAll();
        }
    }

    /** any status line for the gauge (car data); never blocks */
    void line(String l) {
        if (client == null) return;
        synchronized (queue) {
            if (queue.size() < 200) queue.addElement(new StringBuffer(l).append('\n').toString());
            queue.notifyAll();
        }
    }

    void close() {
        closed = true;
        try { if (server != null) server.close(); } catch (Throwable e) { }
        drop();
    }

    private void drop() {
        Socket c = client;
        client = null; shown = false;
        try { if (c != null) c.close(); } catch (Throwable e) { }
        synchronized (queue) { queue.removeAllElements(); queue.notifyAll(); }
    }

    void serve() throws Exception {
        server = new ServerSocket(PORT, 2, InetAddress.getByName("127.0.0.1"));
        Log.p("listening on 127.0.0.1:31339");
        while (!closed) {
            final Socket s;
            try { s = server.accept(); } catch (Throwable e) { if (closed) return; Thread.sleep(1000); continue; }
            if (client != null) drop();                 /* one gauge at a time: the newest wins */
            s.setTcpNoDelay(true);
            lastRx = System.currentTimeMillis();
            client = s;
            Log.p("gauge connected");
            startWriter(s);
            try { CarData.resend(); } catch (Throwable e) { }
            Thread r = new Thread("ds1keys-reader") {
                public void run() {
                    read(s);
                    if (client == s) drop();
                    Log.p("gauge disconnected");
                }
            };
            r.setDaemon(true);
            r.start();
        }
    }

    private void read(Socket s) {
        try {
            InputStream in = s.getInputStream();
            byte[] buf = new byte[256];
            StringBuffer line = new StringBuffer();
            while (!closed && client == s) {
                int n = in.read(buf);
                if (n < 0) return;
                for (int i = 0; i < n; i++) {
                    char c = (char) buf[i];
                    if (c == '\n') { handle(line.toString().trim()); line.setLength(0); }
                    else if (line.length() < 200) line.append(c);
                }
            }
        } catch (Throwable e) { }
    }

    private void handle(String l) {
        lastRx = System.currentTimeMillis();
        if (l.startsWith("shown ")) shown = l.endsWith("1");
        else if (l.startsWith("cluster ")) Cluster.request(l);
    }

    private void startWriter(final Socket s) {
        Thread t = new Thread("ds1keys-writer") {
            public void run() {
                try {
                    OutputStream out = s.getOutputStream();
                    out.write("ds1keys 1\n".getBytes());
                    out.flush();
                    while (!closed && client == s) {
                        String l = null;
                        synchronized (queue) {
                            if (queue.isEmpty()) queue.wait(1000);
                            if (!queue.isEmpty()) { l = (String) queue.elementAt(0); queue.removeElementAt(0); }
                        }
                        if (l != null) { out.write(l.getBytes()); out.flush(); }
                    }
                } catch (Throwable e) {
                    if (client == s) drop();
                }
            }
        };
        t.setDaemon(true);
        t.start();
    }
}
