/* SPDX-License-Identifier: GPL-3.0-only
 * MSK144.BIN: a receiver of MSK144's meteor pings for an IC-705 with
 * ShackBox, a card app made with the ShackBox SDK. Receive only: nothing
 * here can transmit. The work is msk.h's, on the kit's listening task; the
 * page only shows what was heard. */
#include "app_kit.h"
#include "ftext.h"
#include "kit_clock.h"
#include "kit_listen.h"
#include "kit_page.h"
#include "kit_radio.h"
#include "lib.h"
#include "msk.h"
#include "popup.h"
#include "remote.h"
#include "theme.h"

#define LINES  50                       /* kept */
#define SHOWN  8
#define ROW_H  19
#define SAME_S 3                        /* the same message within: one ping, or one train of them */

struct line {
    uint32_t sec;                       /* Unix time; 0 no clock */
    int snr, hz, times;
    char text[FTEXT_MAX];
};

/* both sides', only between kit_lock and kit_unlock */
static struct line kept[LINES];         /* a ring: kept[(first + i) % LINES] */
static int n_kept, first;
static unsigned seq;

/* ------------------------------------------------ the decoder's side */

static int64_t clock_off, samples;      /* a sample's number to UTC, in samples: the least late seen */
static int64_t last_at;                 /* the newest line's sample */
static int clock_have, clock_was;
static volatile unsigned long messages;

static int start(void)
{
    msk_reset();
    samples = clock_have = 0;
    last_at = -MSK_RATE * 60;
    return 0;
}

static void push(const int16_t *x, int n)
{
    uint64_t ms;
    int src = kit_clock(&ms);

    msk_push(x, n);
    samples += n;
    if (src == KIT_CLOCK_NONE) {
        clock_have = 0;
        return;
    }
    /* sound comes in batches, late by what waited: the earliest arrival
     * seen is the true one; a clock set anew starts over */
    int64_t off = (int64_t)ms * (MSK_RATE / 1000) - samples;

    if (!clock_have || src != clock_was || off < clock_off || off > clock_off + 3 * MSK_RATE)
        clock_off = off;
    clock_have = 1;
    clock_was = src;
}

static void turn(void)
{
    struct msk_heard h;
    struct line l, *was;

    if (msk_step(&h) != 1)
        return;
    memset(&l, 0, sizeof l);
    if (!ftext(h.bit, l.text) && h.turned > 6)
        return;                         /* a kind nobody here can check, and many bits wrong: chance */
    l.sec = clock_have ? (uint32_t)((h.at + clock_off) / MSK_RATE) : 0;
    l.snr = h.snr;
    l.hz = (int)(h.hz + 0.5f);
    l.times = 1;
    kit_lock();
    was = n_kept ? &kept[(first + n_kept - 1) % LINES] : 0;
    if (was && h.at - last_at < SAME_S * MSK_RATE && !strcmp(was->text, l.text)) {
        was->times++;                   /* again: its strongest */
        if (l.snr > was->snr)
            was->snr = l.snr, was->hz = l.hz;
    } else {
        if (n_kept == LINES)
            first = (first + 1) % LINES;
        else
            n_kept++;
        kept[(first + n_kept - 1) % LINES] = l;
        messages++;
    }
    last_at = h.at;
    seq++;
    kit_unlock();
}

static const struct kit_listener listener = { .rate = MSK_RATE, .start = start, .push = push, .turn = turn };

/* --------------------------------------------------- the page's side */

/* where MSK144 is: North America's and Europe's calling frequencies */
static const uint32_t place[4] = { 50260000, 144150000, 50280000, 144360000 };
static const char *const place_name[4] = { "50.260", "144.150", "50.280", "144.360" };
enum { CLEAR, PLACE, LEAVE = PLACE + 4 };

static struct {
    lv_obj_t *top, *state, *row[SHOWN][5], *none, *key[4];
    void (*exit)(void);
    unsigned seq;
    int back;                           /* MULTI: lines back from the newest */
    const char *note;                   /* a key's refusal */
} ui;

static void on_key(lv_event_t *e)
{
    int k = (int)(intptr_t)lv_event_get_user_data(e);

    if (k == LEAVE) {
        ui.exit();
        return;
    }
    if (k >= PLACE) {
        ui.note = kit_rx_tune(KIT_RX_MAIN, place[k - PLACE], KIT_USB) ? "Cannot tune there" : 0;
        return;
    }
    kit_lock();
    n_kept = first = 0;
    seq++;
    kit_unlock();
    ui.back = 0;
}

static lv_obj_t *key(lv_obj_t *root, int n, int x, int w, const char *text)
{
    lv_obj_t *k = ui_box(root, x, UI_PAGE_RETURN_Y, w, UI_POPUP_RETURN_H);

    ui_tile_style(k, UI_TILE_NORMAL);
    lv_obj_add_flag(k, LV_OBJ_FLAG_CLICKABLE);
    lv_obj_add_event_cb(k, on_key, LV_EVENT_CLICKED, (void *)(intptr_t)n);
    if (text)
        lv_obj_center(ui_text(k, &ui_font_semi_14, UI_FG, text));
    else
        ui_return_icon(k);
    return k;
}

static void build(lv_obj_t *root, int top, void (*exit)(void))
{
    static const char *const head[5] = { "UTC", "dB", "Hz", "x", "Message" };
    static const int x[5] = { 10, 78, 116, 164, 196 };

    memset(&ui, 0, sizeof ui);
    ui.exit = exit;
    ui.top = ui_text(root, &ui_font_semi_14, UI_FG, "");
    lv_obj_set_pos(ui.top, 10, top + 5);
    ui.state = ui_text(root, &ui_font_semi_14, UI_CYAN, "");
    lv_obj_set_pos(ui.state, 262, top + 5);
    for (int c = 0; c < 5; c++) {
        lv_obj_set_pos(ui_text(root, &ui_font_semi_12, UI_DIM, head[c]), x[c], top + 25);
        for (int i = 0; i < SHOWN; i++) {
            ui.row[i][c] = ui_text(root, &ui_font_semi_14, c == 4 ? UI_FG : UI_DIM, "");
            lv_obj_set_pos(ui.row[i][c], x[c], top + 40 + i * ROW_H);
        }
    }
    ui.none = ui_text(root, &ui_font_semi_14, UI_DIM,
                      "Meteor pings: a tenth of a second each, minutes apart.\nLeave it listening; the mornings are best.");
    lv_obj_set_pos(ui.none, 10, top + 44);
    key(root, CLEAR, 6, 66, "CLEAR");
    for (int i = 0; i < 4; i++)
        ui.key[i] = key(root, PLACE + i, 78 + i * 80, 76, place_name[i]);
    key(root, LEAVE, LV_HOR_RES - 70, 64, 0);
    ui.seq = seq - 1;
    kit_listen(&listener);
}

static void show(lv_obj_t *l, const char *t)
{
    if (strcmp(t, lv_label_get_text(l)))
        lv_label_set_text(l, t);
}

static void rows(void)
{
    static struct line l[SHOWN];
    int n, back;
    char t[24];

    kit_lock();
    ui.seq = seq;
    if (ui.back > n_kept - SHOWN)
        ui.back = n_kept > SHOWN ? n_kept - SHOWN : 0;
    back = ui.back;
    n = n_kept - back > SHOWN ? SHOWN : n_kept - back;
    for (int i = 0; i < n; i++)         /* the newest at the top */
        l[i] = kept[(first + n_kept - 1 - back - i) % LINES];
    kit_unlock();
    if (n)
        lv_obj_add_flag(ui.none, LV_OBJ_FLAG_HIDDEN);
    else
        lv_obj_remove_flag(ui.none, LV_OBJ_FLAG_HIDDEN);
    for (int i = 0; i < SHOWN; i++) {
        if (i >= n) {
            for (int c = 0; c < 5; c++)
                show(ui.row[i][c], "");
            continue;
        }
        if (l[i].sec)
            format(t, sizeof t, "%02u:%02u:%02u", (unsigned)(l[i].sec / 3600 % 24), (unsigned)(l[i].sec / 60 % 60), (unsigned)(l[i].sec % 60));
        else
            format(t, sizeof t, "--");
        show(ui.row[i][0], t);
        format(t, sizeof t, "%s%d", l[i].snr < 0 ? "-" : "+", l[i].snr < 0 ? -l[i].snr : l[i].snr);
        show(ui.row[i][1], t);
        format(t, sizeof t, "%d", l[i].hz);
        show(ui.row[i][2], t);
        format(t, sizeof t, "%d", l[i].times > 99 ? 99 : l[i].times);
        show(ui.row[i][3], t);
        show(ui.row[i][4], l[i].text);
    }
}

static void update(void)
{
    struct kit_rx rx;
    char t[80];

    kit_rx_get(KIT_RX_MAIN, &rx);
    format(t, sizeof t, "MSK144   %u.%03u kHz %s%s", (unsigned)(rx.hz / 1000), (unsigned)(rx.hz % 1000), kit_mode_name(rx.mode),
           rx.mode == KIT_USB ? "" : " (use USB)");
    show(ui.top, t);
    for (int i = 0; i < 4; i++)
        ui_tile_style(ui.key[i], rx.hz == place[i] ? UI_TILE_CYAN : UI_TILE_NORMAL);
    if (ui.note)
        show(ui.state, ui.note);
    else if (kit_listen_state() == KIT_LISTEN_FAILED)
        show(ui.state, "No receive audio");
    else if (msk_skipped * 10 > msk_blocks)
        show(ui.state, "Too slow: some sound left out");
    else {
        format(t, sizeof t, "listening, %lu heard", messages);
        show(ui.state, t);
    }
    if (ui.seq != seq)
        rows();
}

static void closed(void)
{
    kit_listen_stop();
}

/* MAIN tunes, 10 Hz a step */
static void main_dial(int steps)
{
    struct kit_rx rx;

    if (!kit_rx_get(KIT_RX_MAIN, &rx) && rx.up)
        kit_rx_tune(KIT_RX_MAIN, rx.hz + (uint32_t)(steps * 10), KIT_MODE_KEEP);
}

/* MULTI: through the lines kept */
static void multi(int steps)
{
    ui.back += steps;
    if (ui.back < 0)
        ui.back = 0;
    ui.seq = seq - 1;
}

static const struct kit_page page = {
    .build = build, .update = update, .closed = closed, .main_dial = main_dial, .multi = multi,
};

static int cmd_msk(int argc, char **argv)
{
    static struct line l;

    (void)argc;
    (void)argv;
    say("MSK144: %lu messages, %u blocks of sound, %u left out, %lu samples lost\n", messages, msk_blocks, msk_skipped,
        (unsigned long)kit_listen_lost());
    for (int i = 0; i < LINES; i++) {
        int have;

        kit_lock();
        have = i < n_kept;
        if (have)
            l = kept[(first + i) % LINES];
        kit_unlock();
        if (!have)
            break;
        say("  %02u%02u%02u %d dB %d Hz x%d %s\n", (unsigned)(l.sec / 3600 % 24), (unsigned)(l.sec / 60 % 60), (unsigned)(l.sec % 60), l.snr, l.hz,
            l.times, l.text);
    }
    return CMD_OK;
}

static const struct remote_command commands[] = {
    { "msk", "", 0, "MSK144: what it heard", cmd_msk },
};

const struct app_def app_def = {
    .name = "MSK144",
    .commands = commands,
    .n_commands = 1,
    .keep_tune = 1,
    .shell = &kit_page_shell,
    .page = &page,
};
