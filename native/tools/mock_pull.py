# Mock DS1 (WebSocket port 9997) that replays the captured layout and frames
# but synthesises a full-throttle run 0 -> 210 km/h with a simple car model
# (constant wheel power, traction limit, drag, rolling resistance).
import socket, threading, hashlib, base64, sys, time, struct, json
layout_txt=open(sys.argv[1]).read().strip(); L={i['var']:i for i in json.loads(layout_txt)}
frames=[bytes.fromhex(l) for l in open(sys.argv[2]) if l.strip()]
base={f[0]:bytearray(f) for f in frames}
WHP=float(sys.argv[3]) if len(sys.argv)>3 else 430.0
M, CDA, CRR = 2035.0, 0.70, 0.012
def put(buf, var, value):
    it=L[var]; raw=int(round((value-it['metric_offset'])/it['metric_scaler']))
    n=it['byte_size']; raw &= (1<<(8*n))-1
    off=5+it['byte_offset']
    buf[off:off+n]=raw.to_bytes(n,'little')
def send(c, op, payload):
    h=bytes([0x80|op]); n=len(payload)
    if n<126: h+=bytes([n])
    elif n<65536: h+=bytes([126])+struct.pack('>H',n)
    else: h+=bytes([127])+struct.pack('>Q',n)
    c.sendall(h+payload)
def recv(c):
    b0,b1=c.recv(2); n=b1&0x7f
    if n==126: n=struct.unpack('>H',c.recv(2))[0]
    m=c.recv(4); d=b''
    while len(d)<n: d+=c.recv(n-len(d))
    return bytes(x^m[i%4] for i,x in enumerate(d)).decode()
s=socket.socket(); s.setsockopt(socket.SOL_SOCKET,socket.SO_REUSEADDR,1); s.bind(('127.0.0.1',9997)); s.listen(1)
c,_=s.accept()
req=b''
while b'\r\n\r\n' not in req: req+=c.recv(1024)
key=[l.split(b': ')[1] for l in req.split(b'\r\n') if l.lower().startswith(b'sec-websocket-key')][0]
acc=base64.b64encode(hashlib.sha1(key+b'258EAFA5-E914-47DA-95CA-C5AB0DC11B85').digest())
c.sendall(b'HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: '+acc+b'\r\n\r\n')
streaming=False
def reader():
    global streaming
    try:
        while True:
            m=recv(c)
            if m=='ds2start': time.sleep(0.3); send(c,1,layout_txt.encode()); streaming=True
            if m=='ds2stop': streaming=False
    except Exception: pass
threading.Thread(target=reader,daemon=True).start()
while not streaming: time.sleep(0.05)
dt=1/80; t=0.0; v=0.0; i=0; phase='idle'; tstart=None; t100=None; t200=None
while t<32:
    pedal=0.0; boost=-0.6; a=0.0
    if phase=='idle' and t>3: phase='run'; tstart=t
    if phase=='run':
        pedal=100.0
        a_power=(WHP*745.7/max(v,0.5) - 0.5*1.204*CDA*v*v - CRR*M*9.81)/M
        a=min(a_power, 8.0)
        boost=min(1.5,(t-tstart)*1.2-0.2)
        v+=a*dt
        if t100 is None and v*3.6>=100: t100=t-tstart
        if t200 is None and v*3.6>=200: t200=t-tstart-t100
        if v*3.6>=210: phase='coast'
    elif phase=='coast':
        v=max(0.0,v-6*dt)
    kmh=v*3.6
    rpm=900 if phase!='run' else 3000+((kmh*40)%3500)
    r1=bytearray(base[1]); ts=int(t*1000)
    r1[1:5]=ts.to_bytes(4,'little')
    for w in ('VehV_vWhlFrtL','VehV_vWhlFrtR','VehV_vWhlRrL'): put(r1,w,kmh)
    put(r1,'wped_w',pedal); put(r1,'nmot_w',rpm); put(r1,'psrg_w',962+boost*1000)
    send(c,2,bytes(r1))
    if i%8==0:
        r2=bytearray(base[2]); r2[1:5]=ts.to_bytes(4,'little'); send(c,2,bytes(r2))
    i+=1; t+=dt; time.sleep(dt)
print('model: 0-100 %.2f s, 100-200 %.2f s, wheel power %.0f hp'%(t100 or -1, t200 or -1, WHP), flush=True)
time.sleep(1); c.close()
