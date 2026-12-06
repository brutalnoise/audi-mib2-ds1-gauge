# Mock DS1 for the show/hide triggers: stationary car, scripted stalk / pedal events.
import socket, threading, hashlib, base64, sys, time, struct, json
layout_txt=open(sys.argv[1]).read().strip(); L={i['var']:i for i in json.loads(layout_txt)}
frames=[bytes.fromhex(l) for l in open(sys.argv[2]) if l.strip()]
base={f[0]:bytearray(f) for f in frames}
def put(buf, var, value):
    it=L[var]; raw=int(round((value-it['metric_offset'])/it['metric_scaler'])); n=it['byte_size']
    raw &= (1<<(8*n))-1; off=5+it['byte_offset']; buf[off:off+n]=raw.to_bytes(n,'little')
def send(c, op, p):
    n=len(p); h=bytes([0x80|op])+(bytes([n]) if n<126 else bytes([126])+struct.pack('>H',n)); c.sendall(h+p)
def recv(c):
    b0,b1=c.recv(2); n=b1&0x7f
    if n==126: n=struct.unpack('>H',c.recv(2))[0]
    m=c.recv(4); d=b''
    while len(d)<n: d+=c.recv(n-len(d))
    return bytes(x^m[i%4] for i,x in enumerate(d)).decode()
s=socket.socket(); s.setsockopt(socket.SOL_SOCKET,socket.SO_REUSEADDR,1); s.bind(('127.0.0.1',9997)); s.listen(1)
c,_=s.accept(); req=b''
while b'\r\n\r\n' not in req: req+=c.recv(1024)
key=[l.split(b': ')[1] for l in req.split(b'\r\n') if l.lower().startswith(b'sec-websocket-key')][0]
acc=base64.b64encode(hashlib.sha1(key+b'258EAFA5-E914-47DA-95CA-C5AB0DC11B85').digest())
c.sendall(b'HTTP/1.1 101 Switching Protocols\r\nUpgrade: websocket\r\nConnection: Upgrade\r\nSec-WebSocket-Accept: '+acc+b'\r\n\r\n')
streaming=False
def reader():
    global streaming
    try:
        while True:
            if recv(c)=='ds2start': time.sleep(0.3); send(c,1,layout_txt.encode()); streaming=True
    except Exception: pass
threading.Thread(target=reader,daemon=True).start()
while not streaming: time.sleep(0.05)
def stalk(t):
    for a,b,v in [(5.0,5.3,8),(5.7,6.0,8),           # double tap  -> toggle (show)
                  (9.0,11.5,8),                       # hold 2.5 s  -> nothing
                  (13.0,13.3,4),                      # single tap  -> nothing
                  (20.0,20.25,2),(20.6,20.9,2)]:     # double tap  -> toggle (hide)
        if a<=t<b: return v
    return 0
def pedal(t):
    for a in (15.0,15.8,16.6):                        # three blips -> toggle (show)
        if a<=t<a+0.35: return 80
    return 0
dt=1/80; t=0; i=0
while t<24:
    r1=bytearray(base[1]); ts=int(t*1000); r1[1:5]=ts.to_bytes(4,'little')
    for w in ('VehV_vWhlFrtL','VehV_vWhlFrtR','VehV_vWhlRrL'): put(r1,w,0)
    put(r1,'wped_w',pedal(t)); put(r1,'nmot_w',800); send(c,2,bytes(r1))
    if i%8==0:
        r2=bytearray(base[2]); r2[1:5]=ts.to_bytes(4,'little'); put(r2,'CrC_stKey',stalk(t)); send(c,2,bytes(r2))
    i+=1; t+=dt; time.sleep(dt)
c.close()
