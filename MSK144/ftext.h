/* SPDX-License-Identifier: MIT OR GPL-3.0-only
 * The text of a 77-bit message (FT8's, FT4's and FST4's are the same):
 * ShackBox's crates/ft8/src/message.rs, MIT, in C. */
#ifndef FTEXT_H
#define FTEXT_H
#include <stdint.h>
#define FTEXT_MAX 40
/* @bit: a bit a byte. 1 and the text; 0 a kind of message this does not know
 * (contests, long calls, telemetry): @out says which */
int ftext(const uint8_t bit[77], char out[FTEXT_MAX]);
#endif
