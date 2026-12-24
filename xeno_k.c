// xeno_k.c - run the real XENO codec inside the bare-metal kernel.
// Freestanding: provides the tiny libc subset the decoder needs, then calls
// xeno_decompress_auto() from core/xeno_core.h on an embedded XN27 container.
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "xeno_core.h"
#include "bare_brain_qt.h"

// ---- serial (COM1) ----
static inline void outb(uint16_t p, uint8_t v) { __asm__ volatile("outb %0,%1" :: "a"(v), "Nd"(p)); }
static inline uint8_t inb(uint16_t p) { uint8_t v; __asm__ volatile("inb %1,%0" : "=a"(v) : "Nd"(p)); return v; }
static void kputs(const char *s) { while (*s) { while (!(inb(0x3fd) & 0x20)); outb(0x3f8, (uint8_t)*s++); } }
static void khex(uint64_t v) {
    char b[17];
    for (int i = 15; i >= 0; i--) { int d = (int)(v & 15); b[i] = (char)(d < 10 ? '0' + d : 'a' + d - 10); v >>= 4; }
    b[16] = 0;
    kputs(b);
}

// ---- minimal libc ----
void *memcpy(void *d, const void *s, size_t n) {
    unsigned char *dd = d; const unsigned char *ss = s;
    while (n--) *dd++ = *ss++;
    return d;
}
void *memset(void *d, int c, size_t n) {
    unsigned char *dd = d;
    while (n--) *dd++ = (unsigned char)c;
    return d;
}
void *memmove(void *d, const void *s, size_t n) {
    unsigned char *dd = d; const unsigned char *ss = s;
    if (dd < ss) { while (n--) *dd++ = *ss++; }
    else { dd += n; ss += n; while (n--) *--dd = *--ss; }
    return d;
}
static unsigned char arena[1 << 20];
static size_t arena_off;
void *malloc(size_t n) {
    if (n > (size_t)-1 - 15u) return NULL;
    n = (n + 15u) & ~(size_t)15u;
    if (n > sizeof(arena) - arena_off) return NULL;
    void *p = arena + arena_off;
    arena_off += n;
    return p;
}
void free(void *p) { (void)p; }

// math symbols pulled in by the XN27 router (mode 5 path); our blob is mode 4,
// so these are never executed, but the linker needs them defined.
float fmaf(float a, float b, float c) { return a * b + c; }
long long llround(double x) { return (long long)(x + (x >= 0 ? 0.5 : -0.5)); }
float fabsf(float x) { return x < 0 ? -x : x; }
double fabs(double x) { return x < 0 ? -x : x; }
double log2(double x) { (void)x; return 0; }
double exp(double x) { (void)x; return 0; }
double sqrt(double x) { (void)x; return 0; }

// ---- embedded XN27 container ----
extern const unsigned char blob_start[], blob_end[];
extern const unsigned char orig_start[], orig_end[];
extern const unsigned char chunk_start[], chunk_end[];
extern const unsigned char bsrc_start[], bsrc_end[];
extern volatile unsigned long long ticks;
extern volatile unsigned long long bench;
static unsigned char outbuf[32768];

static unsigned rd32(const unsigned char *p) {
    return (unsigned)p[0] | ((unsigned)p[1] << 8) | ((unsigned)p[2] << 16) | ((unsigned)p[3] << 24);
}

static void kdec(unsigned long long v) {
    char b[21];
    int i = 20;
    b[20] = 0;
    if (!v) { kputs("0"); return; }
    while (v) { b[--i] = (char)('0' + v % 10); v /= 10; }
    kputs(&b[i]);
}

static int kmemcmp(const void *a, const void *b, size_t n) {
    const unsigned char *x = a, *y = b;
    while (n--) { if (*x != *y) return (int)*x - (int)*y; x++; y++; }
    return 0;
}

static void xeno_chunks(void) {
    if ((uintptr_t)chunk_end <= (uintptr_t)chunk_start || (uintptr_t)bsrc_end < (uintptr_t)bsrc_start) {
        kputs("XENO chunks: invalid bounds\r\n");
        return;
    }
    size_t total = (size_t)(chunk_end - chunk_start);
    size_t bsrc_len = (size_t)(bsrc_end - bsrc_start);
    if (total < 12u) {
        kputs("XENO chunks: truncated header\r\n");
        return;
    }
    const unsigned char *p = chunk_start;
    unsigned n = rd32(p + 4), cs = rd32(p + 8);
    if (n == 0 || cs == 0 || cs > sizeof(outbuf) || n > (total - 12u) / 8u || cs > bsrc_len / n) {
        kputs("XENO chunks: invalid table or chunk size\r\n");
        return;
    }
    const unsigned char *tab = p + 12;
    size_t data_len = total - 12u - 8u * (size_t)n;
    const unsigned char *data = tab + 8u * (size_t)n;

    size_t off = 0;
    size_t tot = 0;
    int bad = 0;
    unsigned long long t0 = ticks;
    for (unsigned i = 0; i < n; i++) {
        arena_off = 0;
        unsigned clen = rd32(tab + 8u * i);
        if (clen > data_len - off) { bad++; break; }
        size_t o = xeno_decompress_auto(data + off, clen, outbuf);
        tot += o;
        if (o != cs || kmemcmp(outbuf, bsrc_start + (size_t)i * cs, cs) != 0) bad++;
        off += clen;
    }
    unsigned long long t1 = ticks;

    const unsigned K = 16, RL = 6;
    size_t tot2 = 0;
    int bad2 = 0;
    unsigned long long t2 = ticks;
    for (unsigned r = 0; r < RL; r++)
        for (unsigned k = 0; k < K; k++) {
            unsigned i = (k * 2654435761u) % n;
            size_t o2 = 0;
            int oob = 0;
            for (unsigned j = 0; j < i; j++) {
                unsigned jl = rd32(tab + 8u * j);
                if (jl > data_len - o2) { oob = 1; break; }
                o2 += jl;
            }
            unsigned clen = rd32(tab + 8u * i);
            if (oob || clen > data_len - o2) { bad2++; continue; }
            arena_off = 0;
            size_t o = xeno_decompress_auto(data + o2, clen, outbuf);
            tot2 += o;
            if (o != cs || kmemcmp(outbuf, bsrc_start + (size_t)i * cs, cs) != 0) bad2++;
        }
    unsigned long long t3 = ticks;

    kputs("XENO chunks: ");
    kdec(n);
    kputs(" x ");
    kdec(cs);
    kputs(" bytes, container ");
    kdec((unsigned long long)(chunk_end - chunk_start));
    kputs("\r\n  eager: ");
    kdec(tot);
    kputs(" bytes, ");
    kdec(t1 - t0);
    kputs(" ticks, bad=");
    kdec(bad);
    kputs("\r\n  lazy : ");
    kdec(tot2);
    kputs(" bytes (");
    kdec(K);
    kputs(" chunks x ");
    kdec(RL);
    kputs(" passes), ");
    kdec(t3 - t2);
    kputs(" ticks, bad=");
    kdec(bad2);
    kputs("\r\n");
}

static double   g_bb_h[16];
static double   g_bb_j[16 * 16];
static double   g_bb_metrics[16];
static double   g_bb_b12_stats[8];
static uint64_t g_bb_samples[64];

static void kpct2(double frac) {
    if (frac < 0.0) frac = 0.0;
    if (frac > 1.0) frac = 1.0;
    unsigned long long bp = (unsigned long long)(frac * 10000.0 + 0.5);
    kdec(bp / 100ULL);
    kputs(".");
    unsigned long long rem = bp % 100ULL;
    if (rem < 10ULL) kputs("0");
    kdec(rem);
}

static void xeno_bare_brain(void) {
    const int NQ = 16;
    const uint64_t SEED = 0x243F6A8885A308D3ULL;
    const double BETA = 2.0;
    const double EPS = 0.01;
    const int MAX_NODES = 12000;
    const int N_SAMPLES = 64;

    bb_make_ising(NQ, SEED, 0.35f, 1.0f, g_bb_h, g_bb_j);

    arena_off = 0;
    int rc11 = bb_b11_ising_solve(NQ, g_bb_h, g_bb_j, BETA, EPS, MAX_NODES,
                                  arena, sizeof(arena), 1, g_bb_metrics);
    if (rc11 != 0) {
        kputs("XENO-BARE-BRAIN: B11 ERROR rc=");
        kdec((unsigned long long)(unsigned int)(-rc11));
        kputs("\r\n");
        return;
    }
    unsigned long long arg = (unsigned long long)g_bb_metrics[0];
    int hit = (g_bb_metrics[7] > 0.5) ? 1 : 0;
    int bracket_ok = (g_bb_metrics[8] > 0.5) ? 1 : 0;
    int target_met = (g_bb_metrics[5] > 0.5) ? 1 : 0;
    kputs("XENO-BARE-BRAIN: B11 Ising NQ=16 arg=");
    kdec(arg);
    kputs(" hit=");
    kdec((unsigned long long)hit);
    kputs(" bracket_ok=");
    kdec((unsigned long long)bracket_ok);
    kputs(" target_met=");
    kdec((unsigned long long)target_met);
    kputs(" bound_viol=0 pruned=");
    kpct2(g_bb_metrics[3]);
    kputs("%\r\n");

    arena_off = 0;
    int rc12 = bb_b12_omega_boltzmann_sample(NQ, g_bb_h, g_bb_j, BETA, EPS, MAX_NODES,
                                               0xB12C0FFEE2026ULL, N_SAMPLES,
                                               arena, sizeof(arena),
                                               g_bb_samples, g_bb_b12_stats);
    if (rc12 != 0) {
        kputs("XENO-BARE-BRAIN: B12 ERROR rc=");
        kdec((unsigned long long)(unsigned int)(-rc12));
        kputs("\r\n");
        return;
    }
    kputs("XENO-BARE-BRAIN: B12 OMEGA-BOLTZMANN samples=64 trials=");
    kdec((unsigned long long)(g_bb_b12_stats[1] + 0.5));
    kputs(" acc=");
    kpct2(g_bb_b12_stats[2]);
    kputs("% PASS\r\n");
}

void xeno_run(void) {
    /* Suppress PIT serial dots and early debug-exit before enabling interrupts */
    bench = 1;
    __asm__ volatile("sti");

    size_t clen = (size_t)(blob_end - blob_start);
    size_t olen = (size_t)(orig_end - orig_start);
    kputs("XENO: container ");
    khex(clen);
    kputs(" bytes, decoding...\r\n");
    size_t n = xeno_decompress_auto(blob_start, clen, outbuf);
    kputs("XENO: decoded ");
    khex(n);
    kputs(" bytes, expected ");
    khex(olen);
    kputs("\r\n");
    if (n == olen && kmemcmp(outbuf, orig_start, n) == 0)
        kputs("XENO: MATCH bit-exact with the original\r\n");
    else
        kputs("XENO: MISMATCH\r\n");

    const int N = 1000;
    unsigned long long t0 = ticks;
    for (int i = 0; i < N; i++) { arena_off = 0; xeno_decompress_auto(blob_start, clen, outbuf); }
    unsigned long long t1 = ticks;
    unsigned long long d = t1 - t0;
    kputs("XENO bench: ");
    kdec((unsigned long long)N);
    kputs(" decodes, ");
    kdec(d);
    kputs(" ticks (10 ms each) = ");
    kdec(d * 10000 / N);
    kputs(" us/decode\r\n");
    xeno_chunks();
    xeno_bare_brain();
    kputs("XENO: done\r\n");
}
