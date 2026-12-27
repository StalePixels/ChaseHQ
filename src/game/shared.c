/* What the banks of the engine share, in main memory (game.h). */
#include "game/game.h"
#include "game/view.h"

uint8_t ring_at;
int8_t ring_curve[RING];
int8_t ring_slope[RING];
uint8_t ring_lanes[RING];
uint8_t ring_right[RING];
uint8_t ring_left[RING];
uint8_t ring_hazard[RING];
uint8_t road_frac;
int16_t road_pos;
uint8_t tunnel_near;
uint8_t in_tunnel;
uint8_t tunnel_end;
int16_t tunnel_left;
int16_t tunnel_right;
uint8_t tunnel_low;
uint8_t tunnel_high;
uint8_t tunnel_fresh;
uint8_t back_solid;
uint8_t fork_seen;
uint8_t fork_depth;
uint8_t fork_started;
uint8_t fork_right;
int16_t fork_gap;
uint8_t fork_half;
int16_t proj_y[DEPTHS + 1];
int16_t proj_clip[DEPTHS + 1];
uint16_t proj_s[DEPTHS + 1];
int16_t proj_x[DEPTHS + 1];
int16_t proj_w[DEPTHS + 1];
int16_t proj_left[DEPTHS + 1];
int16_t proj_right[DEPTHS + 1];
int16_t proj_gore_l;
int16_t proj_gore_r;
car_t cars[CARS];
speck_t specks[RING];
uint8_t specks_out;
uint16_t speed;
uint8_t gear;
uint8_t turbos;
uint8_t turbo_time;
uint8_t off_road;
uint8_t lean;
uint8_t lean_left;
uint8_t pitch;
int8_t jump_rows;
uint8_t jump_time;
uint8_t skid;
uint8_t smoke;
uint8_t crashed;
uint8_t crash_burst;
uint8_t crash_side;
uint8_t bounce;
uint8_t car_up;
uint8_t beacon;
uint8_t beacon_frame;
uint8_t hand;
uint8_t stage;
uint8_t input;
uint8_t input_raw;
uint8_t input_mask;
uint8_t input_tapped;
uint8_t sighted;
uint8_t smashes;
uint8_t smash_level;
uint8_t debris;
uint8_t debris_kind;
uint8_t caught;
uint8_t clock_left;
uint8_t clock_part;
uint8_t clock_state;
uint8_t countdown;
uint8_t credits;
uint8_t retries;
uint8_t score[4];
uint8_t bonus[3];
uint8_t bonus_new;
uint8_t overtakes;
uint8_t overtake_bonus;
uint8_t arrow;
uint8_t arrow_branch;
uint8_t no_traffic;
uint8_t helicopter;
int16_t heli_x;
uint8_t heli_y;
uint8_t segments_read;
uint8_t on_dirt;
uint8_t backdrop_x;
int16_t backdrop_y;
uint8_t step_in_pass;
uint8_t passes;
uint8_t stage_end;
uint16_t say_block;
uint8_t say_priority;
uint8_t say_running;
uint8_t show;
uint8_t show_new;
uint8_t show_done;
uint8_t curtain;
uint8_t fx_next;
uint8_t fx_priority;
uint8_t speech_next;
uint8_t siren;
uint8_t tune;
uint8_t view_step;

int16_t proj_x2[DEPTHS + 1];

uint16_t recip[129];
uint8_t row_room[5 * 256 + 255];
uint8_t *row_table;
uint8_t edge_in[ROAD_ROWS];
uint8_t need_room[SPRITES * NEED_BYTES];
uint8_t send_room[(SPRITES + 1) * SEND_BYTES];

/* The original's random numbers, from its own three bytes: stage_begin copies
 * them here. */
uint8_t random_seed[3];

uint8_t random(void)
{
    uint8_t a;

    random_seed[0] -= 0x8D;
    random_seed[1] += 3;
    a = random_seed[0] + random_seed[1];
    a = (uint8_t)(a >> 1) | (uint8_t)(a << 7);
    random_seed[2] = (uint8_t)(random_seed[2] >> 1) | (uint8_t)(random_seed[2] << 7);
    random_seed[2] += a;
    return random_seed[2];
}

void rate_set(car_t *c, uint16_t rate)
{
    c->rate = rate;
    c->rate_step = rate / PASS_STEPS;
    c->rate_over = (uint8_t)(rate - c->rate_step * PASS_STEPS);
}

void say(uint16_t block, uint8_t priority)
{
    if (priority <= say_running || (say_block && priority <= say_priority))
        return;
    say_block = block;
    say_priority = priority;
}

void fx(uint8_t n, uint8_t priority)
{
    if (fx_priority && priority > fx_priority)
        return;
    fx_next = n;
    fx_priority = priority;
}

int16_t gore_right[DEPTHS + 1];
int16_t closed_left[DEPTHS + 1], closed_right[DEPTHS + 1];
int16_t road_left[DEPTHS + 1], road_middle[DEPTHS + 1];
uint8_t kinds[DEPTHS];

/* The product of the two low bytes is left out: the result can be 1 less. */
int16_t mulhi(int16_t a, uint16_t b) __naked __preserves_regs(iyl,iyh) __z88dk_callee
{
    (void)a;
    (void)b;
__asm
    pop af
    pop hl                      ; hl = a
    pop bc                      ; bc = b
    push af
    ld a,h
    ld d,l
    ld e,b
    mul d,e
    push de
    ld d,a
    ld e,c
    mul d,e
    pop hl
    add hl,de
    ld l,h
    ld h,0
    rl h
    ld d,a
    ld e,b
    mul d,e
    add hl,de
    or a,a
    ret p
    sbc hl,bc                   ; a was negative: take b off
    ret
__endasm;
}
/*
int16_t mulhi(int16_t a, uint16_t b)
{
    return (int16_t)(((int32_t)a * b) >> 16);
}
*/
