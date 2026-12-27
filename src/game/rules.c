/* Bank game: the clock, the score, the chase and its end, and the order of
 * the work in a step and in a pass. */
#include <stdint.h>
#include <string.h>
#include <arch/zxn.h>

#include "mem/mem.h"
#include "game/game.h"
#include "game/rules.h"

#define CLOCK_PASSES  15            /* passes in a second of the game's clock */
#define CLOCK_START   0x60
#define CLOCK_LOW     0x15
#define SMASHES       20
#define HALT_PASSES   20
#define CAUGHT_ACROSS 35

uint8_t lane_place[4];
uint8_t lane_rate[2][4];
uint8_t wobble_rows[40];
uint8_t wobble_start[10];
uint8_t horizon_rate[32];
uint8_t jump_steps[20];
uint8_t jump_start[10];
uint8_t delays[3];

extern uint8_t random_seed[3];

static uint8_t halt, wait, count_part;

/* --- score -----------------------------------------------------------------*/

/* Adds two BCD bytes and the carry. */
static uint8_t carry;

static uint8_t bcd(uint8_t a, uint8_t b)
{
    uint8_t low = (a & 15) + (b & 15) + carry, high = (a >> 4) + (b >> 4);

    if (low > 9) {
        low -= 10;
        ++high;
    }
    carry = 0;
    if (high > 9) {
        high -= 10;
        carry = 1;
    }
    return (uint8_t)(high << 4) | low;
}

void score_add(uint8_t high, uint8_t middle, uint8_t low)
{
    carry = 0;
    score[0] = bcd(score[0], low);
    score[1] = bcd(score[1], middle);
    score[2] = bcd(score[2], high);
    score[3] = bcd(score[3], 0);
}

/* A bonus that the panel shows. */
void bonus_add(uint8_t high, uint8_t middle)
{
    bonus[0] = 0;
    bonus[1] = middle;
    bonus[2] = high;
    bonus_new = 1;
    score_add(high, middle, 0);
}

static void overtake_pass(void)
{
    while (overtakes) {
        --overtakes;
        carry = 0;
        overtake_bonus = bcd(overtake_bonus, 2);
        if (overtake_bonus > 0x80)
            overtake_bonus = 0x80;
        bonus_add(0, overtake_bonus);
    }
}

void score_pass(void)
{
    uint8_t v = (uint8_t)(speed << 1) | (uint8_t)(speed >> 8);

    v = (v >> 2) + ((v >> 1) & 1);
    /* the original reads the hexadecimal digits as decimal ones */
    if ((v & 15) > 9)
        v += 6;
    score_add(0, 0, v);
    overtake_pass();
}

/* --- the chase -------------------------------------------------------------*/

void chase_begin(void)
{
    beacon = 1;
    beacon_frame = 0;
    wait = 2;
    sighted = 1;
    clock_part = CLOCK_PASSES;
    clock_left = CLOCK_START;
    show = SHOW_SIGHTING;
    show_new = 1;
    siren = 1;
}

static const uint8_t level_from[6] = { 1, 4, 7, 11, 14, 17 };

void smash(void)
{
    uint8_t i;

    debris_kind = (debris_kind + 1) & 3;
    debris = 9;
    if (caught)
        return;
    ++smashes;
    if (smashes >= SMASHES) {
        smashes = SMASHES;
        caught = CAUGHT_STOPPING;
        beacon = beacon ? 2 : 0;
        hand = 2;
        input_mask = IN_PAUSE | IN_QUIT;
        show = SHOW_PULL_OVER;
        show_new = 1;
        rate_set(&cars[0], 400);
        halt = HALT_PASSES;
        return;
    }
    if (smashes == SMASHES - 1)
        say(TEXT_LAST_ONE, 10);
    for (i = 0; i < 6 && smashes >= level_from[i]; ++i)
        ;
    smash_level = i;
}

/* The beacon goes on the roof in seven frames. */
static void beacon_pass(void)
{
    if (beacon != 1 || --wait)
        return;
    wait = 2;
    ++beacon_frame;
    if (beacon_frame < 4) {
        ++beacon_frame;
        if (beacon_frame == 2)
            wait = 3;
    }
    if (beacon_frame >= 7)
        beacon = 2;
}

/* --- the arrest ------------------------------------------------------------*/

static void caught_drive(void)
{
    car_t *t = &cars[0];
    uint16_t v, want = 350;
    uint8_t in, i;

    if (t->to_across != CAUGHT_ACROSS) {
        t->to_across = CAUGHT_ACROSS;
        t->slide = 1;
    }
    if (road_pos >= (0x105 << 5))
        in = IN_GAS | IN_RIGHT;
    else if (road_pos < (0xF5 << 5))
        in = IN_GAS | IN_LEFT;
    else
        in = IN_GAS;
    if (!(in & (IN_LEFT | IN_RIGHT)) && t->dist < 3 && !--halt) {
        speed = 0;
        t->part = 0;
        t->dist = 1;
        rate_set(t, 0);
        input = 0;
        smoke = 3;
        caught = CAUGHT_PARKING;
        return;
    }
    if (!halt)
        halt = 1;
    if (t->dist < 15) {
        for (i = 16 - (uint8_t)t->dist; i; --i)
            want -= 20;
    }
    if (speed >= want) {
        in &= (uint8_t)~IN_GAS;
        if (speed >= 50)
            in |= IN_BRAKE;
    }
    if ((speed >= 150) != gear)
        in |= IN_GEAR;
    input = in;
    v = t->rate;
    v = v > 75 ? v - 5 : 70;
    rate_set(t, v);
}

void caught_pass(void)
{
    uint8_t n;

    switch (caught) {
    case CAUGHT_STOPPING:
        caught_drive();
        break;
    case CAUGHT_PARKING:
        lean = 1;
        lean_left = 1;
        if (car_up >= 16) {
            caught = CAUGHT_WAIT;
            wait = 4;
        }
        break;
    case CAUGHT_WAIT:
        lean = 2;
        lean_left = 1;
        if (!--wait) {
            caught = CAUGHT_ARREST;
            show = SHOW_ARREST;
            show_new = 1;
            show_done = 0;
            siren = 0;
            tune = 1;
        }
        break;
    case CAUGHT_ARREST:
        if (!show_done)
            break;
        if (retries)
            score_add(0, (uint8_t)(stage << 4) & 0xF0, 0);
        else
            score_add((uint8_t)(stage << 4), 0, 0);
        /* 5000 for each second that is left */
        for (n = clock_left >> 4; n; --n)
            score_add(5, 0, 0);
        for (n = clock_left & 15; n; --n)
            score_add(0, 0x50, 0);
        caught = CAUGHT_SCORE;
        show = SHOW_SCORE;
        show_new = 1;
        show_done = 0;
        break;
    case CAUGHT_SCORE:
        if (show_done) {
            caught = CAUGHT_FADE;
            curtain = 1;
            wait = 8;
        }
        break;
    case CAUGHT_FADE:
        if (!--wait) {
            caught = CAUGHT_DONE;
            stage_end = END_CAUGHT;
        }
        break;
    }
}

/* --- the clock -------------------------------------------------------------*/

static void clock_tick(void)
{
    if (--clock_part)
        return;
    clock_part = CLOCK_PASSES;
    clock_left -= clock_left & 15 ? 1 : 7;
    if (clock_left == CLOCK_LOW)
        say(TEXT_TIME_LOW, 21);
}

static void game_over(void)
{
    clock_state = CLOCK_GONE;
    input_mask = IN_QUIT;
    show = SHOW_GAME_OVER;
    show_new = 1;
    show_done = 0;
    wait = 8;
}

void clock_pass(void)
{
    if (caught || stage_end)
        return;
    switch (clock_state) {
    case CLOCK_RUNS:
        if (clock_left) {
            clock_tick();
        } else {
            clock_state = CLOCK_COASTING;
            input_mask = IN_QUIT | IN_LEFT | IN_RIGHT;
            show = SHOW_TIME_UP;
            show_new = 1;
            show_done = 0;
        }
        break;
    case CLOCK_COASTING:
        if (clock_left) {               /* the sighting gave more time */
            clock_state = CLOCK_RUNS;
            input_mask = 0xFF;
        } else if (!speed) {
            clock_state = CLOCK_STOPPED;
            speech_next = SPEECH_TIMES_UP;
            siren = 0;
        }
        break;
    case CLOCK_STOPPED:
        if (!show_done)
            break;
        if (!credits) {
            game_over();
            break;
        }
        clock_state = CLOCK_ASKING;
        countdown = 21;
        count_part = 1;
        input_mask = IN_QUIT | IN_GEAR;
        show = SHOW_CONTINUE;
        show_new = 1;
        break;
    case CLOCK_ASKING:
        if ((input | input_tapped) & IN_GEAR) {
            --credits;
            clock_state = CLOCK_RUNS;
            clock_left = CLOCK_START;
            clock_part = CLOCK_PASSES;
            smash_level = 0;
            smashes = 0;
            turbos = 3;
            input_mask = 0xFF;
            ++retries;
            input_tapped = 0;
            show = SHOW_NONE;
            show_new = 1;
            siren = sighted;
            speech_next = SPEECH_NOISE;
            break;
        }
        if (!--count_part) {
            count_part = 6;
            --countdown;
            fx(countdown & 1 ? FX_BOW : FX_BIP, 1);
            if (!countdown)
                game_over();
        }
        break;
    case CLOCK_GONE:
        if (!show_done)
            break;
        curtain = curtain ? curtain : 1;
        if (!--wait)
            stage_end = END_OVER;
        break;
    }
}

/* --- the stage -------------------------------------------------------------*/

static void table(uint8_t *to, uint16_t dat, uint8_t n)
{
    ZXN_WRITE_MMU3(DAT_PAGE(DATA_COMMON, dat));
    memcpy(to, (const uint8_t *)(WIN_B + DAT_OFS(dat)), n);
}

static void windows(void)
{
    ZXN_WRITE_MMU2(DATA_STAGE);
    ZXN_WRITE_MMU3(PAGE_COMMON_TOP);
}

static uint8_t greeting;            /* the next speech at a start, 3 to 1 */

void *stage_begin(void)
{
    table(lane_place, DAT_TRAFFIC_LANE_POSITIONS, 4);
    table(lane_rate[0], DAT_TRAFFIC_SPEEDS_BEFORE_SIGHTING, 4);
    table(lane_rate[1], DAT_TRAFFIC_SPEEDS_AFTER_SIGHTING, 4);
    table(wobble_rows, DAT_TRAFFIC_WOBBLE, 40);
    table(wobble_start, DAT_TRAFFIC_WOBBLE_BY_SPEED, 10);
    table(horizon_rate, DAT_ROAD_HORIZON_RATES, 32);
    table(jump_steps, DAT_PLAYER_JUMP_TABLE, 20);
    table(jump_start, DAT_PLAYER_JUMP_PARAMETERS, 10);
    if (!(random_seed[0] | random_seed[1] | random_seed[2]))
        table(random_seed, 0x95F6 - COMMON_BASE, 3);
    windows();
    memcpy(delays, ORIG_STAGE(0x5D1A), 3);

    segments_read = 0;
    overtakes = 0;
    car_begin();
    memset(cars, 0, sizeof(cars));
    reader_begin();
    traffic_begin();
    speed = 0;
    jump_time = 0;
    backdrop_y = 0x54 << 8;

    sighted = 0;
    smashes = smash_level = 0;
    caught = CAUGHT_NO;
    clock_left = CLOCK_START;
    clock_part = CLOCK_PASSES;
    clock_state = CLOCK_RUNS;
    countdown = 0;
    input = input_tapped = 0;
    input_mask = 0xFF;
    bonus_new = 0;
    overtakes = 0;
    step_in_pass = 0;
    passes = 0;
    stage_end = END_NONE;
    say_block = 0;
    show = SHOW_NONE;
    show_new = 1;
    show_done = 0;
    fx_next = fx_priority = 0;
    siren = tune = 0;
    /* one of the first three speeches, in turn */
    if (!greeting)
        greeting = 3;
    speech_next = greeting--;
    return 0;
}

void *keys(void)
{
    car_input();
    return 0;
}

void *step(void)
{
    windows();
    car_input();
    if (!step_in_pass)
        segments_read = 0;
    car_step();
    traffic_step();
    helicopter_step();
    ++step_in_pass;
    return 0;
}

void *pass(void)
{
    windows();
    step_in_pass = 0;
    ++passes;
    clock_pass();
    if (input & IN_QUIT && !stage_end)
        stage_end = END_QUIT;
    caught_pass();
    fork_check();
    car_pass();
    traffic_pass();
    if (caught < CAUGHT_PARKING)
        car_scenery();
    if (passed_side && !in_tunnel)
        fx(FX_PASSING, 4);
    passed_side = 0;
    beacon_pass();
    if (caught < CAUGHT_PARKING)
        score_pass();
    return 0;
}
