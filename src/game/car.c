/* The player's car: gears, speed, steering, jumps, crashes. */
#include <stdint.h>
#include <arch/zxn.h>

#include "front/front.h"
#include "game/game.h"
#include "game/rules.h"
#include "game/view.h"

/* Speeds, in parts of a segment a pass. */
#define SPEED_MAX     511
#define LOW_GEAR      230
#define HIGH_GEAR     360
#define LOW_TURBO     470
#define HIGH_WEAK     220           /* below this the high gear pulls weakly */
#define HIGH_TURBO    695
#define ONE_WHEEL     120
#define BOTH_WHEELS   110
#define SLOWING       10
#define BRAKING       20

#define TURBO_PASSES  60
#define GEAR_PASSES   3
#define IDLE_PASSES   100

/* Steering counts in fifths of the original's units, because it runs in steps. */
#define STEER_MAX     (36 * PASS_STEPS)

#define POS_MIN       (0x48 << 5)
#define POS_MAX       (0x1D8 << 5)
#define WALL_MIN      (0xD1 << 5)   /* in a tunnel */
#define WALL_MAX      (0x195 << 5)
static int16_t pos_min, pos_max;
#define PARK_POS      (0x126 << 5)

uint16_t crash_limit;
int16_t steer;
static uint8_t left_force, right_force;
static uint16_t speed_step;
static uint8_t speed_over;
static int16_t drift;               /* what the bend did in this pass, 1/32 pixels */
static uint8_t gear_wait, idle, hill_wait;
static uint8_t gear_held, turbo_held;
static uint16_t slide;              /* pixels a pass, 8.8 */
static uint8_t slide_way;
static uint8_t jump_at;
static uint8_t scrolling;           /* the backdrop's rate, 1/256 pixels a step */
static uint8_t scroll_part;

/* How far a bend throws the car outwards in one segment, in 1/32 pixels for
 * each unit of the bend, by speed / 64. The original counts whole ticks and
 * loses some of them at speed; this is what is left on average. */
static const uint8_t outwards[8] = { 224, 224, 230, 240, 246, 234, 218, 186 };

void car_begin(void)
{
    speed = 0;
    speed_step = 0;
    speed_over = 0;
    gear = 0;
    turbos = 3;
    turbo_time = off_road = lean = lean_left = 0;
    jump_rows = 0;
    jump_time = skid = smoke = crashed = crash_burst = bounce = car_up = 0;
    beacon = hand = 0;
    pos_min = POS_MIN;
    pos_max = POS_MAX;
    left_force = right_force = 0;
    steer = drift = 0;
    gear_wait = 0;
    hill_wait = 0;
    idle = IDLE_PASSES;
    backdrop_x = 0;
    backdrop_y = 0x54 << 8;
    pitch = 0;
}

/* What the player holds, by the controls of the front's menu. */
void car_input(void)
{
    uint8_t in = controls_read();

    input_tapped |= in & (uint8_t)~input_raw;
    input_raw = in;
    if (caught == CAUGHT_NO)
        input = in & input_mask;
}

/* What the bend of this segment does to the car in one part of it, in 1/32
 * pixels, 8.8. */
static int16_t push_by;

static void push_find(void)
{
    int8_t c = ring_curve[ring_at];
    uint8_t k;

    if (fork_started && fork_right)
        c = -c;
    k = (uint8_t)(c < 0 ? -c : c) >> 1;
    push_by = 0;
    if (!k)
        return;
    push_by = outwards[speed >> 6];
    if (k > 1)
        push_by += k == 2 ? push_by : push_by << 1;
    if (c < 0)
        push_by = -push_by;
}

/* Moves the road under the car by n parts of a segment, 1 to 256. */
static void roll(uint16_t n)
{
    int16_t d;

    if (push_by) {
        /* push_by is under 704, and n under 257 */
        d = mulhi(push_by << 5, n << 3);
        drift += d;
        if (!crashed)
            road_pos += d;
    }
    if (incline)
        backdrop_y += (int16_t)incline * (int16_t)n;
}

/* Which way and how fast the backdrop goes past: the original steps it by
 * four or more pixels every few passes, from a table by bend and speed. */
static uint8_t rate_at = 0xFF;          /* what rate is for */
static uint16_t rate;

static void backdrop_step(void)
{
    int8_t c = ring_curve[ring_at];
    uint8_t i, by;
    uint16_t sum;

    if (!c || !speed)
        return;
    if (fork_seen && fork_right && fork_started)
        c = -c;
    i = (uint8_t)((c < 0 ? -c : c) << 2) + (uint8_t)((speed >> 7) << 1);
    if (i != rate_at) {
        /* 4 * 256 / PASS_STEPS for each pass in the count */
        rate_at = i;
        by = horizon_rate[i];
        rate = (uint16_t)(205 * horizon_rate[i + 1]) / (by ? by : 1);
    }
    sum = rate + scroll_part;
    scroll_part = (uint8_t)sum;
    by = (uint8_t)(sum >> 8);
    if (c > 0) {
        backdrop_x += by;
        if (backdrop_x >= 80)
            backdrop_x -= 80;
    } else {
        if (backdrop_x < by)
            backdrop_x += 80;
        backdrop_x -= by;
    }
}

static uint8_t less(uint8_t a, uint8_t b)
{
    return a > b ? a - b : 0;
}

static void steering(void)
{
    uint8_t cap, turn;

    if (jump_time)
        goto move;
    if (!crashed && input & IN_RIGHT) {
        right_force += 4;
        if (right_force > STEER_MAX)
            right_force = STEER_MAX;
        left_force = less(left_force, right_force / PASS_STEPS);
    } else if (!crashed && input & IN_LEFT) {
        left_force += 4;
        if (left_force > STEER_MAX)
            left_force = STEER_MAX;
        right_force = less(right_force, left_force / PASS_STEPS);
    } else {
        left_force = less(left_force, 9);
        right_force = less(right_force, 9);
    }
    /* no more than 3/16 of the speed */
    if (speed < 192) {
        cap = (uint8_t)speed >> 3;
        cap = (uint8_t)((cap + (cap >> 1)) * PASS_STEPS);
        if (left_force > cap)
            left_force = cap;
        if (right_force > cap)
            right_force = cap;
    }
move:
    steer = (int16_t)left_force - right_force;
    if (crashed)
        return;
    /* half of it a pass, in 1/32 pixels, is 16 / 25 of a fifth unit a step */
    road_pos += (steer * 41) >> 6;
    turn = (uint8_t)(steer < 0 ? -steer : steer);
    lean = turn < 12 * PASS_STEPS ? 0 : turn < 24 * PASS_STEPS ? 1 : 2;
    lean_left = lean && steer > 0;
}

void car_step(void)
{
    uint16_t n = speed_step, first;
    int16_t s;

    if (step_in_pass < speed_over)
        ++n;
    push_find();
    while (n) {
        first = 256 - road_frac;
        if (n < first) {
            roll(n);
            road_frac += (uint8_t)n;
            break;
        }
        roll(first);
        n -= first;
        road_frac = 0;
        segment();
        push_find();
    }
    backdrop_step();
    steering();
    if (crashed) {
        s = (int16_t)(slide / 40);          /* to 1/32 pixels, a fifth of it */
        if (slide_way == 0)
            road_pos += s;
        else if (slide_way == 1)
            road_pos -= s;
    }
    if (road_pos < pos_min)
        road_pos = pos_min;
    if (road_pos > pos_max)
        road_pos = pos_max;
    if (caught == CAUGHT_PARKING) {
        if (step_in_pass && car_up < 16)
            ++car_up;
        road_pos += 77;
        if (road_pos > PARK_POS)
            road_pos = PARK_POS;
    }
}

/* The next speed, by the original's rules. */
static void pull(void)
{
    int16_t by, v = (int16_t)speed, want;

    if (off_road && v >= (off_road == 1 ? ONE_WHEEL : BOTH_WHEELS)) {
        by = -(((v >> 5) & 15) | 1);
    } else {
        if (gear) {
            want = v < HIGH_WEAK ? (turbo_time ? LOW_TURBO : 0) : (turbo_time ? HIGH_TURBO : HIGH_GEAR);
        } else {
            want = turbo_time ? LOW_TURBO : LOW_GEAR;
        }
        if (!want)
            by = ((v >> 4) | 1) & 31;
        else if (v < want)
            by = (((want - v) >> 4) & 63) | 1;
        else
            by = -((((v - want) >> 4) & 31) | 1);
    }
    if (!crashed && input & IN_BRAKE)
        by = -BRAKING;
    else if (crashed || !(input & IN_GAS))
        by = -SLOWING;
    v += by;
    if (v < 0)
        v = 0;
    if (hill_wait) {
        --hill_wait;
    } else if (pitch && v) {
        v += pitch == 3 ? -1 : 1;
        hill_wait = 3;
    }
    if (v > SPEED_MAX)
        v = SPEED_MAX;
    speed = (uint16_t)v;
}

/* The road falls away: does the car leave it? */
void crest(int8_t before, int8_t now)
{
    uint8_t up, i;

    if (before >= 0 || now < 0 || jump_time)
        return;
    up = (uint8_t)-before;
    if (up < 2)
        return;
    up -= 2;
    i = 3 - (uint8_t)(speed >> 7);
    if (up <= i)
        return;
    i = (uint8_t)((up - i - 1) << 1);
    jump_at = jump_start[i];
    jump_time = jump_start[i + 1];
}

static void jump_pass(void)
{
    const uint8_t *p;

    if (!jump_time) {
        jump_rows = 0;
        return;
    }
    if (!--jump_time) {
        smoke = 3;
        fx(FX_LANDING, 3);
    }
    off_road = 0;
    p = &jump_steps[jump_at];
    jump_at += 2;
    pitch = p[0];
    jump_rows += (int8_t)p[1];
    if (!jump_time)
        jump_rows = 0;
}

void car_crash(uint8_t way, uint16_t limit)
{
    uint16_t v;

    if (crashed)
        return;
    crashed = 1;
    slide_way = way;
    crash_side = way + 1;
    crash_burst = 5;
    v = (speed >> 4) + 16;
    slide = (v < 24 ? 24 : v) << 8;
    crash_limit = limit < speed ? limit : speed;
}

static void crash_pass(void)
{
    uint16_t by;

    if (!crashed) {
        crash_burst = 0;
        return;
    }
    lean = 1;
    if (speed >= crash_limit) {
        by = (speed >> 2) | 3;
        if (speed > by) {
            speed -= by;
            lean = 2;
        } else {
            crashed = 0;
        }
    } else {
        crashed = 0;
    }
    slide -= slide >> 4;
    lean_left = slide_way & 1;
    if (crash_burst)
        --crash_burst;
}

void car_pass(void)
{
    int16_t moved;

    jump_pass();
    if (turbo_time && !--turbo_time)
        --turbos;
    if (smoke)
        --smoke;

    /* the gear lever: one change for each press, and not too soon */
    if ((input & IN_GEAR || (input_tapped & IN_GEAR & input_mask && caught == CAUGHT_NO)) && !gear_wait && !gear_held) {
        gear ^= 1;
        if (gear)
            smoke = 4;
        gear_wait = GEAR_PASSES;
    } else if (gear_wait) {
        --gear_wait;
    }
    gear_held = caught == CAUGHT_NO && input & IN_GEAR;
    if ((input | (input_tapped & input_mask)) & IN_TURBO && caught == CAUGHT_NO) {
        if (!turbo_held && !turbo_time && turbos) {
            turbo_time = TURBO_PASSES;
            say(TEXT_TURBO, 2);
        }
        turbo_held = 1;
    } else {
        turbo_held = 0;
    }
    input_tapped = 0;

    if (speed < ONE_WHEEL && caught == CAUGHT_NO && !--idle) {
        idle = IDLE_PASSES;
        say(TEXT_MOVE_ON, 10);
    }
    pull();
    crash_pass();

    /* the tyres slide when the wheel pulls hard against where the car goes */
    skid = 0;
    if (crashed) {
        skid = 1;
    } else if (!jump_time && (steer >= 17 * PASS_STEPS || steer <= -17 * PASS_STEPS)) {
        moved = drift + (int16_t)((steer << 4) / PASS_STEPS);
        if ((moved < 0) != (steer < 0))
            skid = 1;
    }
    drift = 0;
    if (skid | smoke)
        fx(FX_SQUEAL, 5);
    bounce = off_road == 1 && passes & 2 ? 3 : 0;

    speed_step = speed / PASS_STEPS;
    speed_over = (uint8_t)(speed - speed_step * PASS_STEPS);
}

/* A roadside object of the original: two limits for a hit, and the speed that
 * is left after it. */
static const uint8_t *object(uint8_t side, uint8_t id)
{
    uint16_t table = *(const uint16_t *)ORIG_STAGE(side ? 0x5D00 : 0x5CFA);

    return ORIG_STAGE(table + (uint8_t)(id * 7));
}

void car_scenery(void)
{
    int16_t left = proj_left[1], right = proj_right[1];
    const uint8_t *o;
    uint8_t id, side_off = 0, next = (ring_at + 1) & RING_MASK;

    if (fork_seen && !fork_depth) {
        /* between the two roads there is only the pole of the other one */
        if (left >= 0x6A && left < 0x100)
            side_off = left < 0x85 ? 1 : 2;
        else if (right >= 0 && right < 0x8E)
            side_off = right >= 0x7C ? 1 : 2;
        off_road = side_off;
        o = object(fork_right, 3);
        if (!fork_right) {
            left = proj_gore_l;
            if (left >= 0 && left < o[0] && left >= o[1]) {
                fx(FX_CRASH, 3);
                car_crash(0, 140);
            }
        } else {
            right = proj_gore_r;
            if (right >= o[0] && right < o[1]) {
                fx(FX_CRASH, 3);
                car_crash(1, 140);
            }
        }
        return;
    }
    if (left >= 0x6A && left < 0x100) {
        side_off = left < 0x85 ? 1 : 2;
    } else {
        if (left < 0x40 || left > 0xFF)
            passed_side &= 1;
        if (right < 0 || right >= 0xBE)
            passed_side &= 2;
        else if (right < 0x8E)
            side_off = right >= 0x7C ? 1 : 2;
    }
    if (!jump_time)
        off_road = side_off;

    pos_min = POS_MIN;
    pos_max = POS_MAX;
    id = ring_lanes[ring_at];
    if (off_road && (id & (LANE_SPECIAL | LANE_THREE)) == LANE_SPECIAL) {
        if (id & LANE_HALF1) {
            /* the front of the tunnel */
            car_crash((uint8_t)(road_pos >> 13) & 1, 20);
        } else {
            pos_min = WALL_MIN;
            pos_max = WALL_MAX;
            fx(FX_WALL, 4);
        }
        return;
    }

    id = ring_right[ring_at];
    if (speed > 255)
        id |= ring_right[next];
    if (id) {
        o = object(0, id);
        if (right >= 0 && right < o[0] && right >= o[1]) {
            fx(FX_CRASH, 3);
            car_crash(0, o[2]);
            return;
        }
    }
    id = ring_left[ring_at];
    if (speed > 255)
        id |= ring_left[next];
    if (id) {
        o = object(1, id);
        if (left >= o[0] && left < o[1]) {
            fx(FX_CRASH, 3);
            car_crash(1, o[2]);
        }
    }
}
