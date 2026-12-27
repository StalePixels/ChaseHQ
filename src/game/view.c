/* Bank gview: a whole playfield. */
#include <stdint.h>
#include <arch/zxn.h>

#include "mem/mem.h"
#include "game/game.h"
#include "game/view.h"

/* The projection is in bank game. */
void *project(void)
{
    return sp_far16(project_run, SP_BANK16(BANK_GAME));
}

void *draw(void)
{
    sp_far16(closed_find, SP_BANK16(BANK_GAME));
    things_begin();
    player_place();
    scene_place();
    backdrop_place();
    things_end();
    road_draw();
    IO_123B = L2_OFF;
    return 0;
}
