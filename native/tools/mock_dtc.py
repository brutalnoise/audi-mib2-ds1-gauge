# Fake DS1 for the fault-code page: answers init (ECU list, file list), streams live
# data (standing still) between ds2start/ds2stop, and answers the read-codes script.
# Every command received is printed, so tests can check that nothing else was run.
import socket, threading, hashlib, base64, sys, time, struct, json
layout_txt = open(sys.argv[1]).read().strip()
frames = [bytes.fromhex(l) for l in open(sys.argv[2]) if l.strip()]
codes = sys.argv[3].split(',') if len(sys.argv) > 3 and sys.argv[3] else []
base = {f[0]: bytearray(f) for f in frames}
def send(c, op, p):
    n = len(p); h = bytes([0x80 | op]) + (bytes([n]) if n < 126 else (bytes([126]) + struct.pack('>H', n) if n < 65536 else bytes([127]) + struct.pack('>Q', n))); c.sendall(h + p)
def recv(c):
    b0, b1 = c.recv(2); n = b1 & 0x7f
    if n == 126: n = struct.unpack('>H', c.recv(2))[0]
    m = c.recv(4); d = b''
    while len(d) < n: d += c.recv(n - len(d))
    return bytes(x ^ m[i % 4] for i, x in enumerate(d)).decode()
s = socket.socket(); s.setsockopt(socket.SOL_SOCKET, socket.SO_REUSEADDR, 1); s.bind(('127.0.0.1', 9997)); s.listen(1)
c, _ = s.accept(); req = b''
while b'\r\n\r\n' not in req: req += c.recv(1024)
key = [l.split(b': ')[1] for l in req.split(b'\r\n') if l.lower().startswith(b'sec-websocket-key')][0]
acc = base64.b64encode(hashlib.sha1(key + b'258EAFA5-E914-47DA-95CA-C5AB0DC11B85').digest())
c.sendall(b'HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: ' + acc + b'\r\n\r\n')
streaming = False; lock = threading.Lock()
DIR = [{"Path": "/worm/MED17_1_1_DTC.csv", "Size": "379", "Info": "Read fault codes"},
       {"Path": "/worm/MED17_1_1_Reset.csv", "Size": "669", "Info": "Clear fault codes"},
       {"Path": "/worm/MED17_1_1_FlashData.csv", "Size": "2947", "Info": "Cal flash stage 0"}]
def reader():
    global streaming
    try:
        while True:
            m = recv(c)
            if m != 'signal': print('CMD', m, flush=True)
            with lock:
                if m == 'init':
                    send(c, 1, json.dumps([{"VER": {"obdFirm": "test", "obdInfo": "VAG MED17_1_1 test"}}], separators=(',', ':')).encode())
                    send(c, 1, json.dumps([{"ECUS": {"list": ["MED17_1_1"]}}], separators=(',', ':')).encode())
                    send(c, 1, json.dumps([{"DIR": DIR, "FRE": 1, "TOT": 2}], separators=(',', ':')).encode())
                elif m == 'ds2start': time.sleep(0.2); send(c, 1, layout_txt.encode()); streaming = True
                elif m == 'ds2stop': streaming = False
                elif m == 'run/worm/MED17_1_1_DTC.csv':
                    def run():
                        for t in ['*[Connecting to ECU', '*Reading fault codes'] + ['*_z' + x if x[0] == 'P' else '*_y' + x for x in codes] + ['*Done', 'notbusy']:
                            time.sleep(0.4)
                            with lock: send(c, 1, t.encode())
                    threading.Thread(target=run, daemon=True).start()
                elif m == 'run/worm/MED17_1_1_Reset.csv':
                    def clear():
                        global codes
                        for t in ['*[Connecting to ECU', '*Clearing fault codes', '*Done', 'notbusy']:
                            time.sleep(0.4)
                            with lock: send(c, 1, t.encode())
                        codes = []
                    threading.Thread(target=clear, daemon=True).start()
                elif m.startswith('run'):
                    print('UNEXPECTED RUN', m, flush=True); send(c, 1, b'*refused by mock')
    except Exception: pass
threading.Thread(target=reader, daemon=True).start()
t = 0; dt = 1/80; i = 0
while t < float(sys.argv[4]) if len(sys.argv) > 4 else 30:
    if streaming:
        with lock:
            r1 = bytearray(base[1]); r1[1:5] = int(t * 1000).to_bytes(4, 'little'); send(c, 2, bytes(r1))
            if i % 8 == 0: r2 = bytearray(base[2]); r2[1:5] = int(t * 1000).to_bytes(4, 'little'); send(c, 2, bytes(r2))
        i += 1
    t += dt; time.sleep(dt)
c.close()
