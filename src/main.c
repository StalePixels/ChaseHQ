/* Chase HQ Enhancer: start-up. The program runs with interrupts off until the
 * engine starts. */
#include <stdint.h>
#include <arch/zxn.h>
#include <intrinsic.h>

#include "mem/mem.h"
#include "chq.h"
#include "game/game.h"

int main(void)
{
    intrinsic_di();
    ZXN_NEXTREG(REG_TURBO_MODE, 0x03);      /* 28 MHz */
    sp_far8(boot_run, PAGE_BOOT);
    game_run();
    return 0;
}
