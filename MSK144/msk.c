/* SPDX-License-Identifier: GPL-3.0-only
 * See msk.h */
#include <math.h>
#include <string.h>
#include "msk.h"
#include "msk_tables.h"

static const uint8_t sync8[8] = { 0, 1, 1, 1, 0, 0, 1, 0 };

/* ------------------------------------------------------------ the code */

/* the message, and zeros up to 96 bits (WSJT-X's crc13 is made over 12 bytes) */
uint16_t msk_crc13(const uint8_t bit[77])
{
    uint32_t r = 0;

    for (int i = 0; i < 96; i++) {
        r = r << 1 | (i < 77 ? bit[i] & 1u : 0);
        if (r & 1u << 13)
            r ^= 0x2000u | 0x15D7u;
    }
    return (uint16_t)r;
}

void msk_encode(const uint8_t bit[77], uint8_t cw[128])
{
    uint16_t crc = msk_crc13(bit);

    for (int i = 0; i < 77; i++)
        cw[i] = bit[i] & 1;
    for (int i = 0; i < 13; i++)
        cw[77 + i] = crc >> (12 - i) & 1;
    for (int r = 0; r < 38; r++) {
        int p = 0;

        for (int j = 0; j < 90; j++)
            p ^= cw[j] & gen[r][j / 8] >> (7 - j % 8);
        cw[90 + r] = p & 1;
    }
}

void msk_frame(const uint8_t bit[77], uint8_t f[144])
{
    uint8_t cw[128];

    msk_encode(bit, cw);
    memcpy(f, sync8, 8);
    memcpy(f + 8, cw, 48);
    memcpy(f + 56, sync8, 8);
    memcpy(f + 64, cw + 48, 80);
}

int msk_unsat(const uint8_t cw[128])
{
    int bad = 0;

    for (int r = 0; r < 38; r++) {
        int p = 0;

        for (int i = 0; i < 11 && nm[r][i]; i++)
            p ^= cw[nm[r][i] - 1];
        bad += p;
    }
    return bad;
}

static float tanh_(float x)
{
    return x > 12 ? 1.0f : x < -12 ? -1.0f : 1.0f - 2.0f / (expf(2 * x) + 1.0f);
}

int msk_decode(const float llr[128], uint8_t bit[77])
{
    static float tov[128][3];
    float z[128], t[11];
    uint8_t cw[128];
    int was = 0, worse = 0;

    memset(tov, 0, sizeof tov);
    for (int it = 0; it <= 10; it++) {
        int bad, turned = 0;

        for (int i = 0; i < 128; i++) {
            z[i] = llr[i] + tov[i][0] + tov[i][1] + tov[i][2];
            cw[i] = z[i] > 0;
        }
        bad = msk_unsat(cw);
        if (!bad) {
            uint16_t crc = 0;

            for (int i = 77; i < 90; i++)
                crc = (uint16_t)(crc << 1 | cw[i]);
            if (crc == msk_crc13(cw)) {
                for (int i = 0; i < 128; i++)
                    turned += (llr[i] > 0) != cw[i];
                memcpy(bit, cw, 77);
                return turned;
            }
        }
        if (it) {                       /* no better for three turns: noise */
            worse = bad < was ? 0 : worse + 1;
            if (worse >= 3 && it >= 5 && bad > 10)
                return -1;
        }
        was = bad;
        for (int r = 0; r < 38; r++) {
            int n = 0;

            for (; n < 11 && nm[r][n]; n++) {
                int b = nm[r][n] - 1, e = 0;

                while (mn[b][e] != r + 1)
                    e++;
                t[n] = tanh_((tov[b][e] - z[b]) / 2);
            }
            for (int j = 0; j < n; j++) {
                int b = nm[r][j] - 1, e = 0;
                float p = 1;

                for (int i = 0; i < n; i++)
                    if (i != j)
                        p *= t[i];
                p = p > 0.999999f ? 0.999999f : p < -0.999999f ? -0.999999f : p;
                while (mn[b][e] != r + 1)
                    e++;
                tov[b][e] = -logf((1 + p) / (1 - p));
            }
        }
    }
    return -1;
}

/* -------------------------------------------------------- the receiver */

#define RING   65536                    /* samples kept: 5.4 s */
#define HOP    216                      /* a quarter of a frame */
#define NSTEP  29
#define BLOCK  (MSK_FRAME + NSTEP * HOP)        /* 0.594 s, a new one every half */
#define ADVANCE (16 * HOP)
#define TAPS   97
#define TOL    100                      /* Hz off its place, either way */
#define BIN    (12000.0f / MSK_FRAME)
#define REACH  15                       /* 2 TOL in bins */
#define CANDS  5
#define SYNC_N 42

struct cx { float r, i; };

static struct cx ring[RING];            /* the sound about 1500 Hz, at 0 */
static float loud[RING];                /* its power as it came */
static int16_t line[TAPS];
static int line_at;
static int64_t have, next;              /* samples in; the next block's first */
static float fir[TAPS], half[12], even[2 * REACH + 3];
static struct cx turn72[72], third[12], mix[8], sync_w[SYNC_N];
static int ready;
unsigned msk_skipped, msk_blocks;

static struct cx blk[BLOCK];
static struct { int start; float ferr, snr; } cand[CANDS];
static int n_cand, at_cand, at_pat, busy;
static int64_t blk_at;

static struct cx mul(struct cx a, struct cx b)
{
    return (struct cx){ a.r * b.r - a.i * b.i, a.r * b.i + a.i * b.r };
}

static void make(void)
{
    const float pi = 3.14159265f;
    float sum = 0;

    for (int i = 0; i < 12; i++)
        half[i] = sinf((float)i * pi / 12);
    for (int i = 0; i < 72; i++)
        turn72[i] = (struct cx){ cosf(2 * pi * (float)i / 72), -sinf(2 * pi * (float)i / 72) };
    for (int i = 0; i < 12; i++)        /* 1000 Hz, a twelfth a sample, about the twelve's middle */
        third[i] = (struct cx){ cosf(2 * pi * ((float)i - 5.5f) / 12), -sinf(2 * pi * ((float)i - 5.5f) / 12) };
    for (int k = 0; k < 2 * REACH + 3; k++) {
        float x = pi * (float)(k - REACH - 1) / 864;

        even[k] = x == 0 ? 1 : 12 * sinf(x) / sinf(12 * x);
    }
    for (int i = 0; i < 8; i++)         /* 1500 of 12000 Hz: an eighth a sample */
        mix[i] = (struct cx){ cosf(pi * (float)i / 4), -sinf(pi * (float)i / 4) };
    for (int i = 0; i < TAPS; i++) {    /* 1 kHz each way */
        float x = (float)(i - TAPS / 2), a = x == 0 ? pi / 6 : sinf(pi * x / 6) / x;

        fir[i] = a * (0.54f + 0.46f * cosf(2 * pi * x / TAPS));
        sum += fir[i];
    }
    for (int i = 0; i < TAPS; i++)
        fir[i] *= 2 / sum;              /* a sound's half that is left, whole again */
    memset(sync_w, 0, sizeof sync_w);
    for (int i = 0; i < 8; i++) {       /* odd bits on Q, half a pulse early; even on I */
        int from = i * 6 - 6;

        for (int k = 0; k < 12; k++) {
            int n = from + k;
            float v = half[k] * (sync8[i] ? 1 : -1);

            if (n < 0 || n >= SYNC_N)
                continue;
            if (i % 2)
                sync_w[n].r = v;
            else
                sync_w[n].i = v;
        }
    }
    ready = 1;
}

void msk_reset(void)
{
    if (!ready)
        make();
    memset(line, 0, sizeof line);
    have = next = 0;
    line_at = n_cand = at_cand = at_pat = busy = 0;
    msk_skipped = msk_blocks = 0;
}

void msk_push(const int16_t *x, int n)
{
    if (!ready)
        msk_reset();
    for (int i = 0; i < n; i++, have++) {
        struct cx z = { 0, 0 };
        int a, m;

        line[line_at] = x[i];
        /* tap k is the sample k ago; each sample's own mix goes with it */
        a = line_at;
        m = (int)(have & 7);
        for (int k = 0; k < TAPS; k++) {
            float v = fir[k] * line[a];

            z.r += v * mix[m].r;
            z.i += v * mix[m].i;
            a = a ? a - 1 : TAPS - 1;
            m = (m - 1) & 7;
        }
        line_at = line_at + 1 == TAPS ? 0 : line_at + 1;
        ring[have & (RING - 1)] = z;
        loud[have & (RING - 1)] = (float)x[i] * x[i];
    }
}

/* the squared signal's two lines, at 1000 Hz each side: how strong the
 * stronger is over its neighbours (*@over) and by itself, and how far off */
static float lines(const struct cx *z, float *over, float *ferr)
{
    static struct cx q[MSK_FRAME];
    float best = 0, bestr = 0;

    for (int n = 0; n < MSK_FRAME; n++) {
        float w = n < 12 ? (1 - cosf((float)n * 0.26179939f)) / 2 : n >= MSK_FRAME - 12 ? (1 - cosf((float)(MSK_FRAME - 1 - n) * 0.26179939f)) / 2 : 1;

        q[n] = (struct cx){ w * (z[n].r * z[n].r - z[n].i * z[n].i), w * 2 * z[n].r * z[n].i };
    }
    for (int side = -1; side <= 1; side += 2) {
        struct cx f[2 * REACH + 3], d12[MSK_FRAME / 12];
        float p[2 * REACH + 3], sum = 0;
        int pk = 1;

        /* the line to the middle, and twelve samples to one: 1 kHz is enough
         * for the 400 Hz looked at (its ends 7 % lower, put right) */
        for (int g = 0, n = 0; g < MSK_FRAME / 12; g++) {
            d12[g] = (struct cx){ 0, 0 };
            for (int k = 0; k < 12; k++, n++) {
                struct cx w = { third[k].r, side < 0 ? -third[k].i : third[k].i };

                d12[g].r += q[n].r * w.r - q[n].i * w.i;
                d12[g].i += q[n].r * w.i + q[n].i * w.r;
            }
        }
        for (int k = 0; k < 2 * REACH + 3; k++) {
            int b = k - REACH - 1, a = 0;

            b = b < 0 ? b + 72 : b;
            f[k] = (struct cx){ 0, 0 };
            for (int g = 0; g < MSK_FRAME / 12; g++) {
                const struct cx *w = &turn72[a];

                f[k].r += d12[g].r * w->r - d12[g].i * w->i;
                f[k].i += d12[g].r * w->i + d12[g].i * w->r;
                a += b;
                if (a >= 72)
                    a -= 72;
            }
            f[k].r *= even[k], f[k].i *= even[k];
            p[k] = f[k].r * f[k].r + f[k].i * f[k].i;
        }
        for (int k = 1; k <= 2 * REACH + 1; k++) {
            sum += p[k];
            if (p[k] > p[pk])
                pk = k;
        }
        sum = (sum - p[pk]) / (2 * REACH);
        if (p[pk] / (sum + 0.01f) > bestr)
            bestr = p[pk] / (sum + 0.01f);
        if (p[pk] >= best) {
            struct cx u = { f[pk - 1].r - f[pk + 1].r, f[pk - 1].i - f[pk + 1].i };
            struct cx d = { 2 * f[pk].r - f[pk - 1].r - f[pk + 1].r, 2 * f[pk].i - f[pk - 1].i - f[pk + 1].i };
            float dd = d.r * d.r + d.i * d.i, off = dd > 0 ? -(u.r * d.r + u.i * d.i) / dd : 0;

            best = p[pk];
            *ferr = ((float)(pk - REACH - 1) + off) * BIN / 2;
        }
    }
    *over = bestr;
    return best;
}

/* the block's sound, evened, and where in it a ping may be */
static void look(void)
{
    float det[NSTEP], over[NSTEP], ferr[NSTEP], sorted[NSTEP], sum = 0, k;

    for (int i = 0; i < BLOCK; i++)
        sum += loud[(blk_at + i) & (RING - 1)];
    k = sum > 0 ? 1 / sqrtf(sum / BLOCK) : 0;
    for (int i = 0; i < BLOCK; i++) {
        struct cx z = ring[(blk_at + i) & (RING - 1)];

        blk[i] = (struct cx){ z.r * k, z.i * k };
    }
    for (int s = 0; s < NSTEP; s++) {
        int j = s;

        det[s] = lines(blk + s * HOP, &over[s], &ferr[s]);
        for (; j && sorted[j - 1] > det[s]; j--)
            sorted[j] = sorted[j - 1];
        sorted[j] = det[s];
    }
    n_cand = 0;
    for (int kind = 0; kind < 2; kind++) {      /* the loud ones; then, if few, the clear ones */
        float *d = kind ? over : det, least = kind ? 12.0f : 3.0f;
        int more = kind ? n_cand < 3 ? CANDS - n_cand : 0 : CANDS;

        for (int s = 0; s < NSTEP && !kind; s++)
            det[s] /= sorted[NSTEP / 4] > 0 ? sorted[NSTEP / 4] : 1;
        while (more--) {
            int m = 0;

            for (int s = 1; s < NSTEP; s++)
                if (d[s] > d[m])
                    m = s;
            if (d[m] < least)
                break;
            if (fabsf(ferr[m]) <= TOL) {
                cand[n_cand].start = m * HOP;
                cand[n_cand].ferr = ferr[m];
                cand[n_cand++].snr = 6 * log10f(d[m]) - 9;
            }
            d[m] = 0;
        }
    }
    at_cand = at_pat = 0;
}

/* one frame, its first bit at @c's start: the message, or -1 */
static int frame(const struct cx *c, uint8_t *bit)
{
    static struct cx z[MSK_FRAME];
    float soft[144], llr[128], sum = 0, sq = 0, s;
    struct cx a = { 0, 0 };
    int wrong = 0;

    for (int n = 0; n < SYNC_N; n++) {  /* its phase: both sync words' */
        struct cx w = { sync_w[n].r, -sync_w[n].i }, u = mul(c[n], w), v = mul(c[n + 336], w);

        a.r += u.r + v.r;
        a.i += u.i + v.i;
    }
    s = sqrtf(a.r * a.r + a.i * a.i);
    if (s <= 0)
        return -1;
    a = (struct cx){ a.r / s, -a.i / s };
    for (int n = 0; n < MSK_FRAME; n++)
        z[n] = mul(c[n], a);
    for (int i = 0; i < 144; i++) {     /* each bit's pulse */
        float v = 0;
        int from = i * 6 - 6;

        for (int k = 0; k < 12; k++) {
            int n = from + k;

            n = n < 0 ? n + MSK_FRAME : n >= MSK_FRAME ? n - MSK_FRAME : n;
            v += half[k] * (i % 2 ? z[n].r : z[n].i);
        }
        soft[i] = v;
        sum += v;
        sq += v * v;
    }
    for (int i = 0; i < 8; i++)
        wrong += ((soft[i] >= 0) != sync8[i]) + ((soft[56 + i] >= 0) != sync8[i]);
    if (wrong > 4)
        return -1;
    s = sqrtf(sq / 144 - sum / 144 * (sum / 144));
    if (!(s > 0))
        return -1;
    s = 2 / (0.60f * 0.60f) / s;
    for (int i = 0; i < 128; i++)
        llr[i] = soft[i < 48 ? i + 8 : i + 16] * s;
    return msk_decode(llr, bit);
}

/* candidate @c with the frames of @pat (a bit each) averaged */
static int try_one(int c, int pat, struct msk_heard *h)
{
    static struct cx sum[2 * MSK_FRAME], keep[2 * MSK_FRAME];
    static float x[MSK_FRAME], xk[MSK_FRAME];
    int ib = cand[c].start - MSK_FRAME, navg = __builtin_popcount((unsigned)pat);
    float best = 0, df = 0;

    ib = ib < 0 ? 0 : ib > BLOCK - 3 * MSK_FRAME ? BLOCK - 3 * MSK_FRAME : ib;
    for (int f = -4; f <= 4; f++) {     /* 2 Hz a step */
        float hz = cand[c].ferr + 2.0f * (float)f, w = -2 * 3.14159265f * hz / MSK_RATE, top = 0;
        struct cx r = { cosf(w), sinf(w) }, p = { 1, 0 };

        memset(sum, 0, sizeof(struct cx) * MSK_FRAME);
        for (int n = 0; n < 3 * MSK_FRAME; n++) {
            if (pat >> (n / MSK_FRAME) & 1) {
                struct cx v = mul(blk[ib + n], p);

                sum[n % MSK_FRAME].r += v.r;
                sum[n % MSK_FRAME].i += v.i;
            }
            p = mul(p, r);
            if (n % 256 == 255) {
                float g = 1.5f - 0.5f * (p.r * p.r + p.i * p.i);

                p.r *= g, p.i *= g;
            }
        }
        memcpy(sum + MSK_FRAME, sum, sizeof(struct cx) * MSK_FRAME);
        for (int s = 0; s < MSK_FRAME; s++) {   /* where its sync words are */
            const struct cx *a = sum + s, *b = sum + (s + 336) % MSK_FRAME;
            float re = 0, im = 0;

            for (int n = 0; n < SYNC_N; n++) {
                float ur = a[n].r + b[n].r, ui = a[n].i + b[n].i;

                re += ur * sync_w[n].r + ui * sync_w[n].i;
                im += ui * sync_w[n].r - ur * sync_w[n].i;
            }
            x[s] = re * re + im * im;
            if (x[s] > top)
                top = x[s];
        }
        if (top > best) {
            best = top;
            df = 2.0f * (float)f;
            memcpy(keep, sum, sizeof keep);
            memcpy(xk, x, sizeof xk);
        }
    }
    if (sqrtf(best) / (48 * sqrtf((float)navg)) < 1.3f)
        return 0;
    for (int pk = 0; pk < 2; pk++) {
        int m = 0;

        for (int s = 1; s < MSK_FRAME; s++)
            if (xk[s] > xk[m])
                m = s;
        for (int s = m - 7 < 0 ? 0 : m - 7; s <= m + 7 && s < MSK_FRAME; s++)
            xk[s] = 0;
        for (int d = 0; d < 3; d++) {
            int s = (m + (d == 1 ? -1 : d == 2) + MSK_FRAME) % MSK_FRAME, t = frame(keep + s, h->bit);

            if (t >= 0 && t < 18) {
                h->turned = t;
                h->frames = navg;
                h->snr = (int)floorf(cand[c].snr + 0.5f);
                h->hz = MSK_MID + cand[c].ferr + df;
                h->at = blk_at + cand[c].start - TAPS / 2;
                return 1;
            }
        }
    }
    return 0;
}

int msk_step(struct msk_heard *h)
{
    static const uint8_t pats[6] = { 2, 1, 4, 3, 6, 7 };

    if (!busy) {
        if (have - next < BLOCK)
            return -1;
        while (have - next > RING - BLOCK) {    /* too far behind */
            next += ADVANCE;
            msk_skipped++;
        }
        blk_at = next;
        next += ADVANCE;
        msk_blocks++;
        look();
        busy = n_cand > 0;
        return 0;
    }
    if (try_one(at_cand, pats[at_pat], h)) {
        busy = 0;                       /* one message a block, as WSJT-X */
        return 1;
    }
    if (++at_pat == 6) {
        at_pat = 0;
        busy = ++at_cand < n_cand;
    }
    return 0;
}
