/* The helicopter that shows the way at a fork. It comes in over the top left
 * corner, sinks, goes to the middle of the picture and hovers there, and leaves
 * to the left. The road takes it sideways with it. */
#include <stdint.h>

#include "game/game.h"
#include "game/rules.h"

#define FROM_X        (-24 << 5)
#define HOVER_X       (112 << 5)
#define GONE_X        (-56 << 5)
#define STEP_X        51            /* 8 pixels a pass */
#define FROM_Y        (133 * PASS_STEPS)    /* rows, in fifths */
#define HOVER_Y       (97 * PASS_STEPS)
#define SINK          2
#define BOB_STEPS     (4 * PASS_STEPS)  /* up, then as many down, a row a pass */

static int16_t road_was;
static uint16_t height;             /* without the bobbing */
static int8_t bob;                  /* fifths of a row */
static int8_t bob_way;
static uint8_t bob_left;

void helicopter_command(uint8_t c)
{
    if (c == 15) {
        if (helicopter)
            helicopter = HELI_LEAVES;
        return;
    }
    helicopter = HELI_HERE;
    heli_x = FROM_X;
    height = FROM_Y;
    heli_y = FROM_Y / PASS_STEPS;
    road_was = road_pos;
    bob = 0;
    bob_way = 1;
    bob_left = BOB_STEPS - PASS_STEPS;
    say(c == 17 ? TEXT_GO_LEFT : TEXT_GO_RIGHT, 15);
}

void helicopter_step(void)
{
    int16_t to;

    if (!helicopter)
        return;
    to = helicopter == HELI_HERE ? HOVER_X : GONE_X;
    heli_x += road_pos - road_was;
    road_was = road_pos;
    if (heli_x < to) {
        heli_x += STEP_X;
        if (heli_x > to)
            heli_x = to;
    } else {
        heli_x -= STEP_X;
        if (heli_x < to)
            heli_x = to;
    }
    if (helicopter == HELI_LEAVES && heli_x == to)
        helicopter = HELI_NONE;
    if (height > HOVER_Y)
        height -= SINK;
    bob += bob_way;
    if (!--bob_left) {
        bob_left = BOB_STEPS;
        bob_way = -bob_way;
    }
    heli_y = (uint8_t)((height + bob) / PASS_STEPS);
}
