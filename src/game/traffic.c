/* The target, the traffic, and the obstacles in the road. */
#include <stdint.h>
#include <string.h>
#include <arch/zxn.h>

#include "game/game.h"
#include "game/rules.h"

#define TARGET_START  868           /* segments ahead */
#define TARGET_ACROSS 71
#define TARGET_CRUISE 60
#define TARGET_CHASE  230           /* once it has seen the player */
#define TARGET_NEARER 30

#define GONE          23            /* traffic this far ahead is let go */
#define IN_VIEW       20

uint8_t target_slow;
static uint8_t lane_wait, approach_wait, approach, sliding;
static int16_t spawn_wait;

void traffic_begin(void)
{
    car_t *t = &cars[0];

    memset(cars, 0, sizeof(cars));
    t->used = 1;
    t->kind = KIND_TARGET;
    t->dist = TARGET_START;
    t->across = t->to_across = TARGET_ACROSS;
    t->lane = t->to_lane = 2;
    t->slide = 2;
    t->width = 44;
    t->model = MODEL_TARGET;
    rate_set(t, TARGET_CRUISE);
    lane_wait = approach_wait = 20;
    approach = sliding = 0;
    spawn_wait = 20;
    debris = 0;
    debris_kind = 0;
}

/* The lanes that the road has where something is, 1 to 4. */
static uint8_t lane_low, lane_high;

static void lanes_find(uint8_t dist)
{
    uint8_t b = ring_lanes[(ring_at + dist + 2) & RING_MASK];

    lane_low = 1;
    lane_high = 4;
    if (!b || (b & 0xC1) == 0xC1)
        return;
    if ((b & 0xC1) == 0x41) {
        lane_high = 3;
    } else if (b & LANE_THREE) {
        if (b & 2)
            lane_low = 2;
        else
            lane_high = 3;
    } else if (b & 2) {
        lane_low = 3;
    } else {
        lane_high = 2;
    }
}

/* Each time the road moves on by a segment. */
void traffic_segment(void)
{
    car_t *c = cars;
    uint8_t i;

    for (i = CARS; i; --i, ++c) {
        if (!c->used)
            continue;
        if (c->kind == KIND_TARGET) {
            /* the player never gets past it */
            if (c->dist > 1) {
                --c->dist;
            } else {
                c->dist = 1;
                c->part = 255;
            }
        } else if (!--c->dist) {
            c->used = 0;
            if (c->kind == KIND_TRAFFIC)
                ++overtakes;
        }
    }
}

void traffic_step(void)
{
    car_t *c = cars;
    uint16_t n;
    uint8_t i, near;

    for (i = CARS; i; --i, ++c) {
        if (!c->used)
            continue;
        n = c->rate_step;
        if (step_in_pass < c->rate_over)
            ++n;
        if (n) {
            c->dist += n >> 8;
            if (c->part < (uint8_t)n)
                ++c->dist;
            c->part -= (uint8_t)n;
        }
        if (c->dist == 1) {
            near = 255 - road_frac;
            if (c->part > near) {
                if (c->kind == KIND_TARGET) {
                    c->part = near;
                } else {
                    c->used = 0;
                    if (c->kind == KIND_TRAFFIC)
                        ++overtakes;
                }
            }
        } else if (c->dist >= GONE && c->kind != KIND_TARGET) {
            c->used = 0;
        }
        if (c->across != c->to_across) {
            if (c->across < c->to_across) {
                n = c->to_across - c->across;
                c->across += n < c->slide ? (uint8_t)n : c->slide;
            } else {
                n = c->across - c->to_across;
                c->across -= n < c->slide ? (uint8_t)n : c->slide;
            }
            if (c->across == c->to_across && c->kind == KIND_TRAFFIC)
                c->lane = c->to_lane;
        }
    }
}

/* Does the player's car touch it? The result goes in hit: 4, 3 or 5 for the
 * left, the middle and the right, and 1, 0 or 2 when it is right in front. */
static void touched(car_t *c)
{
    uint8_t e = 4, x;

    if (c->hit || !c->seen || c->x < 0 || c->x > 255)
        return;
    if (c->dist >= (c->kind == KIND_TARGET ? 2 : 3))
        return;
    if (c->dist == 1) {
        if (road_frac & 0x80)
            e = 1;
    } else if (!(road_frac & 0x80)) {
        return;
    }
    x = (uint8_t)c->x & 0xF8;
    if (x >= 0x90 || (uint16_t)x + c->width < 0x70)
        return;
    if (x >= 0x68)
        e = x < 0x78 ? e - 1 : e + 1;
    c->hit = e;
}

/* --- the target ------------------------------------------------------------*/

static void target_hit(car_t *c)
{
    uint8_t code = c->hit, points = 0;

    c->hit = 0xFC;                      /* it feels nothing for four passes */
    car_crash(code < 3 ? code : code - 3, turbo_time ? 230 : 200);
    crash_limit += 40;
    if (code == 1) {
        smash();
        points = 4;
    }
    smash();
    points += stage;
    if (retries)
        bonus_add(0, (uint8_t)(points << 4));
    else
        bonus_add(points, 0);
    approach = 5;
    say(TEXT_SMASH, 5);
    fx(FX_CRASH_CAR, 1);
}

static void target_pass(car_t *t)
{
    const car_t *c;
    uint8_t i, a, b, move = 0;
    uint16_t rate;
    int16_t pos;

    if (caught)
        return;
    if (t->dist >= IN_VIEW)
        return;
    if (!sighted)
        chase_begin();
    if (t->hit) {
        if (t->hit < 0x80) {
            target_hit(t);
            return;
        }
        if (++t->hit)
            return;
    }

    /* something in its way? */
    for (i = 1, c = &cars[1]; i < CARS; ++i, ++c) {
        if (c->used && c->kind == KIND_TRAFFIC && c->lane == t->to_lane &&
            c->dist + 2 >= t->dist && c->dist <= t->dist + 2)
            move = 1;
    }
    if (!move && !sliding && t->dist < 7) {
        if (!--lane_wait) {
            lane_wait = delays[1] + (random() & 31);
            if (!lane_wait)
                lane_wait = 1;
        }
        /* the lanes that the player is in or between */
        pos = (road_pos >> 5) - 164;
        a = b = 4;
        if (pos >= 0) {
            b = 3;
            if (pos >= 70) {
                b = 2;
                a = 3;
                if (pos >= 140) {
                    b = 1;
                    a = 2;
                    if (pos >= 210)
                        a = 1;
                }
            }
        }
        if (t->to_lane == a || t->to_lane == b)
            move = 1;
    }
    if (move) {
        if (random() & 0x80)
            --t->to_lane;
        else
            ++t->to_lane;
        if (!t->to_lane)
            t->to_lane = 2;
        else if (t->to_lane >= 5)
            t->to_lane -= 2;
    }
    lanes_find((uint8_t)t->dist);
    if (t->to_lane < lane_low)
        t->to_lane += 2;
    if (t->to_lane > lane_high)
        t->to_lane -= 2;
    t->to_across = lane_place[t->to_lane - 1];
    sliding = t->across != t->to_across;

    rate = TARGET_CHASE;
    if (!approach && !--approach_wait) {
        approach_wait = delays[2] + (random() & 15);
        approach = 10;
    }
    if (approach) {
        if (--approach && t->dist < 13)
            rate += (13 - (uint8_t)t->dist) * TARGET_NEARER;
    }
    if (t->dist < 6)
        rate += TARGET_NEARER;
    rate_set(t, rate);
}

/* --- traffic ---------------------------------------------------------------*/

static car_t *free_car(uint8_t first)
{
    uint8_t i;
    car_t *c = &cars[first];

    for (i = first; i < CARS; ++i, ++c) {
        if (!c->used)
            return c;
    }
    return 0;
}

static void spawn(void)
{
    car_t *c;
    uint8_t i, n = 0, lane;

    if (caught || no_traffic || !segments_read)
        return;
    spawn_wait -= segments_read;
    if (spawn_wait >= 0)
        return;
    spawn_wait = delays[0] + (random() & 15);
    if (sighted)
        spawn_wait += 25;
    for (i = 1; i < CARS; ++i) {
        if (cars[i].used && cars[i].kind == KIND_TRAFFIC)
            ++n;
    }
    c = free_car(1);
    if (!c || n >= 3)
        return;
    memset(c, 0, sizeof(car_t));
    c->used = 1;
    c->kind = KIND_TRAFFIC;
    c->dist = 21;
    c->width = 40;
    c->slide = 1;
    lanes_find(20);
    lane = lane_low + (random() & 3);
    if (lane > lane_high)
        lane = lane_high;
    c->lane = c->to_lane = lane;
    c->across = c->to_across = lane_place[lane - 1];
    rate_set(c, lane_rate[sighted][lane - 1]);
    n = (random() >> 1) & 3;
    if (sighted && n == 3)
        n = 2;                          /* it looks like the target */
    c->model = MODEL_TRAFFIC + n;
}

static void drive(car_t *c)
{
    uint8_t code;

    if (caught || no_traffic)
        rate_set(c, 0x1FF);
    lanes_find((uint8_t)c->dist);
    if (c->lane < lane_low)
        c->to_lane = lane_low;
    if (c->lane > lane_high)
        c->to_lane = lane_high;
    c->to_across = lane_place[c->to_lane - 1];
    if (!c->hit)
        return;
    code = c->hit;
    c->hit = 0;
    if (crashed)
        return;
    c->used = 0;
    overtake_bonus = 0;
    car_crash(code < 3 ? code : code - 3, 150);
    say(TEXT_CRASH, 3);
    fx(FX_CRASH_CAR, 2);
}

/* --- obstacles -------------------------------------------------------------*/

static void obstacle(uint8_t across, uint8_t dist, uint8_t heavy)
{
    car_t *c = free_car(0);

    if (!c)
        return;
    memset(c, 0, sizeof(car_t));
    c->used = 1;
    c->kind = KIND_WHOLE;
    c->dist = dist;
    c->across = c->to_across = across;
    c->width = *ORIG_STAGE(*(const uint16_t *)ORIG_STAGE(0x5CF6) + heavy);
    c->model = heavy ? MODEL_HEAVY : MODEL_LIGHT;
}

static void obstacles(void)
{
    uint8_t i, n, heavy = 0, dist;

    if (!segments_read)
        return;
    dist = 20 - segments_read;
    i = (ring_at + dist) & RING_MASK;
    n = ring_hazard[i];
    if (!n)
        return;
    if (n > 3) {
        n -= 3;
        heavy = 3;
    }
    if (n == 1) {
        obstacle(50, dist, heavy);
    } else if (n == 2) {
        obstacle(220, dist, heavy);
    } else {
        ring_hazard[(i + 2) & RING_MASK] = 0;
        ring_hazard[(i + 4) & RING_MASK] = 0;
        obstacle(heavy ? 80 : 70, dist, heavy);
        obstacle(heavy ? 160 : 180, dist, heavy);
    }
}

static void tumble(car_t *c)
{
    uint8_t i;
    uint16_t v;

    if (c->kind == KIND_AT_REST)
        return;
    if (c->kind == KIND_WHOLE) {
        if (!c->hit)
            return;
        i = (uint8_t)((speed >> 7) + (speed >> 8)) << 1;
        if (i > 8)
            i = 8;
        c->wobble_at = wobble_start[i];
        c->wobble_left = wobble_start[i + 1];
        v = speed << 1;
        rate_set(c, v >= 0x200 ? 350 : v);
        ++c->dist;
        fx(FX_OBSTACLE, 3);
        c->kind = KIND_HIT;
    }
    c->wobble = wobble_rows[c->wobble_at++];
    rate_set(c, c->rate - (c->rate >> 5));
    c->upside_down ^= 1;
    if (!--c->wobble_left) {
        rate_set(c, 0);
        c->wobble = 0;
        c->upside_down = 1;
        c->kind = KIND_AT_REST;
    }
}

/* --- stones and dust on a dirt track ---------------------------------------*/

static void specks_pass(void)
{
    speck_t *k;

    on_dirt = (ring_lanes[ring_at] & 0xE1) == 0xC1;
    if (!on_dirt || !segments_read)
        return;
    k = &specks[(ring_at + DEPTHS - 2) & RING_MASK];
    k->model = random() & 0x80 ? MODEL_DUST : MODEL_STONE;
    k->across = random();
    specks_out = 1;
}

void traffic_pass(void)
{
    uint8_t i;
    car_t *c = cars;

    spawn();
    obstacles();
    specks_pass();
    for (i = CARS; i; --i, ++c) {
        if (!c->used)
            continue;
        if (c->kind != KIND_TARGET || c->dist < 256)
            touched(c);
        if (c->kind == KIND_TARGET)
            target_pass(c);
        else if (c->kind == KIND_TRAFFIC)
            drive(c);
        else
            tumble(c);
    }
    if (debris)
        --debris;
}
