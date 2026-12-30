/* SPDX-License-Identifier: GPL-3.0-only
 * A recording read as the app would: ./test_wav FILE.wav (12 kHz, 16 bit,
 * mono). Prints what it heard; exit 0 if anything. */
#include <stdio.h>
#include <string.h>
#include "msk.h"
#include "ftext.h"

int main(int argc, char **argv)
{
    unsigned char b[44];
    int16_t x[600];
    char t[FTEXT_MAX];
    struct msk_heard h;
    FILE *f = argc > 1 ? fopen(argv[1], "rb") : 0;
    int n, r, got = 0;

    if (!f || fread(b, 1, 44, f) != 44 || memcmp(b, "RIFF", 4) || memcmp(b + 36, "data", 4))
        return printf("not a plain WAV file\n"), 2;
    msk_reset();
    while ((n = (int)fread(x, 2, 600, f)) > 0) {
        msk_push(x, n);
        while ((r = msk_step(&h)) >= 0)
            if (r) {
                int k = ftext(h.bit, t);

                printf("%5.1f s %3d dB %6.1f Hz  %s%s  (%d frames, %d bits put right)\n", (double)h.at / MSK_RATE, h.snr, h.hz, t,
                       k ? "" : " (kind not known)", h.frames, h.turned);
                got++;
            }
    }
    fclose(f);
    return got ? 0 : 1;
}
