/* SPDX-License-Identifier: MIT OR GPL-3.0-only
 * ftext.c against ShackBox's packer (vectors.txt: 10 bytes, the text). */
#include <stdio.h>
#include <string.h>
#include "ftext.h"
int main(void)
{
    char l[128], hex[24], out[FTEXT_MAX];
    int n = 0, bad = 0;
    FILE *f = fopen("tests/vectors.txt", "r");
    while (f && fgets(l, sizeof l, f)) {
        uint8_t bit[80];
        const char *want;
        l[strcspn(l, "\n")] = 0;
        if (strspn(l, "0123456789abcdef") != 20)
            continue;
        memcpy(hex, l, 20);
        want = l + 21;
        for (int i = 0; i < 80; i++) {
            char c = hex[i / 4];
            bit[i] = (c <= '9' ? c - '0' : c - 'a' + 10) >> (3 - i % 4) & 1;
        }
        n++;
        if (!ftext(bit, out) || strcmp(out, want))
            bad++, printf("got %s, want %s\n", out, want);
    }
    for (int k = 0; k < 200000; k++) {          /* anything: never past the end */
        static uint32_t s = 5;
        uint8_t bit[77];
        for (int i = 0; i < 77; i++) { s ^= s << 13; s ^= s >> 17; s ^= s << 5; bit[i] = s >> 9 & 1; }
        memset(out, 0x55, sizeof out);
        ftext(bit, out);
        n++;
        if (!memchr(out, 0, sizeof out))
            bad++;
    }
    printf("test_text  %d checks, %d failed\n", n, bad);
    return bad || n < 200010;
}
