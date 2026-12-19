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
# Car model. MOCK_REAL=1: gears, shifts (0.25 s without drive, rpm drop), a power curve over
# rpm and noisy wheel speeds. MOCK_SPIN=1 adds wet-road wheelspin after each shift: all four
# wheels run ahead of the car for about 0.4 s (quattro), rpm follows the wheels.
import os, random
REAL = os.environ.get('MOCK_REAL') == '1'; SPIN = os.environ.get('MOCK_SPIN') == '1'
# MOCK_SLIP=<pct>: clutch slips that much under full throttle from 4th gear up (rpm runs ahead of the wheels)
# MOCK_KNOCK=1: knock correction -1.8 deg at 2500 rpm (should be ignored) and -3.4 deg at 5600 rpm in each gear
SLIP = float(os.environ.get('MOCK_SLIP', '0')); KNOCK = os.environ.get('MOCK_KNOCK') == '1'
# MOCK_WEAK_B2=<bar>: bank 2's turbo stays that far below the boost target (wastegate closes harder)
WEAK_B2 = float(os.environ.get('MOCK_WEAK_B2', '0'))
random.seed(7)
GEARS = [0, 114, 67, 45.5, 33.8, 26.4, 21, 16]      # rpm per km/h, roughly an S6 7-speed (6600 rpm: 58/98/145/195 km/h)
def shape(rpm):                                        # fraction of peak power over rpm
    if rpm < 2000: return 0.35
    if rpm < 5800: return 0.55 + 0.45 * (rpm - 2000) / 3800
    return max(0.8, 1.0 - (rpm - 5800) / 4000)
dt=1/80; t=0.0; v=0.0; i=0; phase='idle'; tstart=None; t100=None; t200=None
gear=1; shiftEnd=-1; spinStart=-1; peakSeen=0.0
while t<(40 if REAL else 32):
    pedal=0.0; boost=-0.6; a=0.0; extra=0.0
    if phase=='idle' and t>3: phase='run'; tstart=t
    if phase=='run':
        pedal=100.0
        if REAL:
            rpm_car = max(v*3.6*GEARS[gear], 1500)
            if rpm_car > 6600 and gear < 7: gear += 1; shiftEnd = t + 0.25; spinStart = t + 1.2
            P = WHP*745.7*shape(rpm_car)
            if t < shiftEnd: P = 0.0
            peakSeen = max(peakSeen, P/745.7)
        else:
            P = WHP*745.7
        a_power=(P/max(v,0.5) - 0.5*1.204*CDA*v*v - CRR*M*9.81)/M
        a=min(a_power, 8.0)
        boost=min(1.5,(t-tstart)*1.2-0.2)
        v+=a*dt
        if t100 is None and v*3.6>=100: t100=t-tstart
        if t200 is None and v*3.6>=200: t200=t-tstart-t100
        if v*3.6>=210: phase='coast'
        if SPIN and spinStart > 0 and 0 <= t-spinStart < 0.4:      # wheels run ahead, then hook up
            x = (t-spinStart)/0.4; extra = 5.0*(x/0.35 if x < 0.35 else (1-x)/0.65)
    elif phase=='coast':
        v=max(0.0,v-6*dt)
    kmh=v*3.6
    wheel = kmh + extra
    if REAL:
        rpm = 900 if phase!='run' else (wheel*GEARS[gear] if t >= shiftEnd else wheel*GEARS[gear]*1.02)
        if phase=='run' and SLIP and gear >= 4 and t > shiftEnd + 0.5: rpm *= 1 + SLIP/100
        noise = lambda: random.gauss(0, 0.08)
    else:
        rpm=900 if phase!='run' else 3000+((kmh*40)%3500)
        noise = lambda: 0.0
    r1=bytearray(base[1]); ts=int(t*1000)
    r1[1:5]=ts.to_bytes(4,'little')
    for w in ('VehV_vWhlFrtL','VehV_vWhlFrtR','VehV_vWhlRrL'): put(r1,w,max(0.0,wheel+noise()))
    put(r1,'wped_w',pedal); put(r1,'nmot_w',max(rpm,0)); put(r1,'psrg_w',962+boost*1000)
    tgt = 962 + (1450 if phase=='run' and t-tstart > 0.6 else 0)
    act = 962 + max(boost,0)*1000*0.97 if phase=='run' else 962
    put(r1,'pvdg1_w', act); put(r1,'pvdg2_w', max(962, act - WEAK_B2*1000))
    put(r1,'tvldste_w', (95 if WEAK_B2 else 72) if phase=='run' else 10)
    send(c,2,bytes(r1))
    if i%8==0:
        r2=bytearray(base[2]); r2[1:5]=ts.to_bytes(4,'little'); put(r2,'VehV_vWhlRrR',max(0.0,wheel+noise()))
        if REAL: put(r2,'gangi',gear if phase=='run' else 0)
        put(r2,'Oil_lvl',7.5); put(r2,'pvds_w',tgt); put(r2,'pu_w',962)
        k = 0.0
        if KNOCK and phase=='run' and 2400 < rpm < 2700: k = -1.8
        if KNOCK and phase=='run' and 5500 < rpm < 5800: k = -3.4
        for w in ('wkrv','wkrv_2','wkrv_3','wkrv_4','wkrv_5','wkrv_6','wkrv_7','wkrv_8'): put(r2,w,k if w=='wkrv_3' else 0.0)
        send(c,2,bytes(r2))
    i+=1; t+=dt; time.sleep(dt)
if REAL: print('true peak wheel power %.0f hp' % peakSeen, flush=True)
print('model: 0-100 %.2f s, 100-200 %.2f s, wheel power %.0f hp'%(t100 or -1, t200 or -1, WHP), flush=True)
time.sleep(1); c.close()
