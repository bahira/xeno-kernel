#define _POSIX_C_SOURCE 200809L
#include <math.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <time.h>

#include "bare_brain_qt.h"

static double now_ms(void) {
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (double)ts.tv_sec * 1e3 + (double)ts.tv_nsec * 1e-6;
}

int main(void) {
    /* 1. Verify freestanding Ring-0 UEFI math vs libm across 10,000 points */
    double max_exp_rel = 0.0, max_log_rel = 0.0, max_sqrt_rel = 0.0;
    for (int i = 0; i < 10000; i++) {
        double x = -10.0 + 20.0 * (double)i / 9999.0;
        double e_ref = exp(x), e_bb = bb_exp(x);
        double er = fabs(e_bb - e_ref) / (fabs(e_ref) + 1e-30);
        if (er > max_exp_rel) max_exp_rel = er;

        double y = 0.01 + 100.0 * (double)i / 9999.0;
        double l_ref = log(y), l_bb = bb_log(y);
        double lr = fabs(l_bb - l_ref) / (fabs(l_ref) + 1e-12);
        if (lr > max_log_rel) max_log_rel = lr;

        double s_ref = sqrt(y), s_bb = bb_sqrt(y);
        double sr = fabs(s_bb - s_ref) / (fabs(s_ref) + 1e-12);
        if (sr > max_sqrt_rel) max_sqrt_rel = sr;
    }

    /* 2. B11 Ising B&B + THERMO_CERTIFIED(eps) vs exact brute force oracle */
    const size_t SCRATCH_BYTES = 4u * 1024u * 1024u;
    void *scratch = malloc(SCRATCH_BYTES);
    if (!scratch) return 2;

    double h[BB_MAX_NQ], j[BB_MAX_NQ * BB_MAX_NQ];
    double m14[9] = {0}, m16[9] = {0};

    bb_make_ising(14, 0x243F6A8885A308D3ULL, 0.35f, 0.25f, h, j);
    double t0 = now_ms();
    int rc14 = bb_b11_ising_solve(14, h, j, 2.0, 0.05, 50000, scratch, SCRATCH_BYTES, 1, m14);
    double ms14 = now_ms() - t0;

    bb_make_ising(16, 0x243F6A8885A308D3ULL, 0.35f, 0.25f, h, j);
    t0 = now_ms();
    int rc16 = bb_b11_ising_solve(16, h, j, 2.0, 0.05, 80000, scratch, SCRATCH_BYTES, 1, m16);
    double ms16 = now_ms() - t0;

    /* 3. B12 OMEGA-BOLTZMANN exact zero-MCMC i.i.d. sampler */
    uint64_t samples[256];
    double sstats[4] = {0};
    bb_make_ising(14, 0x243F6A8885A308D3ULL, 0.35f, 0.25f, h, j);
    t0 = now_ms();
    int rcb = bb_b12_omega_boltzmann_sample(14, h, j, 2.0, 0.05, 50000, 0x9E3779B97F4A7C15ULL, 256,
                                            scratch, SCRATCH_BYTES, samples, sstats);
    double msb = now_ms() - t0;
    free(scratch);

    int ok = (rc14 == 0 && rc16 == 0 && rcb == 0 &&
              m14[7] == 1.0 && m14[8] == 1.0 &&
              m16[7] == 1.0 && m16[8] == 1.0 &&
              max_exp_rel < 1e-10 && max_log_rel < 1e-9 && max_sqrt_rel < 1e-12);

    printf("{\"repo\":\"xeno-kernel\",\"math_exp_rel\":%.3e,\"math_log_rel\":%.3e,\"math_sqrt_rel\":%.3e,"
           "\"b11_nq14_hit\":%.0f,\"b11_nq14_bracket_ok\":%.0f,\"b11_nq14_pruned\":%.4f,\"b11_nq14_ms\":%.2f,"
           "\"b11_nq16_hit\":%.0f,\"b11_nq16_bracket_ok\":%.0f,\"b11_nq16_pruned\":%.4f,\"b11_nq16_ms\":%.2f,"
           "\"b12_samples\":%.0f,\"b12_accept_rate\":%.4f,\"b12_ms\":%.2f,\"ok\":%d}\n",
           max_exp_rel, max_log_rel, max_sqrt_rel,
           m14[7], m14[8], m14[3], ms14,
           m16[7], m16[8], m16[3], ms16,
           sstats[0], sstats[2], msb, ok);
    return ok ? 0 : 1;
}
