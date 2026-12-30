/* SPDX-License-Identifier: MIT OR GPL-3.0-only
 * See ftext.h. */
#include "ftext.h"

#define NTOKENS  2063592u
#define MAX22    4194304u
#define MAXGRID4 32400u
static const char full[] = " 0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ+-./?";
static const char letters[] = " ABCDEFGHIJKLMNOPQRSTUVWXYZ";

static uint32_t take(const uint8_t *b, int at, int n)
{
    uint32_t v = 0;

    while (n--)
        v = v << 1 | (b[at++] & 1);
    return v;
}

static char *put(char *o, const char *s)
{
    while (*s)
        *o++ = *s++;
    return o;
}

/* one call; 0 not one */
static char *call(char *o, uint32_t n, int suffix, int i3)
{
    char c[7] = "      ";
    char *start = o;
    int i = 0;

    if (n < 3)
        return put(o, n == 0 ? "DE" : n == 1 ? "QRZ" : "CQ");
    if (n <= 1002) {
        o = put(o, "CQ ");
        n -= 3;
        *o++ = (char)('0' + n / 100);
        *o++ = (char)('0' + n / 10 % 10);
        *o++ = (char)('0' + n % 10);
        return o;
    }
    if (n <= 532443) {
        o = put(o, "CQ ");
        n -= 1003;
        for (uint32_t d = 27 * 27 * 27; d; d /= 27)
            if (letters[n / d % 27] != ' ')
                *o++ = letters[n / d % 27];
        return o;
    }
    if (n < NTOKENS)
        return 0;
    n -= NTOKENS;
    if (n < MAX22)
        return put(o, "<...>");         /* a call sent as 22 bits of hash */
    n -= MAX22;
    for (i = 5; i > 2; i--, n /= 27)
        c[i] = letters[n % 27];
    c[2] = (char)('0' + n % 10);
    n /= 10;
    c[1] = full[1 + n % 36];
    n /= 36;
    if (n > 36)
        return 0;
    c[0] = full[n];
    i = 0;
    if (c[0] == '3' && c[1] == 'D' && c[2] == '0' && c[3] != ' ') {     /* two prefixes packed otherwise */
        o = put(o, "3DA0");
        i = 3;
    } else if (c[0] == 'Q' && c[1] >= 'A' && c[1] <= 'Z') {
        o = put(o, "3X");
        i = 1;
    }
    for (; i < 6; i++)
        if (c[i] != ' ')
            *o++ = c[i];
    if (o - start < 3)
        return 0;
    return suffix ? put(o, i3 == 1 ? "/R" : "/P") : o;
}

static int standard(const uint8_t *b, int i3, char *o)
{
    uint32_t g = take(b, 59, 15);
    int r = b[58];

    if (!(o = call(o, take(b, 0, 28), b[28], i3)))
        return 0;
    *o++ = ' ';
    if (!(o = call(o, take(b, 29, 28), b[57], i3)))
        return 0;
    if (g <= MAXGRID4) {
        if (g / 1800 >= 18)
            return 0;
        o = put(o, r ? " R " : " ");
        *o++ = (char)('A' + g / 1800);
        *o++ = (char)('A' + g % 1800 / 100);
        *o++ = (char)('0' + g % 100 / 10);
        *o++ = (char)('0' + g % 10);
    } else if ((g -= MAXGRID4) < 5) {
        static const char *const word[5] = { "", "", " RRR", " RR73", " 73" };

        o = put(o, word[g]);
    } else {
        int d = (int)g - 35, m = d < 0 ? -d : d;

        if (d > 99)
            return 0;
        o = put(o, r ? " R" : " ");
        *o++ = d < 0 ? '-' : '+';
        *o++ = (char)('0' + m / 10);
        *o++ = (char)('0' + m % 10);
    }
    *o = 0;
    return 1;
}

int ftext(const uint8_t b[77], char out[FTEXT_MAX])
{
    int i3 = (int)take(b, 74, 3), n3 = (int)take(b, 71, 3);

    if ((i3 == 1 || i3 == 2) && standard(b, i3, out))
        return 1;
    if (i3 == 0 && n3 == 0) {           /* 13 characters in base 42: 71 bits, divided byte by byte */
        uint8_t v[9];
        char c[14];
        int s = 0, e = 13;

        v[0] = (uint8_t)take(b, 0, 7);
        for (int i = 1; i < 9; i++)
            v[i] = (uint8_t)take(b, 8 * i - 1, 8);
        for (int k = 12; k >= 0; k--) {
            uint32_t rest = 0;

            for (int i = 0; i < 9; i++) {
                rest = rest << 8 | v[i];
                v[i] = (uint8_t)(rest / 42);
                rest %= 42;
            }
            c[k] = full[rest];
        }
        while (s < 13 && c[s] == ' ')
            s++;
        while (e > s && c[e - 1] == ' ')
            e--;
        for (int i = s; i < e; i++)
            out[i - s] = c[i];
        out[e - s] = 0;
        return e > s;
    }
    {
        char *o = put(out, "(another kind of message: ");

        *o++ = (char)('0' + i3);
        *o++ = '.';
        *o++ = (char)('0' + n3);
        *o++ = ')';
        *o = 0;
    }
    return 0;
}
