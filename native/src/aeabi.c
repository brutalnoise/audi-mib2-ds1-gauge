/* ARM EABI integer division helpers (normally from libgcc / compiler-rt). */
typedef unsigned long long u64;
static unsigned udiv(unsigned n, unsigned d, unsigned *rem) {
    unsigned q = 0, r = 0;
    if (d == 0) { if (rem) *rem = 0; return 0; }
    for (int i = 31; i >= 0; i--) { r = (r << 1) | ((n >> i) & 1); if (r >= d) { r -= d; q |= 1u << i; } }
    if (rem) *rem = r; return q;
}
unsigned __aeabi_uidiv(unsigned n, unsigned d) { return udiv(n, d, 0); }
int __aeabi_idiv(int n, int d) {
    int neg = (n < 0) ^ (d < 0);
    unsigned q = udiv(n < 0 ? -(unsigned)n : (unsigned)n, d < 0 ? -(unsigned)d : (unsigned)d, 0);
    return neg ? -(int)q : (int)q;
}
u64 __aeabi_uidivmod(unsigned n, unsigned d) { unsigned r; unsigned q = udiv(n, d, &r); return (u64)q | ((u64)r << 32); }
u64 __aeabi_idivmod(int n, int d) {
    unsigned r; int neg = (n < 0) ^ (d < 0);
    unsigned q = udiv(n < 0 ? -(unsigned)n : (unsigned)n, d < 0 ? -(unsigned)d : (unsigned)d, &r);
    int qs = neg ? -(int)q : (int)q; int rs = n < 0 ? -(int)r : (int)r;
    return (u64)(unsigned)qs | ((u64)(unsigned)rs << 32);
}

/* memory helpers the compiler may emit for struct/array copies */
static void bcopy_(void *d, const void *s, unsigned n) {
    volatile unsigned char *dd = d; const volatile unsigned char *ss = s;
    while (n--) *dd++ = *ss++;
}
static void bset_(void *d, int c, unsigned n) { volatile unsigned char *dd = d; while (n--) *dd++ = (unsigned char)c; }
void __aeabi_memcpy(void *d, const void *s, unsigned n) { bcopy_(d, s, n); }
void __aeabi_memcpy4(void *d, const void *s, unsigned n) { bcopy_(d, s, n); }
void __aeabi_memcpy8(void *d, const void *s, unsigned n) { bcopy_(d, s, n); }
void __aeabi_memset(void *d, unsigned n, int c) { bset_(d, c, n); }
void __aeabi_memset4(void *d, unsigned n, int c) { bset_(d, c, n); }
void __aeabi_memset8(void *d, unsigned n, int c) { bset_(d, c, n); }
void __aeabi_memclr(void *d, unsigned n) { bset_(d, 0, n); }
void __aeabi_memclr4(void *d, unsigned n) { bset_(d, 0, n); }
void __aeabi_memclr8(void *d, unsigned n) { bset_(d, 0, n); }
