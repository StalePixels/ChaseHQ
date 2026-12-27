/* The loads of the game, in main memory: those of SPO/OGE, and the keys of the
 * disk (chq.h). */
#include <stdint.h>

#include "mem/mem.h"
#include "chq.h"
#include "game/game.h"

uint8_t key_group;

uint8_t data_load(uint8_t group)
{
    uint8_t r = (load_group)(group);        /* in brackets: SPO/OGE's, not the macro of chq.h */

    if (r == SPO_OK) {
        key_group = group;
        sp_far16(data_key, SP_BANK16(BANK_GHUD));
    }
    return r;
}

uint8_t data_pictures(uint8_t group)
{
    uint8_t r;

    key_group = group;
    sp_far16(data_key, SP_BANK16(BANK_GHUD));
    r = (uint8_t)(uint16_t)sp_far8_ptr(pictures_again, (void *)(uint16_t)group, PAGE_DISK);
    sp_far16(data_key, SP_BANK16(BANK_GHUD));
    return r;
}
