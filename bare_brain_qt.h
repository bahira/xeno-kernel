/* bare_brain_qt.h — Freestanding Ring-0 UEFI Quantum-Thermo + OMEGA-BOLTZMANN engine
 *
 * Unites:
 *   - xpv4-quantum-d128 / xeno-arch B11 QUANTUM-THERMO-EBM
 *     (O(NQ) RAM exact Ising Branch-and-Bound + max-heap Edmundson-Madansky THERMO_CERTIFIED(eps))
 *   - xeno-arch B12 OMEGA-BOLTZMANN
 *     (Exact zero-MCMC i.i.d. Boltzmann sampler via monotonic telescoping envelope descent)
 *
 * Constraints:
 *   - Zero OS, zero libc, zero libm, zero malloc, zero long double
 *   - All context/matrices/work buffers live in static BSS (stack frames < 1 KiB, no __chkstk_ms)
 *   - Pure IEEE-754 double math (0 external imports)
 */
#ifndef XENO_BARE_BRAIN_QT_H
#define XENO_BARE_BRAIN_QT_H

#include <stdint.h>
#include <stddef.h>

#define BB_MAX_NQ   20
#define BB_LEAF_REM 4
#define BB_DBL_EPS  2.22044604925031308085e-16
#define BB_INF      1e308
#define BB_LN2      0.69314718055994530942
#define BB_PI       3.14159265358979323846

/* ---------- Freestanding IEEE-754 double math ---------- */

static inline double bb_fabs(double x) {
    return x < 0.0 ? -x : x;
}

static inline int bb_isfinite(double x) {
    union { double d; uint64_t u; } v;
    v.d = x;
    return ((v.u >> 52) & 0x7FFULL) != 0x7FFULL;
}

static inline double bb_ldexp_int(double m, int k) {
    if (k > 1023) return BB_INF;
    if (k < -1074) return 0.0;
    union { double d; uint64_t u; } s;
    if (k >= -1022) {
        s.u = (uint64_t)(k + 1023) << 52;
        return m * s.d;
    }
    s.u = 1ULL << 52; /* 2^-1022 */
    double res = m * s.d;
    int rem = k + 1022;
    if (rem >= -1022) {
        s.u = (uint64_t)(rem + 1023) << 52;
        return res * s.d;
    }
    return 0.0;
}

static inline double bb_sqrt(double x) {
    if (x <= 0.0) return 0.0;
    union { double d; uint64_t u; } v;
    v.d = x;
    v.u = (v.u >> 1) + 0x1FF8000000000000ULL;
    double y = v.d;
    for (int i = 0; i < 6; i++) y = 0.5 * (y + x / y);
    return y;
}

static inline double bb_exp(double x) {
    if (x < -740.0) return 0.0;
    if (x > 709.0) return BB_INF;
    const double inv_ln2 = 1.44269504088896340736;
    const double ln2_hi  = 0.69314718036912381649;
    const double ln2_lo  = 1.90821492927058770002e-10;
    double kd = x * inv_ln2 + (x >= 0.0 ? 0.5 : -0.5);
    int k = (int)kd;
    double r = (x - (double)k * ln2_hi) - (double)k * ln2_lo;
    double p = 1.0 / 479001600.0;
    p = p * r + 1.0 / 39916800.0;
    p = p * r + 1.0 / 3628800.0;
    p = p * r + 1.0 / 362880.0;
    p = p * r + 1.0 / 40320.0;
    p = p * r + 1.0 / 5040.0;
    p = p * r + 1.0 / 720.0;
    p = p * r + 1.0 / 120.0;
    p = p * r + 1.0 / 24.0;
    p = p * r + 1.0 / 6.0;
    p = p * r + 0.5;
    p = p * r + 1.0;
    p = p * r + 1.0;
    return bb_ldexp_int(p, k);
}

static inline double bb_log(double x) {
    if (x <= 0.0) return -BB_INF;
    union { double d; uint64_t u; } v;
    v.d = x;
    int e = (int)((v.u >> 52) & 0x7FFULL) - 1023;
    if (e == -1023) {
        v.d = x * 18014398509481984.0;
        e = (int)((v.u >> 52) & 0x7FFULL) - 1023 - 54;
    }
    v.u = (v.u & 0x000FFFFFFFFFFFFFULL) | (1023ULL << 52);
    double m = v.d;
    if (m > 1.4142135623730950488) {
        m *= 0.5;
        e += 1;
    }
    double t = (m - 1.0) / (m + 1.0);
    double t2 = t * t;
    double s = 1.0 / 17.0;
    s = s * t2 + 1.0 / 15.0;
    s = s * t2 + 1.0 / 13.0;
    s = s * t2 + 1.0 / 11.0;
    s = s * t2 + 1.0 / 9.0;
    s = s * t2 + 1.0 / 7.0;
    s = s * t2 + 1.0 / 5.0;
    s = s * t2 + 1.0 / 3.0;
    s = s * t2 + 1.0;
    return 2.0 * t * s + (double)e * BB_LN2;
}

static inline double bb_cos(double x) {
    const double inv_2pi = 0.15915494309189533577;
    double kd = x * inv_2pi + (x >= 0.0 ? 0.5 : -0.5);
    int64_t k = (int64_t)kd;
    double r = x - (double)k * (2.0 * BB_PI);
    if (r < 0.0) r = -r;
    double sign = 1.0;
    if (r > 0.5 * BB_PI) {
        r = BB_PI - r;
        sign = -1.0;
    }
    double r2 = r * r;
    double p = -1.0 / 6402373705728000.0;
    p = p * r2 + 1.0 / 20922789888000.0;
    p = p * r2 - 1.0 / 87178291200.0;
    p = p * r2 + 1.0 / 479001600.0;
    p = p * r2 - 1.0 / 3628800.0;
    p = p * r2 + 1.0 / 40320.0;
    p = p * r2 - 1.0 / 720.0;
    p = p * r2 + 1.0 / 24.0;
    p = p * r2 - 0.5;
    p = p * r2 + 1.0;
    return sign * p;
}

static uint64_t bb_splitmix(uint64_t *state) {
    uint64_t z = (*state += 0x9E3779B97F4A7C15ULL);
    z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ULL;
    z = (z ^ (z >> 27)) * 0x94D049BB133111EBULL;
    return z ^ (z >> 31);
}

static float bb_urand_f(uint64_t *state) {
    return (float)((bb_splitmix(state) >> 40) * (1.0 / 16777216.0));
}

static float bb_nrand_f(uint64_t *state) {
    float u = bb_urand_f(state);
    if (u < 1e-7f) u = 1e-7f;
    double d = bb_sqrt(-2.0 * bb_log((double)u)) * bb_cos(6.283185307 * (double)bb_urand_f(state));
    return (float)d;
}

static inline double bb_u01(uint64_t r) {
    return (double)(r >> 11) * (1.0 / 9007199254740992.0);
}

static inline void bb_neumaier_add(double *sum, double *comp, double x) {
    double t = *sum + x;
    if (bb_fabs(*sum) >= bb_fabs(x))
        *comp += (*sum - t) + x;
    else
        *comp += (x - t) + *sum;
    *sum = t;
}

/* ---------- Static BSS contexts & work arrays (zero stack bloat) ---------- */

typedef struct {
    int nq;
    int order[BB_MAX_NQ];
    double ho[BB_MAX_NQ];
    double Jo[BB_MAX_NQ][BB_MAX_NQ];
    double rem_pair_abs[BB_MAX_NQ + 1];
    double gamma;
    uint64_t nodes_ground;
    uint64_t states_pruned;
    double best_score;
    uint64_t best_perm;
} BbQtCtx;

typedef struct {
    uint64_t prefix;
    uint8_t depth;
    double c;
    double z_lo;
    double z_hi;
} BbThermoNode;

typedef struct {
    uint64_t prefix;
    double c;
    double z_hi;
    uint32_t depth;
    uint32_t pad;
} BbBlock;

typedef struct {
    BbThermoNode *data;
    size_t size;
    size_t cap;
} BbMaxHeap;

static BbQtCtx  g_bb_ctx;
static double   g_bb_weight[BB_MAX_NQ];
static double   g_bb_f0[BB_MAX_NQ];
static double   g_bb_fcur[BB_MAX_NQ];
static double   g_bb_fchild[BB_MAX_NQ];
static double   g_bb_fl[BB_MAX_NQ];
static double   g_bb_fr[BB_MAX_NQ];
static double   g_bb_dfs_f[BB_MAX_NQ + 1][BB_MAX_NQ];
static int      g_bb_z[BB_MAX_NQ];

static void bb_make_ising(int nq, uint64_t seed, float hscale, float jscale,
                          double *h_out, double *j_out) {
    uint64_t rng = seed;
    for (int i = 0; i < nq; i++) {
        h_out[i] = 0.0;
        for (int j = 0; j < nq; j++) j_out[i * nq + j] = 0.0;
    }
    float sqf = (float)bb_sqrt((double)nq);
    for (int i = 0; i < nq; i++) h_out[i] = (double)(hscale * bb_nrand_f(&rng));
    for (int i = 0; i < nq; i++) {
        for (int j = i + 1; j < nq; j++) {
            float v = jscale * bb_nrand_f(&rng) / sqf;
            j_out[i * nq + j] = (double)v;
            j_out[j * nq + i] = (double)v;
        }
    }
}

static void bb_init_ctx(int nq, const double *h_in, const double *j_in) {
    BbQtCtx *ctx = &g_bb_ctx;
    ctx->nq = nq;
    for (int i = 0; i < nq; i++) {
        ctx->order[i] = i;
        double w = bb_fabs(h_in[i]);
        for (int j = 0; j < nq; j++)
            if (j != i) w += bb_fabs(j_in[i * nq + j]);
        g_bb_weight[i] = w;
    }
    for (int i = 0; i < nq; i++) {
        int best = i;
        for (int j = i + 1; j < nq; j++)
            if (g_bb_weight[ctx->order[j]] > g_bb_weight[ctx->order[best]]) best = j;
        int tmp = ctx->order[i];
        ctx->order[i] = ctx->order[best];
        ctx->order[best] = tmp;
    }
    double abs_sum = 0.0;
    for (int a = 0; a < nq; a++) {
        ctx->ho[a] = h_in[ctx->order[a]];
        abs_sum += bb_fabs(ctx->ho[a]);
        for (int b = 0; b < nq; b++) {
            ctx->Jo[a][b] = j_in[ctx->order[a] * nq + ctx->order[b]];
            if (b > a) abs_sum += bb_fabs(ctx->Jo[a][b]);
        }
    }
    ctx->rem_pair_abs[nq] = 0.0;
    for (int d = nq - 1; d >= 0; d--) {
        double s = ctx->rem_pair_abs[d + 1];
        for (int j = d + 1; j < nq; j++) s += bb_fabs(ctx->Jo[d][j]);
        ctx->rem_pair_abs[d] = s;
    }
    double terms = (double)nq + (double)nq * (nq - 1) * 0.5;
    double x = terms * 4.0 * BB_DBL_EPS;
    double gamma_fac = x < 0.5 ? x / (1.0 - x) : 1.0;
    ctx->gamma = gamma_fac * abs_sum + (abs_sum > 0.0 ? 1e-13 * abs_sum : 0.0);
}

static inline double bb_eval_perm(uint64_t perm_mask) {
    const BbQtCtx *ctx = &g_bb_ctx;
    int nq = ctx->nq;
    double s = 0.0;
    for (int i = 0; i < nq; i++) {
        g_bb_z[i] = ((perm_mask >> i) & 1ULL) ? -1 : 1;
        s -= ctx->ho[i] * (double)g_bb_z[i];
    }
    for (int i = 0; i < nq; i++) {
        for (int j = i + 1; j < nq; j++) {
            s -= ctx->Jo[i][j] * (double)(g_bb_z[i] * g_bb_z[j]);
        }
    }
    return s;
}

static uint64_t bb_perm_to_orig(uint64_t perm_mask) {
    const BbQtCtx *ctx = &g_bb_ctx;
    uint64_t orig = 0ULL;
    for (int d = 0; d < ctx->nq; d++) {
        if ((perm_mask >> d) & 1ULL) orig |= (1ULL << ctx->order[d]);
    }
    return orig;
}

static void bb_warm_start(void) {
    BbQtCtx *ctx = &g_bb_ctx;
    uint64_t rng = 0xD1B54A32D192ED03ULL;
    uint64_t mask_all = (1ULL << ctx->nq) - 1ULL;
    ctx->best_perm = 0ULL;
    ctx->best_score = bb_eval_perm(0ULL);
    for (int r = 0; r < 16; r++) {
        uint64_t mask = (r == 0) ? 0ULL : (bb_splitmix(&rng) & mask_all);
        int improved = 1;
        while (improved) {
            improved = 0;
            for (int i = 0; i < ctx->nq; i++) g_bb_z[i] = ((mask >> i) & 1ULL) ? -1 : 1;
            double best_delta = 1e-14;
            int best_i = -1;
            for (int i = 0; i < ctx->nq; i++) {
                double field = -ctx->ho[i];
                for (int j = 0; j < ctx->nq; j++) {
                    if (j != i) field -= ctx->Jo[i][j] * (double)g_bb_z[j];
                }
                double delta = -2.0 * (double)g_bb_z[i] * field;
                if (delta > best_delta) {
                    best_delta = delta;
                    best_i = i;
                }
            }
            if (best_i >= 0) {
                mask ^= (1ULL << best_i);
                improved = 1;
            }
        }
        double sc = bb_eval_perm(mask);
        if (sc > ctx->best_score) {
            ctx->best_score = sc;
            ctx->best_perm = mask;
        }
    }
}

static void bb_bnb_dfs(int d, double c, uint64_t prefix) {
    BbQtCtx *ctx = &g_bb_ctx;
    ctx->nodes_ground++;
    int nq = ctx->nq;
    int rem = nq - d;
    if (rem <= BB_LEAF_REM) {
        uint32_t n_comp = 1u << rem;
        for (uint32_t m = 0; m < n_comp; m++) {
            uint64_t full = prefix | ((uint64_t)m << d);
            double s = bb_eval_perm(full);
            if (s > ctx->best_score) {
                ctx->best_score = s;
                ctx->best_perm = full;
            }
        }
        return;
    }
    const double *f = g_bb_dfs_f[d];
    double lin = 0.0;
    for (int j = d; j < nq; j++) lin += bb_fabs(f[j]);
    double ub = c + lin + ctx->rem_pair_abs[d] + ctx->gamma;
    if (ub < ctx->best_score) {
        ctx->states_pruned += (1ULL << rem);
        return;
    }
    int first_bit = (f[d] >= 0.0) ? 0 : 1;
    double *fn = g_bb_dfs_f[d + 1];
    for (int k = 0; k < 2; k++) {
        int bit = first_bit ^ k;
        double zd = bit ? -1.0 : 1.0;
        double c_child = c + f[d] * zd;
        uint64_t p_child = bit ? (prefix | (1ULL << d)) : prefix;
        for (int j = d + 1; j < nq; j++)
            fn[j] = f[j] - ctx->Jo[d][j] * zd;
        bb_bnb_dfs(d + 1, c_child, p_child);
    }
}

static void bb_recompute_field(int d, uint64_t prefix, double *f) {
    const BbQtCtx *ctx = &g_bb_ctx;
    int nq = ctx->nq;
    for (int j = d; j < nq; j++) {
        double fj = -ctx->ho[j];
        for (int i = 0; i < d; i++) {
            double zi = ((prefix >> i) & 1ULL) ? -1.0 : 1.0;
            fj -= ctx->Jo[i][j] * zi;
        }
        f[j] = fj;
    }
}

static void bb_node_z_bounds(int d, double c, const double *f,
                             uint64_t prefix, double beta, double s_shift,
                             double *z_lo_out, double *z_hi_out) {
    const BbQtCtx *ctx = &g_bb_ctx;
    int nq = ctx->nq;
    int rem = nq - d;
    if (rem <= BB_LEAF_REM) {
        double zlo = 0.0, zhi = 0.0;
        uint32_t n_comp = 1u << rem;
        for (uint32_t m = 0; m < n_comp; m++) {
            double s = bb_eval_perm(prefix | ((uint64_t)m << d));
            zlo += bb_exp(beta * ((s - ctx->gamma) - s_shift));
            zhi += bb_exp(beta * ((s + ctx->gamma) - s_shift));
        }
        *z_lo_out = zlo;
        *z_hi_out = zhi;
        return;
    }
    double lin = 0.0;
    for (int j = d; j < nq; j++) lin += bb_fabs(f[j]);
    double rad = lin + ctx->rem_pair_abs[d];
    double sz = (double)(1ULL << rem);
    double lb = c - rad - ctx->gamma;
    double ub_raw = c + rad + ctx->gamma;
    double ub_cap = s_shift + ctx->gamma;
    double ub = (ub_raw < ub_cap) ? ub_raw : ub_cap;
    if (ub < lb) ub = lb;

    double zlo = sz * bb_exp(beta * ((c - ctx->gamma) - s_shift));
    double e_ub = bb_exp(beta * (ub - s_shift));
    double zhi = sz * e_ub;
    double span = ub - lb;
    if (span > 1e-15) {
        double p = ((c + ctx->gamma) - lb) / span;
        if (p < 0.0) p = 0.0;
        if (p > 1.0) p = 1.0;
        double e_lb = bb_exp(beta * (lb - s_shift));
        double zhi_em = sz * ((1.0 - p) * e_lb + p * e_ub);
        if (zhi_em < zhi) zhi = zhi_em;
    }
    if (zhi < zlo) zhi = zlo;
    *z_lo_out = zlo;
    *z_hi_out = zhi;
}

static inline double bb_heap_gap(const BbThermoNode *n) {
    double g = n->z_hi - n->z_lo;
    return g > 0.0 ? g : 0.0;
}

static int bb_heap_push(BbMaxHeap *h, BbThermoNode node) {
    if (h->size >= h->cap) return -1;
    size_t i = h->size++;
    double g = bb_heap_gap(&node);
    while (i > 0) {
        size_t p = (i - 1) >> 1;
        if (bb_heap_gap(&h->data[p]) >= g) break;
        h->data[i] = h->data[p];
        i = p;
    }
    h->data[i] = node;
    return 0;
}

static BbThermoNode bb_heap_pop(BbMaxHeap *h) {
    BbThermoNode top = h->data[0];
    BbThermoNode last = h->data[--h->size];
    if (h->size > 0) {
        size_t i = 0;
        double g = bb_heap_gap(&last);
        for (;;) {
            size_t l = (i << 1) + 1;
            if (l >= h->size) break;
            size_t r = l + 1;
            size_t best = l;
            if (r < h->size && bb_heap_gap(&h->data[r]) > bb_heap_gap(&h->data[l]))
                best = r;
            if (g >= bb_heap_gap(&h->data[best])) break;
            h->data[i] = h->data[best];
            i = best;
        }
        h->data[i] = last;
    }
    return top;
}

static inline double bb_node_z_hi_mono(int d, double c, const double *f,
                                       uint64_t prefix, double beta, double s_shift) {
    const BbQtCtx *ctx = &g_bb_ctx;
    int nq = ctx->nq;
    int rem = nq - d;
    if (rem <= BB_LEAF_REM) {
        double z = 0.0;
        uint32_t n_comp = 1u << rem;
        for (uint32_t m = 0; m < n_comp; m++) {
            double s = bb_eval_perm(prefix | ((uint64_t)m << d));
            z += bb_exp(beta * (s - s_shift));
        }
        return z;
    }
    double lin = 0.0;
    for (int j = d; j < nq; j++) lin += bb_fabs(f[j]);
    double ub_raw = c + lin + ctx->rem_pair_abs[d];
    double ub_cap = (ub_raw < s_shift) ? ub_raw : s_shift;
    double sz = (double)(1ULL << rem);
    return sz * bb_exp(beta * ((ub_cap + ctx->gamma) - s_shift));
}

static inline double bb_node_z_lo_mono(int d, double c, uint64_t prefix,
                                       double beta, double s_shift) {
    const BbQtCtx *ctx = &g_bb_ctx;
    int rem = ctx->nq - d;
    if (rem <= BB_LEAF_REM) {
        double z = 0.0;
        uint32_t n_comp = 1u << rem;
        for (uint32_t m = 0; m < n_comp; m++) {
            double s = bb_eval_perm(prefix | ((uint64_t)m << d));
            z += bb_exp(beta * (s - s_shift));
        }
        return z;
    }
    double sz = (double)(1ULL << rem);
    return sz * bb_exp(beta * ((c - ctx->gamma) - s_shift));
}

static int bb_b11_ising_solve(int nq, const double *h_in, const double *j_in,
                              double beta, double eps, int max_nodes,
                              void *scratch, size_t scratch_bytes,
                              int verify_brute, double *out_metrics) {
    if (nq < 4 || nq > BB_MAX_NQ || !h_in || !j_in || !scratch || !out_metrics)
        return -1;
    if (!bb_isfinite(beta) || beta <= 0.0 || !bb_isfinite(eps) || eps <= 0.0 || max_nodes <= 0)
        return -2;
    size_t heap_cap = scratch_bytes / sizeof(BbThermoNode);
    if (heap_cap < 16) return -4;

    bb_init_ctx(nq, h_in, j_in);
    BbQtCtx *ctx = &g_bb_ctx;
    bb_warm_start();
    for (int j = 0; j < nq; j++) {
        g_bb_f0[j] = -ctx->ho[j];
        g_bb_dfs_f[0][j] = g_bb_f0[j];
    }
    ctx->nodes_ground = 0;
    ctx->states_pruned = 0;
    bb_bnb_dfs(0, 0.0, 0ULL);

    uint64_t best_orig = bb_perm_to_orig(ctx->best_perm);
    double e_gs = -ctx->best_score;
    double pruned_frac = (double)ctx->states_pruned / (double)(1ULL << nq);

    double s_shift = ctx->best_score;
    BbMaxHeap heap = { (BbThermoNode *)scratch, 0, heap_cap };
    double leaf_lo_s = 0.0, leaf_lo_c = 0.0, leaf_hi_s = 0.0, leaf_hi_c = 0.0;
    double heap_lo_s = 0.0, heap_lo_c = 0.0, heap_hi_s = 0.0, heap_hi_c = 0.0;
    uint64_t thermo_nodes = 1;

    double root_zlo = 0.0, root_zhi = 0.0;
    bb_node_z_bounds(0, 0.0, g_bb_f0, 0ULL, beta, s_shift, &root_zlo, &root_zhi);
    if (nq > BB_LEAF_REM) {
        BbThermoNode root = {0ULL, 0, 0.0, root_zlo, root_zhi};
        if (bb_heap_push(&heap, root) != 0) return -5;
        bb_neumaier_add(&heap_lo_s, &heap_lo_c, root_zlo);
        bb_neumaier_add(&heap_hi_s, &heap_hi_c, root_zhi);
    } else {
        bb_neumaier_add(&leaf_lo_s, &leaf_lo_c, root_zlo);
        bb_neumaier_add(&leaf_hi_s, &leaf_hi_c, root_zhi);
    }

    uint64_t max_n = (uint64_t)max_nodes;
    int iter = 0;
    while (heap.size > 0 && thermo_nodes < max_n) {
        if ((++iter & 255) == 0) {
            heap_lo_s = heap_lo_c = heap_hi_s = heap_hi_c = 0.0;
            for (size_t i = 0; i < heap.size; i++) {
                bb_neumaier_add(&heap_lo_s, &heap_lo_c, heap.data[i].z_lo);
                bb_neumaier_add(&heap_hi_s, &heap_hi_c, heap.data[i].z_hi);
            }
        }
        double zlo_tot = (leaf_lo_s + leaf_lo_c) + (heap_lo_s + heap_lo_c);
        double zhi_tot = (leaf_hi_s + leaf_hi_c) + (heap_hi_s + heap_hi_c);
        if (zlo_tot > 0.0 && zhi_tot >= zlo_tot) {
            if (bb_log(zhi_tot / zlo_tot) / beta <= eps) break;
        }
        if (heap.size + 2 > heap.cap) break;

        BbThermoNode cur = bb_heap_pop(&heap);
        bb_neumaier_add(&heap_lo_s, &heap_lo_c, -cur.z_lo);
        bb_neumaier_add(&heap_hi_s, &heap_hi_c, -cur.z_hi);
        bb_recompute_field(cur.depth, cur.prefix, g_bb_fcur);

        for (int bit = 0; bit < 2; bit++) {
            double zd = bit ? -1.0 : 1.0;
            int nd = cur.depth + 1;
            double c_child = cur.c + g_bb_fcur[cur.depth] * zd;
            uint64_t p_child = bit ? (cur.prefix | (1ULL << cur.depth)) : cur.prefix;
            for (int j = nd; j < nq; j++)
                g_bb_fchild[j] = g_bb_fcur[j] - ctx->Jo[cur.depth][j] * zd;
            double zlo = 0.0, zhi = 0.0;
            bb_node_z_bounds(nd, c_child, g_bb_fchild, p_child, beta, s_shift, &zlo, &zhi);
            thermo_nodes++;
            if (nq - nd > BB_LEAF_REM) {
                BbThermoNode ch = {p_child, (uint8_t)nd, c_child, zlo, zhi};
                if (bb_heap_push(&heap, ch) != 0) return -5;
                bb_neumaier_add(&heap_lo_s, &heap_lo_c, zlo);
                bb_neumaier_add(&heap_hi_s, &heap_hi_c, zhi);
            } else {
                bb_neumaier_add(&leaf_lo_s, &leaf_lo_c, zlo);
                bb_neumaier_add(&leaf_hi_s, &leaf_hi_c, zhi);
            }
        }
    }

    heap_lo_s = heap_lo_c = heap_hi_s = heap_hi_c = 0.0;
    for (size_t i = 0; i < heap.size; i++) {
        bb_neumaier_add(&heap_lo_s, &heap_lo_c, heap.data[i].z_lo);
        bb_neumaier_add(&heap_hi_s, &heap_hi_c, heap.data[i].z_hi);
    }
    double final_zlo = (leaf_lo_s + leaf_lo_c) + (heap_lo_s + heap_lo_c);
    double final_zhi = (leaf_hi_s + leaf_hi_c) + (heap_hi_s + heap_hi_c);
    double f_lo = -s_shift - bb_log(final_zhi) / beta;
    double f_hi = (final_zlo > 0.0) ? (-s_shift - bb_log(final_zlo) / beta) : BB_INF;
    double width = (f_hi < BB_INF * 0.5) ? (f_hi - f_lo) : BB_INF;
    if (width < 0.0 && width > -1e-12) width = 0.0;

    out_metrics[0] = (double)best_orig;
    out_metrics[1] = e_gs;
    out_metrics[2] = (double)ctx->nodes_ground;
    out_metrics[3] = pruned_frac;
    out_metrics[4] = width;
    out_metrics[5] = (double)(width <= eps ? 1 : 0);
    out_metrics[6] = (double)(bb_isfinite(f_lo) && f_hi < BB_INF * 0.5 && f_lo <= f_hi + 1e-12 ? 1 : 0);
    out_metrics[7] = 0.0; /* hit */
    out_metrics[8] = 0.0; /* bracket_ok */

    if (verify_brute) {
        uint64_t n_states = 1ULL << nq;
        double brute_best = -BB_INF;
        for (uint64_t s = 0; s < n_states; s++) {
            double sc = bb_eval_perm(s);
            if (sc > brute_best) brute_best = sc;
        }
        double zs = 0.0, zc = 0.0;
        for (uint64_t s = 0; s < n_states; s++) {
            double sc = bb_eval_perm(s);
            bb_neumaier_add(&zs, &zc, bb_exp(beta * (sc - brute_best)));
        }
        double brute_e_gs = -brute_best;
        double brute_f = -brute_best - bb_log(zs + zc) / beta;
        out_metrics[7] = (bb_fabs(e_gs - brute_e_gs) <= 1e-9) ? 1.0 : 0.0;
        out_metrics[8] = (f_lo <= brute_f + 1e-11 && brute_f <= f_hi + 1e-11) ? 1.0 : 0.0;
    }
    return 0;
}

static int bb_b12_omega_boltzmann_sample(
    int nq, const double *h_in, const double *j_in,
    double beta, double eps, int max_nodes,
    uint64_t sample_seed, int n_samples,
    void *scratch, size_t scratch_bytes,
    uint64_t *out_samples, double *out_stats
) {
    if (nq < 4 || nq > BB_MAX_NQ || !h_in || !j_in || !scratch || !out_samples || !out_stats)
        return -1;
    if (!bb_isfinite(beta) || beta <= 0.0 || !bb_isfinite(eps) || eps <= 0.0 ||
        max_nodes <= 0 || n_samples <= 0)
        return -2;

    size_t half = (scratch_bytes / 2u) & ~(size_t)15u;
    size_t heap_cap = half / sizeof(BbThermoNode);
    size_t rem_bytes = scratch_bytes - half;
    size_t block_cap = rem_bytes / (sizeof(BbBlock) + sizeof(double));
    if (heap_cap < 16 || block_cap < 16) return -4;

    BbThermoNode *heap_buf = (BbThermoNode *)scratch;
    BbBlock *blocks = (BbBlock *)((uint8_t *)scratch + half);
    double *cdf = (double *)(blocks + block_cap);

    bb_init_ctx(nq, h_in, j_in);
    BbQtCtx *ctx = &g_bb_ctx;
    bb_warm_start();
    for (int j = 0; j < nq; j++) {
        g_bb_f0[j] = -ctx->ho[j];
        g_bb_dfs_f[0][j] = g_bb_f0[j];
    }
    ctx->nodes_ground = 0;
    ctx->states_pruned = 0;
    bb_bnb_dfs(0, 0.0, 0ULL);
    double s_shift = ctx->best_score;

    BbMaxHeap heap = { heap_buf, 0, heap_cap };
    size_t n_blocks = 0;
    double leaf_lo_s = 0.0, leaf_lo_c = 0.0, leaf_hi_s = 0.0, leaf_hi_c = 0.0;
    double heap_lo_s = 0.0, heap_lo_c = 0.0, heap_hi_s = 0.0, heap_hi_c = 0.0;

    double root_zlo = bb_node_z_lo_mono(0, 0.0, 0ULL, beta, s_shift);
    double root_zhi = bb_node_z_hi_mono(0, 0.0, g_bb_f0, 0ULL, beta, s_shift);
    uint64_t expanded = 1;

    if (nq > BB_LEAF_REM) {
        BbThermoNode root = { 0ULL, 0, 0.0, root_zlo, root_zhi };
        if (bb_heap_push(&heap, root) != 0) return -5;
        bb_neumaier_add(&heap_lo_s, &heap_lo_c, root_zlo);
        bb_neumaier_add(&heap_hi_s, &heap_hi_c, root_zhi);
    } else {
        BbBlock blk = { 0ULL, 0.0, root_zhi, 0u, 0u };
        blocks[n_blocks++] = blk;
        bb_neumaier_add(&leaf_lo_s, &leaf_lo_c, root_zlo);
        bb_neumaier_add(&leaf_hi_s, &leaf_hi_c, root_zhi);
    }

    uint64_t max_n = (uint64_t)max_nodes;
    int iter = 0;
    while (heap.size > 0 && expanded < max_n) {
        if ((++iter & 255) == 0) {
            heap_lo_s = heap_lo_c = heap_hi_s = heap_hi_c = 0.0;
            for (size_t i = 0; i < heap.size; i++) {
                bb_neumaier_add(&heap_lo_s, &heap_lo_c, heap.data[i].z_lo);
                bb_neumaier_add(&heap_hi_s, &heap_hi_c, heap.data[i].z_hi);
            }
        }
        double zlo_tot = (leaf_lo_s + leaf_lo_c) + (heap_lo_s + heap_lo_c);
        double zhi_tot = (leaf_hi_s + leaf_hi_c) + (heap_hi_s + heap_hi_c);
        if (zlo_tot > 0.0 && zhi_tot >= zlo_tot) {
            if (bb_log(zhi_tot / zlo_tot) / beta <= eps) break;
        }
        if (heap.size + 2 > heap.cap || n_blocks + 2 + heap.size > block_cap) break;

        BbThermoNode cur = bb_heap_pop(&heap);
        bb_neumaier_add(&heap_lo_s, &heap_lo_c, -cur.z_lo);
        bb_neumaier_add(&heap_hi_s, &heap_hi_c, -cur.z_hi);
        bb_recompute_field(cur.depth, cur.prefix, g_bb_fcur);

        for (int bit = 0; bit < 2; bit++) {
            double zd = bit ? -1.0 : 1.0;
            int nd = cur.depth + 1;
            double c_child = cur.c + g_bb_fcur[cur.depth] * zd;
            uint64_t p_child = bit ? (cur.prefix | (1ULL << cur.depth)) : cur.prefix;
            for (int j = nd; j < nq; j++)
                g_bb_fchild[j] = g_bb_fcur[j] - ctx->Jo[cur.depth][j] * zd;
            double zlo = bb_node_z_lo_mono(nd, c_child, p_child, beta, s_shift);
            double zhi = bb_node_z_hi_mono(nd, c_child, g_bb_fchild, p_child, beta, s_shift);
            expanded++;
            if (nq - nd > BB_LEAF_REM) {
                BbThermoNode ch = { p_child, (uint8_t)nd, c_child, zlo, zhi };
                if (bb_heap_push(&heap, ch) != 0) return -5;
                bb_neumaier_add(&heap_lo_s, &heap_lo_c, zlo);
                bb_neumaier_add(&heap_hi_s, &heap_hi_c, zhi);
            } else {
                BbBlock blk = { p_child, c_child, zhi, (uint32_t)nd, 0u };
                blocks[n_blocks++] = blk;
                bb_neumaier_add(&leaf_lo_s, &leaf_lo_c, zlo);
                bb_neumaier_add(&leaf_hi_s, &leaf_hi_c, zhi);
            }
        }
    }

    for (size_t i = 0; i < heap.size; i++) {
        if (n_blocks >= block_cap) return -6;
        BbThermoNode hn = heap.data[i];
        BbBlock blk = { hn.prefix, hn.c, hn.z_hi, (uint32_t)hn.depth, 0u };
        blocks[n_blocks++] = blk;
    }

    double final_zhi = 0.0, zhi_c = 0.0;
    for (size_t i = 0; i < n_blocks; i++) {
        bb_neumaier_add(&final_zhi, &zhi_c, blocks[i].z_hi);
        cdf[i] = final_zhi + zhi_c;
    }
    double Z_hi = (n_blocks > 0) ? cdf[n_blocks - 1] : 0.0;
    if (!(Z_hi > 0.0)) return -7;

    uint64_t rng = sample_seed;
    uint64_t total_trials = 0;
    uint64_t ground_hits = 0;
    const uint64_t max_trials_per_sample = 100000ULL;

    for (int s_idx = 0; s_idx < n_samples; s_idx++) {
        int accepted = 0;
        uint64_t tries = 0;
        while (!accepted && tries < max_trials_per_sample) {
            tries++;
            total_trials++;
            double target = bb_u01(bb_splitmix(&rng)) * Z_hi;
            size_t lo = 0, hi = n_blocks - 1;
            while (lo < hi) {
                size_t mid = lo + ((hi - lo) >> 1);
                if (cdf[mid] <= target) lo = mid + 1;
                else hi = mid;
            }
            const BbBlock *blk = &blocks[lo];
            double v = bb_u01(bb_splitmix(&rng)) * blk->z_hi;
            int d = (int)blk->depth;
            double c_cur = blk->c;
            uint64_t p_cur = blk->prefix;

            if (nq - d > BB_LEAF_REM) {
                bb_recompute_field(d, p_cur, g_bb_fcur);
                int rejected = 0;
                while (nq - d > BB_LEAF_REM) {
                    double c_l = c_cur + g_bb_fcur[d];
                    uint64_t p_l = p_cur;
                    for (int j = d + 1; j < nq; j++) g_bb_fl[j] = g_bb_fcur[j] - ctx->Jo[d][j];
                    double u_l = bb_node_z_hi_mono(d + 1, c_l, g_bb_fl, p_l, beta, s_shift);
                    if (v < u_l) {
                        c_cur = c_l;
                        p_cur = p_l;
                        for (int j = d + 1; j < nq; j++) g_bb_fcur[j] = g_bb_fl[j];
                        d++;
                    } else {
                        v -= u_l;
                        double c_r = c_cur - g_bb_fcur[d];
                        uint64_t p_r = p_cur | (1ULL << d);
                        for (int j = d + 1; j < nq; j++) g_bb_fr[j] = g_bb_fcur[j] + ctx->Jo[d][j];
                        double u_r = bb_node_z_hi_mono(d + 1, c_r, g_bb_fr, p_r, beta, s_shift);
                        if (v < u_r) {
                            c_cur = c_r;
                            p_cur = p_r;
                            for (int j = d + 1; j < nq; j++) g_bb_fcur[j] = g_bb_fr[j];
                            d++;
                        } else {
                            rejected = 1;
                            break;
                        }
                    }
                }
                if (rejected) continue;
            }

            int rem = nq - d;
            uint32_t n_comp = 1u << rem;
            for (uint32_t m = 0; m < n_comp; m++) {
                uint64_t full = p_cur | ((uint64_t)m << d);
                double sc = bb_eval_perm(full);
                double w = bb_exp(beta * (sc - s_shift));
                if (v < w) {
                    out_samples[s_idx] = bb_perm_to_orig(full);
                    if (bb_fabs(sc - s_shift) <= 1e-9) ground_hits++;
                    accepted = 1;
                    break;
                }
                v -= w;
            }
        }
        if (!accepted) return -8;
    }

    out_stats[0] = (double)n_samples;
    out_stats[1] = (double)total_trials;
    out_stats[2] = (double)n_samples / (double)total_trials;
    out_stats[3] = (double)ground_hits;
    return 0;
}

#endif /* XENO_BARE_BRAIN_QT_H */
