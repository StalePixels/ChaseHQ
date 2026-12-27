/* The two scenes that run on the engine: the attract drive, where the car
 * keeps itself on the road, and the escape, where the target drives into the
 * tunnel. They are in main memory. */
#include <stdint.h>
#include <string.h>
#include <arch/zxn.h>
#include <intrinsic.h>
#include <z80.h>

#include "mem/mem.h"
#include "front/inside.h"

#define BEAM_OUT      192           /* the line under the playfield */
#define BEAM_SPARE    12
#define STEPS_MOST    10
#define NOISE_FRAMES  45            /* the start noise */
#define VIEW_STEP     9
#define L2_SHOWN      0x02          /* port 0x123B */

/* Where a stage keeps the start of its map, for a game and for the attract
 * drive: 14 bytes. */
#define SETUP_BYTES   14
#define SETUP_GAME    ((void *)ORIG_STAGE(0x5D1D))
#define SETUP_ATTRACT ORIG_STAGE(0x5D2B)

/* The original's text, with the common data at WIN_A. */
#define COMMON_TEXT(a) ((const uint8_t *)((a) - COMMON_BASE + WIN_A))
#define TEXT_CREDITS  0x82ADU
#define TEXT_OFFICERS 0x830FU
#define TEXT_GEAR     0x8285U
#define TEXT_ENTER    0x8296U
#define TEXT_FAILED   0x9908U       /* a radio block */
#define OFFICERS_ROWS 2             /* lines before the table's rows */

#define ATTRACT_SPEED 0x190
#define ESCAPE_SPEED  250
#define ESCAPE_ACROSS 0x4C
#define TUNNEL_NEAR   7             /* segments: the camera stops */
#define TARGET_AT     5             /* the barriers fall */
#define UP            200           /* rows: the player's car is not there */

#define STATE_IN      0             /* a fade; the text; the last fade */
#define STATE_CREDITS 1
#define STATE_BEST    2
#define STATE_OUT     3
#define STATE_DONE    4
static uint8_t state;

static uint8_t kind;
static uint8_t pass_n;
static uint8_t kept[4];             /* the player's score */

/* --- pictures --------------------------------------------------------------*/

static void picture(void)
{
    /* the arrow over the target is for the player */
    caught = CAUGHT_FADE;
    if (tunnel_near)
        sp_far16(tunnel_find, SP_BANK16(BANK_GAME));
    sp_far16(draw, SP_BANK16(BANK_GVIEW));
    if (tunnel_end)
        sp_far16(tunnel_draw, SP_BANK16(BANK_GAME));
    sp_far16(hud_draw, SP_BANK16(BANK_GHUD));
    caught = CAUGHT_NO;
}

static void flip(void)
{
    uint8_t shown = ZXN_READ_REG(REG_LAYER_2_RAM_PAGE);
    uint8_t hidden = ZXN_READ_REG(REG_LAYER_2_SHADOW_RAM_PAGE);

    ZXN_NEXTREGA(REG_LAYER_2_RAM_PAGE, hidden);
    ZXN_NEXTREGA(REG_LAYER_2_SHADOW_RAM_PAGE, shown);
}

/* The road and the sprites change after the beam's last row of the playfield. */
static void picture_show(void)
{
    uint16_t line;

    do
        line = video_line();
    while (line < BEAM_OUT || line > frame_lines - BEAM_SPARE);
    flip();
    sp_far16(sprites_send, SP_BANK16(BANK_GVIEW));
    sp_far16(hud_lights, SP_BANK16(BANK_GHUD));
}

/* --- text over the playfield -----------------------------------------------*/

static uint16_t text_at;            /* 0 when none runs */
static uint8_t text_wait, text_line;

static void text_rows_clear(void)
{
    ZXN_WRITE_MMU3(PAGE_MAP);
    memset(CELL(0, ROW_OF(PLAYFIELD_Y)), 0, 17 * COLUMNS * 2);
}

#define NO_ROW        0xFF

/* A line of overlay text, from its colour on. blank puts spaces. `best` is a
 * row of the table of the best scores to put in its place. Returns the address
 * after the line. */
static uint16_t text_put(uint16_t a, uint8_t style, uint8_t blank, uint8_t best)
{
    uint8_t text[33];
    uint8_t n = 0, attr, col, row, g;
    uint8_t *cell;
    uint16_t to;
    const uint8_t *p;

    ZXN_WRITE_MMU2(DATA_COMMON);
    p = COMMON_TEXT(a);
    attr = p[0] & 2 ? A_TEXT2 : A_TEXT;
    to = *(const uint16_t *)(p + 1);            /* the original's back buffer */
    p += 5;
    do
        text[n] = p[n];
    while (!(text[n++] & 0x80));
    a += 5 + n;

    col = COL_OF((uint8_t)(to & 31) << 3);
    row = ROW_OF(PLAYFIELD_Y + (uint8_t)(((uint8_t)to & 0xE0) >> 1) + (uint8_t)((to >> 8) & 15) + 1);
    if (best != NO_ROW) {
        /* the original copies the first three into the text */
        ZXN_WRITE_MMU2(DATA_TITLE);
        p = (const uint8_t *)(SCORE_ROWS - 0x8000U) + (uint8_t)(best * SCORE_STRIDE);
        memcpy(text, p, 15);
        memcpy(text + 15, p + 17, 7);
        memcpy(text + 22, p + 25, 6);
    }
    ZXN_WRITE_MMU3(PAGE_MAP);
    cell = CELL(col, row);
    for (col = 0; col < n; ++col, cell += 2) {
        g = blank ? 0xFF : glyph_of(text[col]);
        cell[1] = attr;
        if (style == 3) {
            cell[0] = g == 0xFF ? T_BLANK : T_TALL + (g << 1);
            cell[COLUMNS * 2] = g == 0xFF ? T_BLANK : T_TALL + 1 + (g << 1);
            cell[COLUMNS * 2 + 1] = attr;
        } else {
            cell[0] = g == 0xFF ? T_BLANK : T_SMALL + g;
        }
    }
    return a;
}

static void text_begin(uint16_t a)
{
    ZXN_WRITE_MMU2(DATA_COMMON);
    text_wait = *COMMON_TEXT(a);
    text_at = a + 1;
    text_line = 0;
}

/* Once a pass: the next line when its time has come. Returns 0 at the end. */
static uint8_t text_pass(void)
{
    const uint8_t *p;

    if (--text_wait)
        return 1;
    ZXN_WRITE_MMU2(DATA_COMMON);
    p = COMMON_TEXT(text_at);
    text_wait = p[0];
    if (!p[1]) {
        text_at = 0;
        text_rows_clear();
        return 0;
    }
    text_at = text_put(text_at + 2, p[1], 0, state == STATE_BEST && text_line >= OFFICERS_ROWS ? text_line - OFFICERS_ROWS : NO_ROW);
    ++text_line;
    return 1;
}

/* --- the attract drive -----------------------------------------------------*/

/* The car keeps to the middle of the road, by the original's rules. */
static void wheel_turn(void)
{
    uint8_t in = IN_GAS;
    int16_t x = road_pos >> 5;

    if (x >= 0x105)
        in |= IN_RIGHT;
    else if (x < 0xF5)
        in |= IN_LEFT;
    if ((speed < 150) == gear)
        in |= IN_GEAR;
    input = in;
}

static uint8_t attract_pass(void)
{
    uint8_t run;

    wheel_turn();
    if (~z80_inp(0xBFFE) & 1)
        return TITLE_MENU;
    if (controls_chosen && controls_read() & IN_GEAR)
        return TITLE_START;
    if (state == STATE_IN || state == STATE_OUT) {
        run = fade_pass();
        if (state == STATE_OUT && run)
            return TITLE_ENDED;
    } else {
        run = text_pass();
    }
    if (!run) {
        ++state;
        if (state == STATE_CREDITS)
            text_begin(TEXT_CREDITS);
        else if (state == STATE_BEST)
            text_begin(TEXT_OFFICERS);
        else if (state == STATE_OUT)
            fade_begin(1);
    }
    /* what to press: four passes on and four off */
    if (state == STATE_CREDITS || state == STATE_BEST)
        text_put((controls_chosen ? TEXT_GEAR : TEXT_ENTER) + 1, 2, !(pass_n & 4), NO_ROW);
    return TITLE_ENDED;
}

/* --- the escape ------------------------------------------------------------*/

static uint8_t tunnel_far(void)
{
    uint8_t i;

    for (i = 0; i < DEPTHS; ++i) {
        if ((ring_lanes[(uint8_t)(ring_at + i) & RING_MASK] & LANE_FORK) == 0x41)
            break;
    }
    return i;
}

static void escape_begin(void)
{
    car_t *t = &cars[0];

    memset(cars, 0, sizeof(cars));
    t->used = 1;
    t->kind = KIND_AT_REST;             /* it only drives */
    t->dist = 1;
    t->across = t->to_across = ESCAPE_ACROSS;
    t->model = MODEL_TARGET;
    rate_set(t, ESCAPE_SPEED);
    speed = ESCAPE_SPEED + 1;
    input = IN_GAS;
    turbos = 0;
    car_up = UP;
    say(TEXT_FAILED, 0xFF);
}

static void escape_pass(void)
{
    uint8_t i;

    memcpy(score, kept, sizeof(kept));          /* the drive scores nothing */
    sp_far16(hud_pass, SP_BANK16(BANK_GHUD));
    if (state == STATE_IN) {
        if (!fade_pass()) {
            state = STATE_BEST;
            show = SHOW_GAME_OVER;
            show_new = 1;
        }
    }
    if (speed && tunnel_far() < TUNNEL_NEAR) {
        speed = 0;
        input = 0;
    } else if (speed) {
        /* what the pull of the car leaves is the speed of the camera */
        speed = ESCAPE_SPEED + 1;
        input = IN_GAS;
    }
    if (cars[0].used && cars[0].dist == TARGET_AT && !speed) {
        for (i = 1; i < 4; ++i)
            cars[i].hit = 0xFF;
    }
    if (state == STATE_OUT) {
        if (!fade_pass())
            state = STATE_DONE;
    } else if (state == STATE_BEST && !speed && !cars[0].used && !say_block && !say_running) {
        /* the fade needs the cells of the text */
        text_rows_clear();
        state = STATE_OUT;
        fade_begin(1);
    }
}

/* --- the loop --------------------------------------------------------------*/

static uint8_t pass_end(void)
{
    /* the clock stands, and so does the end of the stage */
    clock_state = CLOCK_GONE;
    show_done = 0;
    if (kind == DRIVE_ATTRACT)
        input_mask = 0;
    input_tapped = 0;
    if (kind == DRIVE_ESCAPE) {
        car_up = UP;
        no_traffic = 1;
    }
    sp_far16(pass, SP_BANK16(BANK_GAME));
    stage_end = END_NONE;
    fx_next = fx_priority = 0;
    speech_next = 0;
    ++pass_n;
    if (kind == DRIVE_ATTRACT)
        return attract_pass();
    escape_pass();
    return TITLE_ENDED;
}

/* The stage's tiles and data, for the attract drive. */
static void stage_make(void)
{
    files_map();
    load_group(GROUP_STAGE1 + stage - 1);
    view_step = VIEW_STEP - 1;
    do {
        files_map();
        load_palette(SET_COMMON, RPC_SELECT_LAYER_2_PALETTE_0);
        load_palette(SET_STAGE1 + stage - 1, RPC_SELECT_LAYER_2_PALETTE_0);
        ++view_step;
    } while (sp_far16(view_stage, SP_BANK16(BANK_GSET)));
    sp_far16(sprites_reset, SP_BANK16(BANK_GVIEW));
    sp_far16(road_reset, SP_BANK16(BANK_GVIEW));
}

uint8_t drive(uint8_t what)
{
    uint8_t end = TITLE_ENDED, done, due, first = ZXN_READ_REG(REG_LAYER_2_RAM_PAGE), on = 0;
    uint8_t setup[SETUP_BYTES];

    kind = what;
    playfield_show(0);
    sprites_hide();
    cells_clear();
    panel_score();
    playfield_clear(first << 1);
    if (what == DRIVE_ATTRACT) {
        if (!stage || stage > 5)
            stage = 1;
        stage_make();
        ZXN_WRITE_MMU2(DATA_STAGE);
        memcpy(setup, SETUP_ATTRACT, SETUP_BYTES);
    } else {
        ZXN_WRITE_MMU2(DAT_PAGE(DATA_COMMON, DAT_ROAD_ESCAPE_SETUP));
        memcpy(setup, (const uint8_t *)(WIN_A + DAT_OFS(DAT_ROAD_ESCAPE_SETUP)), SETUP_BYTES);
        ZXN_WRITE_MMU2(DATA_STAGE);
    }
    memcpy(SETUP_GAME, setup, SETUP_BYTES);
    memcpy(kept, score, sizeof(kept));

    sp_far16(stage_begin, SP_BANK16(BANK_GAME));
    curtain = 0;
    sp_far16(hud_stage, SP_BANK16(BANK_GHUD));
    playfield_show(0);
    pass_n = 0;
    state = STATE_IN;
    text_at = 0;
    car_up = 0;
    if (what == DRIVE_ATTRACT) {
        cars[0].used = 0;
        speed = ATTRACT_SPEED;
        wheel_turn();
        panel_score();
    } else {
        escape_begin();
    }
    speech_next = 0;
    show_new = 0;                       /* or hud_pass clears the fade */
    fade_begin(0);
    intrinsic_ei();

    done = front_steps;
    while (end == TITLE_ENDED && state != STATE_DONE) {
        due = front_steps - done;
        done += due;
        if (due > STEPS_MOST)
            due = STEPS_MOST;
        for (; due && end == TITLE_ENDED; --due) {
            /* with an arrest on, the keys leave `input` alone */
            caught = CAUGHT_STOPPING;
            sp_far16(step, SP_BANK16(BANK_GAME));
            caught = CAUGHT_NO;
            if (step_in_pass == PASS_STEPS) {
                sp_far16(project, SP_BANK16(BANK_GVIEW));
                end = pass_end();
            }
        }
        sp_far16(project, SP_BANK16(BANK_GVIEW));
        picture();
        picture_show();
        if (!on) {
            on = 1;
            ZXN_NEXTREGA(REG_SPRITE_LAYER_SYSTEM, 0x40 | RSLS_LAYER_PRIORITY_USL | RSLS_SPRITES_VISIBLE);
            IO_123B = L2_SHOWN;
            playfield_show(1);
        }
    }

    if (end == TITLE_START) {
        caught = CAUGHT_ARREST;             /* no engine and no siren */
        siren = 0;
        sound_start();
        speech_next = SPEECH_NOISE;
        front_sound = 1;
        for (due = NOISE_FRAMES; due; --due)
            intrinsic_halt();
    }
    intrinsic_di();
    memcpy(score, kept, sizeof(kept));
    playfield_show(0);
    sprites_hide();
    if (ZXN_READ_REG(REG_LAYER_2_RAM_PAGE) != first)
        flip();
    return end;
}
