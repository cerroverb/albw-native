/* the C library functions our objects call, for the emulated PC */
typedef unsigned int u; typedef unsigned char b;
void *memset(void *d, int c, u n) { volatile b *p = d; while (n--) *p++ = c; return d; }
void *memcpy(void *d, const void *s, u n) { volatile b *p = d; const b *q = s; while (n--) *p++ = *q++; return d; }
void *memmove(void *d, const void *s, u n) { volatile b *p = d; const b *q = s; if (p < q) while (n--) *p++ = *q++; else while (n--) p[n] = q[n]; return d; }
int memcmp(const void *x, const void *y, u n) { const b *p = x, *q = y; for (; n; n--, p++, q++) if (*p != *q) return *p - *q; return 0; }
u strlen(const char *s) { u n = 0; while (s[n]) n++; return n; }
int strcmp(const char *s, const char *t) { while (*s && *s == *t) s++, t++; return (b)*s - (b)*t; }
float sqrtf(float x) { __asm__("sqrtss %1, %0" : "=x"(x) : "x"(x)); return x; }
double sqrt(double x) { __asm__("sqrtsd %1, %0" : "=x"(x) : "x"(x)); return x; }
float fabsf(float x) { return x < 0 ? -x : x; }
u albw_tls(void) { return *(volatile u *)0x6D030040; }                    /* pccpu.py: the thread's block of the game */
_Bool hasExclusiveAccess(void *p) { return 1; }
void ExclusiveAccess(void *p) { }
void ClearExclusiveLocal(void) { }
char *getenv(const char *n) { return 0; }
int atomic_int_dummy;
float floorf(float x) { float r = (float)(int)x; return x < -8388608.0f || x > 8388608.0f ? x : r > x ? r - 1 : r; }
float ceilf(float x) { return -floorf(-x); }
double fabs(double x) { return x < 0 ? -x : x; }
int abs(int x) { return x < 0 ? -x : x; }
void *stderr, *stdout;
int fprintf(void *f, const char *s, ...) { return 0; }
int snprintf(char *d, u n, const char *s, ...) { if (n) *d = 0; return 0; }
int printf(const char *s, ...) { return 0; }
int fflush(void *f) { return 0; }
u pthread_self(void) { return 1; }
int pthread_once(int *o, void (*f)(void)) { if (!*o) { *o = 1; f(); } return 0; }
int pthread_mutex_lock(void *m) { return 0; }
int pthread_mutex_unlock(void *m) { return 0; }
int atoi(const char *s) { int n = 0, m = *s == '-'; s += m; while (*s >= '0' && *s <= '9') n = n * 10 + *s++ - '0'; return m ? -n : n; }
u fwrite(const void *p, u n, u m, void *f) { return m; }
int fputs(const char *s, void *f) { return 0; }
int putchar(int c) { return c; }
int puts(const char *s) { return 0; }
float *albw_s012_get(void) { return (float *)0x6D000200; }                /* pccpu.py: filled after every call */
void albw_x87_guard(const char *where, void *ra) { }
u albw_code_lo = 0, albw_code_hi = 0xFFFFFFFF;                            /* native/robust: no pointer is refused for not being code */
void albw_code_range_init(void) { }
void albw_delegate_bad(const char *dlg, const void *fn) { }
void albw_x87_clear(void) { __asm__ volatile("fninit"); }
int __cxa_guard_acquire(u *g) { return *g ? 0 : (*g = 1); }                /* as the game's own (EU 100174) */
void __cxa_guard_release(u *g) { }
unsigned long long __udivmoddi4(unsigned long long x, unsigned long long y, unsigned long long *rest) {
    unsigned long long q = 0, r = 0;
    for (int i = 63; i >= 0; i--) { r = r << 1 | (x >> i & 1); if (r >= y) r -= y, q |= 1ull << i; }
    if (rest) *rest = r;
    return q;
}
unsigned long long __udivdi3(unsigned long long x, unsigned long long y) { return __udivmoddi4(x, y, 0); }
unsigned long long __umoddi3(unsigned long long x, unsigned long long y) { unsigned long long r; __udivmoddi4(x, y, &r); return r; }
long long __divdi3(long long a, long long b) { long long q = __udivmoddi4(a < 0 ? -a : a, b < 0 ? -b : b, 0); return (a < 0) != (b < 0) ? -q : q; }
long long __moddi3(long long a, long long b) { unsigned long long r; __udivmoddi4(a < 0 ? -a : a, b < 0 ? -b : b, &r); return a < 0 ? -(long long)r : (long long)r; }
float fmodf(float x, float y) {                                           /* bit by bit: the emulated fprem is not exact */
    union { float f; u i; } a = {x}, b = {y};
    u s = a.i & 0x80000000, m, n; int e = a.i >> 23 & 255, f = b.i >> 23 & 255;
    if (b.i << 1 == 0 || e == 255 || y != y) return (x * y) / (x * y);
    if (a.i << 1 <= b.i << 1) return a.i << 1 == b.i << 1 ? 0 * x : x;
    m = a.i & 0x7FFFFF; n = b.i & 0x7FFFFF;
    if (e) m |= 0x800000; else for (e = 1; !(m & 0x800000); e--) m <<= 1;
    if (f) n |= 0x800000; else for (f = 1; !(n & 0x800000); f--) n <<= 1;
    for (;; e--) { if (m >= n) m -= n; if (e == f) break; m <<= 1; }
    if (!m) return 0 * x;
    while (!(m & 0x800000)) m <<= 1, e--;
    a.i = s | (e > 0 ? (u)e << 23 | (m & 0x7FFFFF) : m >> (1 - e));
    return a.f;
}
u albw_vram_base(void) { return 0x1F000000; }                              /* the 3DS's video memory: there, where the PC has room for it */
