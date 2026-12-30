/* SPDX-License-Identifier: GPL-3.0-only
 * pings.wav for the app's test: 16 kHz, 14 s of noise with three made-up
 * stations' pings in it (as tests/test_msk.c makes them). */
#include <math.h>
#include <stdio.h>
#include <string.h>
#include "msk.h"
#define N (16000 * 14)
static float y[N];
static uint32_t s = 9;
static float uni(void) { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return ((s >> 8) + 0.5f) / 16777216.0f; }
static float gauss(void) { return sqrtf(-2 * logf(uni())) * cosf(6.2831853f * uni()); }
int main(int argc, char **argv)
{
    static const char *const hex[3] = { "000000205ff5b78a1988", "0bfeb6f04def1a9fa908", "09bde3505ff5b7bfaa88" };
    static const struct { int m; double at, len; float hz, snr; } p[4] = {
        { 0, 2, 0.12, 1512, 6 }, { 1, 5, 0.25, 1470, 3 }, { 1, 6, 0.2, 1470, 8 }, { 2, 10, 0.4, 1550, 0 },
    };
    uint32_t h[11] = { 0x46464952, 0, 0x45564157, 0x20746D66, 16, 1 | 1 << 16, 16000, 32000, 2 | 16 << 16, 0x61746164, N * 2 };
    FILE *f = fopen(argc > 1 ? argv[1] : "pings.wav", "wb");

    for (int i = 0; i < N; i++)
        y[i] = 1000 * gauss() * sqrtf(8.0f / 6.0f);     /* 1000 in 6 kHz */
    for (int k = 0; k < 4; k++) {
        uint8_t m[77], fr[144];
        float a = sqrtf(2 * powf(10, p[k].snr / 10) * 1e6f * 2500 / 6000);

        for (int i = 0; i < 77; i++) {
            char c = hex[p[k].m][i / 4];
            m[i] = (c <= '9' ? c - '0' : c - 'a' + 10) >> (3 - i % 4) & 1;
        }
        msk_frame(m, fr);
        for (int i = 0; i < (int)(p[k].len * 16000); i++) {
            double b = fmod(i / 8.0, 144), w = 6.283185307 * p[k].hz * i / 16000;     /* bits, 2000 a second */
            int e = (int)(b / 2) * 2 + 1, o = (int)(fmod(b + 1, 144) / 2) * 2;
            double re = sin(3.14159265 * fmod(b, 2) / 2) * (fr[e] ? 1 : -1), im = sin(3.14159265 * fmod(b + 1, 2) / 2) * (fr[o] ? 1 : -1);

            y[(int)(p[k].at * 16000) + i] += a * (float)(re * cos(w) - im * sin(w));
        }
    }
    h[1] = h[10] + 36;
    fwrite(h, 4, 11, f);
    for (int i = 0; i < N; i++) {
        int16_t q = (int16_t)(y[i] > 32767 ? 32767 : y[i] < -32767 ? -32767 : y[i]);
        fwrite(&q, 2, 1, f);
    }
    return fclose(f);
}
