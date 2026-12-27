/* Inside bank game. */
#ifndef RULES_H
#define RULES_H

#include <stdint.h>

/* reader.c: the map. */
void reader_begin(void);
void segment(void);                 /* moves the road on by one */
void fork_check(void);              /* once a pass */
extern int8_t incline;              /* rows that the horizon moves in this one */
extern uint8_t passed_side;         /* bit 0: an object went by on the right,
                                       bit 1: on the left */

/* helicopter.c */
void helicopter_command(uint8_t c); /* the map's: 15, 17 or 18 */
void helicopter_step(void);

/* car.c: the player's car. */
void car_begin(void);
void car_input(void);               /* each step */
void car_step(void);
void car_pass(void);
void car_scenery(void);             /* off the road, or into something */
void car_crash(uint8_t way, uint16_t limit);
void crest(int8_t before, int8_t now);
extern uint16_t crash_limit;
extern int16_t steer;               /* left less right, 1/5 units */
extern uint8_t repark;

/* traffic.c: what else is on the road. */
void traffic_begin(void);
void traffic_step(void);
void traffic_pass(void);
void traffic_segment(void);
extern uint8_t target_slow;         /* the target's rate once it is caught */

/* rules.c: the clock, the score, the target's end. */
void rules_begin(void);
void clock_pass(void);
void caught_step(void);
void caught_pass(void);
void score_add(uint8_t high, uint8_t middle, uint8_t low);
void bonus_add(uint8_t high, uint8_t middle);
void smash(void);
void chase_begin(void);
void score_pass(void);

/* The original's text: addresses of its radio blocks. */
#define TEXT_GO_LEFT    0x9887      /* the pilot */
#define TEXT_GO_RIGHT   0x9891
#define TEXT_WRONG_WAY  0x98AE
#define TEXT_SMASH      0x98B4
#define TEXT_MOVE_ON    0x98D6
#define TEXT_TIME_LOW   0x98DA
#define TEXT_CRASH      0x98E2
#define TEXT_TURBO      0x98F5
#define TEXT_LAST_ONE   0x9904
#define TEXT_LETS_GO    0x991F

/* Small tables of the original, copied when a stage begins. */
extern uint8_t lane_place[4];       /* across, for lanes 1 to 4 */
extern uint8_t lane_rate[2][4];     /* before and after the sighting */
extern uint8_t wobble_rows[40];
extern uint8_t wobble_start[10];    /* first entry and how many, by speed */
extern uint8_t horizon_rate[32];
extern uint8_t jump_steps[20];      /* pitch and rows */
extern uint8_t jump_start[10];
extern uint8_t delays[3];           /* traffic, lane change, approach */

#endif
