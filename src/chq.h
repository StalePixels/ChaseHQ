/* Chase HQ Enhancer: what the engine and the front take from SPO/OGE, under
 * the names that they use, and the game's own part of the loads (src/chase). */
#ifndef CHQ_H
#define CHQ_H

#include "spooge.h"

#define L2_BANK         SPO_L2_BANK
#define PAGE_BOOT       SPO_PAGE_BOOT
#define PAGE_DISK       SPO_PAGE_DISK
#define PAGE_PICS       SPO_PAGE_PICS

/* The stages are all in one place, one at a time. */
#define DATA_STAGE      DATA_STAGE1
#define PICTURES_STAGE  65      /* to 68, for every stage */
#define PICTURES_TITLE  69      /* to 75 */

/* --- the keys of the disk --------------------------------------------------
 *
 * Each piece of the original disk has a key, and each byte in it is the
 * original's byte XOR the key. The pictures need no keys, because their masks
 * are made from the bytes as they are on the disk. The game takes the keys off
 * the rest of the data in RAM, after the load. */

/* The load_group of SPO/OGE, then the keys off the group's data. */
uint8_t data_load(uint8_t group);
#define load_group(group) data_load(group)

/* The pictures_again of SPO/OGE, for a group with the keys off its data. The
 * data does not change: the high score table is in the title's. */
uint8_t data_pictures(uint8_t group);

/* Bank ghud. XORs the data of the group in key_group with its keys: a second
 * call undoes the first one. It uses MMU2 and puts it back. */
extern uint8_t key_group;
void *data_key(void);

/* --- names -----------------------------------------------------------------
 *
 * The engine has an orig_read of its own (game/view.h). */
#define orig_read(at, to, n) engine_orig_read(at, to, n)

#endif
