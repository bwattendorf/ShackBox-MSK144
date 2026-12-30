# MSK144 for the IC-705 with ShackBox (work in progress)

A card app, `MSK144.BIN`, that receives MSK144, the mode of meteor scatter, on
an IC-705 running [ShackBox](https://github.com/bwattendorf/ShackBox). It
cannot transmit. This is not an Icom product or update.

**Status: PC-tested. It has not run on a radio yet.** It reads the stations in
both of WSJT-X's sample recordings (`181211_120500.wav`: K1JT WA4CQG;
`181211_120800.wav`: W4IMD and KD9VV). On made-up pings in noise it reads
nearly all of 80 ms and longer at +4 dB, and of 160 ms and longer at 0 dB (in
2500 Hz). In 3 minutes of noise alone it gave no false message.

Not written: the short messages (`<CALL1 CALL2> R+03`), and averaging over more
than three frames. Contest messages and long calls are shown as "another kind".

## Use

A key tunes to a calling frequency: 50.260 and 144.150 MHz (North America),
50.280 and 144.360 MHz (Europe). MAIN tunes, MULTI goes back through the last
50 messages, CLEAR empties the list. `x` is how often a message came in one
train of pings. The GPS gives the time. Pings are short and minutes apart:
leave it listening.

## Build

With the ShackBox SDK of v1.0.0-rc.3 or later:

    make MSK144/pings.wav           # the made-up pings for the test
    python3 sdk.py build MSK144
    python3 sdk.py test MSK144

    make test                       # the receiver's own tests, on a PC
    ./test_wav FILE.wav             # a recording: 12 kHz, 16 bit, mono

## Licence

**GPL-3.0-only as a whole** (COPYING): the code, the frame and the receiver's
plan come from [WSJT-X](https://wsjt.sourceforge.io/) by K1JT, K9AN, G4WJS and
the WSJT Development Group (`upstream/`, unchanged; `upstream/SOURCE` says
which version). They do not endorse this.

Files that say `SPDX-License-Identifier: MIT OR GPL-3.0-only` are our own work
and may be used under either. No other file may be copied into ShackBox,
which is MIT. ShackBox's app kit, LVGL, FreeRTOS and the TI Wi-Fi driver
(MIT, BSD) may be linked here; the OpenDMR files (non-commercial) may not.

    python3 tables.py upstream MSK144/msk_tables.h   # only when upstream changes
