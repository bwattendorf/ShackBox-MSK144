/* SPDX-License-Identifier: GPL-3.0-only
 * MSK144: the code, the frame and a receiver of short pings, after WSJT-X's
 * lib/msk144*.f90, genmsk_128_90.f90, bpdecode128_90.f90 (Copyright (C)
 * J. Taylor K1JT, S. Franke K9AN, W. Somerville G4WJS and the WSJT
 * Development Group), rewritten in C. No allocation, no radio.
 * NEVER copy any of this into ShackBox, which is MIT: see README.md. */
#ifndef MSK_H
#define MSK_H
#include <stdint.h>

#define MSK_RATE  12000
#define MSK_FRAME 864                   /* samples: 144 bits, 72 ms */
#define MSK_MID   1500                  /* Hz, the signal's middle */

uint16_t msk_crc13(const uint8_t bit[77]);
void msk_encode(const uint8_t bit[77], uint8_t cw[128]);
void msk_frame(const uint8_t bit[77], uint8_t frame[144]);
int  msk_unsat(const uint8_t cw[128]);
/* belief propagation, @llr + is 1: the hard bits it turned, and the message; -1 none */
int  msk_decode(const float llr[128], uint8_t bit[77]);

struct msk_heard {
    uint8_t bit[77];
    int snr;                            /* dB in 2500 Hz, of the ping's strongest frame */
    float hz;                           /* its middle */
    int64_t at;                         /* the ping's sample, counted from msk_reset */
    int frames;                         /* averaged: 1 to 3 */
    int turned;                         /* bits the code put right */
};

void msk_reset(void);
/* the receiver's sound, 12 kHz, any number of samples */
void msk_push(const int16_t *x, int n);
/* a piece of the work (some ms on the radio): 1 one message in *@h; 0 more to
 * do; -1 nothing until more sound comes. Too slow for the sound: whole blocks
 * are left out, msk_skipped counts them */
int  msk_step(struct msk_heard *h);
extern unsigned msk_skipped, msk_blocks;
#endif
