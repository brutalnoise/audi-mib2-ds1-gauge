#!/usr/bin/env python3
"""Turn javac --release 8 class files into Java 1.4 class files (version 48.0) for the MMI's
J9 / Foundation 1.1 runtime, and refuse anything that needs a newer runtime.

- sets the class version to 48.0
- removes StackMapTable (Java 6+ verifier data; a 1.4 verifier infers types itself)
- fails on: invokedynamic / method handles, class literals (ldc of a class), and calls to
  well-known 1.5+ classes and methods (StringBuilder, boxing valueOf, Iterable, ...)

usage: to_java14.py <class files...>     (rewrites them in place)
"""
import struct, sys

BANNED_CLASSES = ('java/lang/StringBuilder', 'java/lang/Iterable', 'java/lang/Enum',
                  'java/util/concurrent/', 'java/lang/annotation/', 'java/lang/invoke/')
BANNED_METHODS = {('java/lang/Integer', 'valueOf'), ('java/lang/Long', 'valueOf'),
                  ('java/lang/Boolean', 'valueOf'), ('java/lang/String', 'contains'),
                  ('java/lang/String', 'isEmpty'), ('java/lang/String', 'format')}

# instruction lengths (opcode -> total bytes, 0 = special)
L = [1] * 256
for op in (0x10, 0x12, 0x15, 0x16, 0x17, 0x18, 0x19, 0x36, 0x37, 0x38, 0x39, 0x3a, 0xa9, 0xbc): L[op] = 2
for op in (0x11, 0x13, 0x14, 0x84, 0xb2, 0xb3, 0xb4, 0xb5, 0xb6, 0xb7, 0xb8, 0xbb, 0xbd, 0xc0, 0xc1, 0xc6, 0xc7): L[op] = 3
for op in range(0x99, 0xa9): L[op] = 3
L[0xc5] = 4; L[0xb9] = 5; L[0xba] = 5; L[0xc8] = 5; L[0xc9] = 5
L[0xaa] = L[0xab] = L[0xc4] = 0


def convert(path):
    d = bytearray(open(path, 'rb').read())
    assert d[:4] == b'\xca\xfe\xba\xbe', path
    p = 10
    n = struct.unpack('>H', d[8:10])[0]
    cp = [None] * n
    i = 1
    while i < n:
        t = d[p]
        if t == 1:
            ln = struct.unpack('>H', d[p + 1:p + 3])[0]; cp[i] = (1, d[p + 3:p + 3 + ln].decode('utf8', 'replace')); p += 3 + ln
        elif t in (3, 4): cp[i] = (t, None); p += 5
        elif t in (5, 6): cp[i] = (t, None); p += 9; i += 1
        elif t in (7, 8, 16, 19, 20): cp[i] = (t, struct.unpack('>H', d[p + 1:p + 3])[0]); p += 3
        elif t in (9, 10, 11, 12, 17, 18): cp[i] = (t, struct.unpack('>HH', d[p + 1:p + 5])); p += 5
        elif t == 15: cp[i] = (t, None); p += 4
        else: raise SystemExit('%s: unknown constant tag %d' % (path, t))
        i += 1
    errors = []
    utf = lambda k: cp[k][1]
    for k, e in enumerate(cp):
        if not e: continue
        if e[0] in (15, 16, 17, 18): errors.append('invokedynamic / method handle')
        if e[0] == 7 and utf(e[1]).startswith(BANNED_CLASSES): errors.append('uses ' + utf(e[1]))
        if e[0] in (10, 11):
            cls = utf(cp[e[1][0]][1]); name = utf(cp[e[1][1]][1][0])
            if (cls, name) in BANNED_METHODS: errors.append('calls %s.%s' % (cls, name))
    hdr_end = p
    p += 6
    p += 2 + 2 * struct.unpack('>H', d[p:p + 2])[0]                     # interfaces

    def attrs(p, code_owner):
        cnt = struct.unpack('>H', d[p:p + 2])[0]; p += 2
        out = []
        for _ in range(cnt):
            nm, ln = struct.unpack('>HI', d[p:p + 6]); name = utf(nm)
            body = d[p + 6:p + 6 + ln]
            if name == 'StackMapTable':
                pass
            elif name == 'Code':
                ms, ml, cl = struct.unpack('>HHI', body[:8]); code = body[8:8 + cl]
                scan(code, path, errors)
                q = 8 + cl; et = struct.unpack('>H', body[q:q + 2])[0]; q += 2 + 8 * et
                sub = attrs_bytes(body, q)
                newbody = body[:8 + cl] + body[8 + cl:q] + sub
                out.append(struct.pack('>HI', nm, len(newbody)) + newbody)
            else:
                out.append(bytes(d[p:p + 6 + ln]))
            p += 6 + ln
        return p, struct.pack('>H', len(out)) + b''.join(out)

    def attrs_bytes(body, q):
        cnt = struct.unpack('>H', body[q:q + 2])[0]; q += 2; out = []
        for _ in range(cnt):
            nm, ln = struct.unpack('>HI', body[q:q + 6])
            if utf(nm) != 'StackMapTable': out.append(bytes(body[q:q + 6 + ln]))
            q += 6 + ln
        return struct.pack('>H', len(out)) + b''.join(out)

    def scan(code, path, errors):
        j = 0
        while j < len(code):
            op = code[j]
            if op in (0x12, 0x13):
                idx = code[j + 1] if op == 0x12 else struct.unpack('>H', code[j + 1:j + 3])[0]
                if cp[idx] and cp[idx][0] == 7: errors.append('class literal (ldc class)')
            if op == 0xba: errors.append('invokedynamic')
            if op in (0xaa, 0xab):
                k = j + 1 + ((4 - (j + 1) % 4) % 4)
                if op == 0xaa:
                    lo, hi = struct.unpack('>ii', code[k + 4:k + 12]); j = k + 12 + 4 * (hi - lo + 1)
                else:
                    np_ = struct.unpack('>i', code[k + 4:k + 8])[0]; j = k + 8 + 8 * np_
                continue
            if op == 0xc4:
                j += 6 if code[j + 1] == 0x84 else 4
                continue
            j += L[op]

    out = bytearray(d[:hdr_end])
    q = hdr_end + 6
    q += 2 + 2 * struct.unpack('>H', d[q:q + 2])[0]
    out += d[hdr_end:q]
    for _ in range(2):                                                   # fields, then methods
        cnt = struct.unpack('>H', d[q:q + 2])[0]; out += d[q:q + 2]; q += 2
        for _ in range(cnt):
            out += d[q:q + 6]; q += 6
            q, a = attrs(q, True); out += a
    q, a = attrs(q, False); out += a
    if errors:
        raise SystemExit('%s: needs a newer Java runtime: %s' % (path, ', '.join(sorted(set(errors)))))
    out[4:8] = struct.pack('>HH', 0, 48)
    open(path, 'wb').write(out)
    print('%s: Java 1.4 class (%d -> %d bytes)' % (path.split('/')[-1], len(d), len(out)))


for f in sys.argv[1:]:
    convert(f)
