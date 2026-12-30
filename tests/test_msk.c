/* SPDX-License-Identifier: GPL-3.0-only
 * The code, and the receiver against noise and made-up pings. */
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "msk.h"

static int checks, bad;
#define CHECK(x) do { checks++; if (!(x)) { bad++; printf("%d: %s\n", __LINE__, #x); } } while (0)
static uint32_t seed = 7;
static float uni(void) { seed ^= seed << 13; seed ^= seed >> 17; seed ^= seed << 5; return ((seed >> 8) + 0.5f) / 16777216.0f; }
static float gauss(void) { return sqrtf(-2 * logf(uni())) * cosf(6.2831853f * uni()); }
#define SIGMA 1000.0f
#define N (12000 * 15)
static float y[N];

/* pulses as genmsk_128_90.f90 lays them: @n samples of repeated frames */
static void ping(const uint8_t *bit, int at, int n, float hz, float snr)
{
    uint8_t f[144];
    float a = sqrtf(2 * powf(10, snr / 10) * SIGMA * SIGMA * 2500 / 6000), ph = 6.28f * uni();
    int skew = (int)(864 * uni());

    msk_frame(bit, f);
    for (int k = 0; k < n; k++) {
        int s = (k + skew) % 864, e = s / 12 * 2 + 1, o = (s + 6) % 864 / 12 * 2;
        float i = sinf(3.14159265f * (float)(s % 12) / 12) * (f[e] ? 1 : -1);
        float q = sinf(3.14159265f * (float)((s + 6) % 12) / 12) * (f[o] ? 1 : -1);
        double w = 6.283185307 * hz * k / 12000 + ph;

        y[at + k] += a * (i * (float)cos(w) - q * (float)sin(w));
    }
}

static int run(struct msk_heard *h, int max)
{
    int n = 0, r;
    int16_t x[500];

    msk_reset();
    for (int i = 0; i + 500 <= N; i += 500) {
        struct msk_heard one;

        for (int k = 0; k < 500; k++)
            x[k] = (int16_t)(y[i + k] > 32767 ? 32767 : y[i + k] < -32767 ? -32767 : y[i + k]);
        msk_push(x, 500);
        while ((r = msk_step(&one)) >= 0)
            if (r && n < max)
                h[n++] = one;
    }
    CHECK(msk_skipped == 0);
    return n;
}

int main(int argc, char **argv)
{
    static struct msk_heard h[60];
    uint8_t m[6][77], cw[128], got[77];
    float llr[128];
    int trials = argc > 1 ? atoi(argv[1]) : 3, heard = 0;

    for (int k = 0; k < 50; k++) {      /* the code: whole, and with 8 bits wrong */
        for (int i = 0; i < 77; i++)
            m[0][i] = uni() > 0.5f;
        msk_encode(m[0], cw);
        CHECK(!msk_unsat(cw));
        for (int i = 0; i < 128; i++)
            llr[i] = cw[i] ? 4 : -4;
        CHECK(msk_decode(llr, got) == 0 && !memcmp(got, m[0], 77));
        for (int e = 0; e < 6; e++) {
            int b = (int)(128 * uni());

            llr[b] = cw[b] ? -1 : 1;
        }
        CHECK(msk_decode(llr, got) >= 0 && !memcmp(got, m[0], 77));
    }
    for (int t = 0; t < 4 * trials; t++) {      /* noise alone: 15 s each */
        for (int i = 0; i < N; i++)
            y[i] = SIGMA * gauss();
        heard += run(h, 60);
    }
    printf("noise alone, %d s: %d false\n", 60 * trials, heard);
    CHECK(heard <= trials / 3);
    for (int s = 6; s >= -8; s -= 2)
        for (int ms = 80; ms <= 320; ms *= 2) { /* six pings a run */
            int good = 0, wrong = 0, total = 0;

            for (int t = 0; t < trials; t++) {
                int n;

                for (int i = 0; i < N; i++)
                    y[i] = SIGMA * gauss();
                for (int p = 0; p < 6; p++) {
                    for (int i = 0; i < 77; i++)
                        m[p][i] = uni() > 0.5f;
                    m[p][74] = 0, m[p][75] = 0, m[p][76] = 1;   /* a kind that is in use */
                    ping(m[p], 12000 + p * 27000 + (int)(5000 * uni()), ms * 12, 1420 + 160 * uni(), (float)s);
                }
                n = run(h, 60);
                total += 6;
                for (int p = 0; p < 6; p++) {
                    int f = 0;

                    for (int i = 0; i < n; i++)
                        f |= !memcmp(h[i].bit, m[p], 77);
                    good += f;
                }
                for (int i = 0; i < n; i++) {
                    int f = 0;

                    for (int p = 0; p < 6; p++)
                        f |= !memcmp(h[i].bit, m[p], 77);
                    wrong += !f;
                }
            }
            printf("%3d dB, %3d ms: %d of %d, %d wrong\n", s, ms, good, total, wrong);
            CHECK(wrong <= 1);
            if (s >= 4 || (s >= 0 && ms >= 160))
                CHECK(good >= total * 9 / 10);
        }
    printf("test_msk: %d checks, %d failed\n", checks, bad);
    return bad != 0;
}
