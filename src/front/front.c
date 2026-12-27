/* The front in main memory: the calls of front.h, the frame interrupt while a
 * front screen runs, and the controls. */
#include <stdint.h>
#include <string.h>
#include <arch/zxn.h>
#include <intrinsic.h>
#include <z80.h>

#include "irq/irq.h"
#include "mem/mem.h"
#include "front/inside.h"

#define SPRITES       128
#define STEPS_60HZ    213           /* fiftieths in a frame at 60 Hz, 1/256 */

/* The pointer that sp_irq_isr calls. */
extern sp_irq_handler_t sp_irq_handler;

volatile uint8_t front_frames;
volatile uint8_t front_steps;
volatile uint8_t front_music;
volatile uint8_t front_sound;
uint8_t front_arg;
uint8_t scene_bits;

uint8_t controls_joystick;
uint8_t controls[CONTROL_KEYS];
uint8_t controls_chosen;

static uint8_t step_part;
static sp_irq_handler_t handler_before;

/* --- the frame interrupt ---------------------------------------------------*/

static void front_frame(void)
{
    uint8_t a, b, step = 1;

    ++front_frames;
    if (frame_lines < 300) {
        step_part += STEPS_60HZ;
        step = step_part < STEPS_60HZ;
    }
    front_steps += step;
    if (!front_sound)
        return;
    if (step && front_music) {
        a = ZXN_READ_MMU2();
        b = ZXN_READ_MMU3();
        ZXN_WRITE_MMU2(DATA_TITLE);
        ZXN_WRITE_MMU3(DATA_TITLE + 1);
        if (!(front_music == MUSIC_TUNE ? sp_far16(tune_frame, SP_BANK16(BANK_GHUD))
                                        : sp_far16(drums_frame, SP_BANK16(BANK_FRONT))))
            front_music = MUSIC_NONE;
        ZXN_WRITE_MMU2(a);
        ZXN_WRITE_MMU3(b);
    }
    sound_frame();
}

/* --- the screen ------------------------------------------------------------*/

uint16_t video_line(void)
{
    uint8_t high, low;

    do {
        high = ZXN_READ_REG(REG_ACTIVE_VIDEO_LINE_H);
        low = ZXN_READ_REG(REG_ACTIVE_VIDEO_LINE_L);
    } while (high != ZXN_READ_REG(REG_ACTIVE_VIDEO_LINE_H));
    return ((uint16_t)(high & 1) << 8) | low;
}

void files_map(void)
{
    intrinsic_di();
    ZXN_WRITE_MMU2(PAGE_SYSTEM);
    ZXN_WRITE_MMU3(PAGE_SYSTEM + 1);
}

void playfield_show(uint8_t on)
{
    ZXN_NEXTREG(REG_CLIP_WINDOW_CONTROL, 0x01);
    ZXN_NEXTREG(REG_CLIP_WINDOW_LAYER_2, 0);
    ZXN_NEXTREG(REG_CLIP_WINDOW_LAYER_2, 255);
    ZXN_NEXTREG(REG_CLIP_WINDOW_LAYER_2, 0);
    ZXN_NEXTREGA(REG_CLIP_WINDOW_LAYER_2, on ? 191 : PLAYFIELD_Y - 1);
}

void playfield_clear(uint8_t page)
{
    uint8_t i;

    for (i = 2; i < 6; ++i) {
        ZXN_WRITE_MMU2(page + i);
        memset((void *)WIN_A, 0, 0x2000);
    }
}

void sprites_hide(void)
{
    uint8_t i;

    IO_SPRITE_SLOT = 0;
    for (i = SPRITES; i; --i) {
        IO_SPRITE_ATTRIBUTE = 0;
        IO_SPRITE_ATTRIBUTE = 0;
        IO_SPRITE_ATTRIBUTE = 0;
        IO_SPRITE_ATTRIBUTE = 0;
    }
}

void cells_clear(void)
{
    ZXN_WRITE_MMU3(PAGE_MAP);
    memset((void *)MAP, 0, 32 * COLUMNS * 2);
}

const uint8_t light_own[LIGHTS] = LIGHTS_FROM;
const uint8_t light_engine[LIGHTS] = COL_LIGHTS;

void colour_copy(uint8_t from, uint8_t select, uint8_t to)
{
    uint8_t high, low;

    ZXN_NEXTREG(REG_PALETTE_CONTROL, RPC_SELECT_LAYER_2_PALETTE_0);
    ZXN_NEXTREGA(REG_PALETTE_INDEX, from);
    high = ZXN_READ_REG(REG_PALETTE_VALUE_8);
    low = ZXN_READ_REG(REG_PALETTE_VALUE_16);
    ZXN_NEXTREGA(REG_PALETTE_CONTROL, select);
    ZXN_NEXTREGA(REG_PALETTE_INDEX, to);
    ZXN_NEXTREGA(REG_PALETTE_VALUE_16, high);
    ZXN_NEXTREGA(REG_PALETTE_VALUE_16, low & 1);
    ZXN_NEXTREG(REG_PALETTE_CONTROL, RPC_SELECT_LAYER_2_PALETTE_0);
}

void lights_rest(void)
{
    uint8_t i;

    for (i = 0; i < LIGHTS; ++i)
        colour_copy(light_own[i], RPC_SELECT_LAYER_2_PALETTE_0, light_engine[i]);
}

void panel_score(void)
{
    uint8_t i, d, any = 0;
    uint8_t *cell;

    ZXN_WRITE_MMU3(PAGE_MAP);
    cell = CELL(COL_OF(48), ROW_OF(9));
    for (i = 0; i < 8; ++i) {
        d = score[3 - (i >> 1)];
        d = i & 1 ? d & 15 : d >> 4;
        any |= d | (uint8_t)(i == 7);
        cell[0] = any ? T_LED + (d << 1) : T_BLANK;
        cell[1] = A_BLUE;
        cell[COLUMNS * 2] = any ? T_LED + 1 + (d << 1) : T_BLANK;
        cell[COLUMNS * 2 + 1] = A_BLUE;
        cell += 2;
    }
}

/* --- in and out ------------------------------------------------------------*/

static void quiet(void)
{
    intrinsic_di();
    front_sound = 0;
    front_music = MUSIC_NONE;
    sound_quiet();
    /* the copper moves the palette index */
    ZXN_NEXTREG(REG_COPPER_CONTROL_H, 0);
}

static void front_begin(void)
{
    uint8_t i;

    quiet();
    handler_before = sp_irq_handler;
    sp_irq_handler = front_frame;
    /* the panel's colours, before it shows */
    files_map();
    load_palette(SET_COMMON, RPC_SELECT_LAYER_2_PALETTE_0);
    lights_rest();
    for (i = 0; i < 3; ++i)
        colour_copy(LED_BASE + i, RPC_SELECT_TILEMAP_PALETTE_0, A_BLUE + 1 + i);
}

static void front_end(void)
{
    quiet();
    playfield_show(0);
    sprites_hide();
    cells_clear();
    files_map();
    sp_irq_handler = handler_before;
}

/* Loads what the screens need besides the common data, and sets the bank's
 * variables for them. GROUP_COMMON loads nothing. */
static void screens_load(uint8_t group)
{
    quiet();
    playfield_show(0);
    sprites_hide();
    cells_clear();
    panel_score();
    sp_far16(hud_words_clear, SP_BANK16(BANK_GHUD));
    files_map();
    sp_far16(screens_reset, SP_BANK16(BANK_FRONT));
    if (group == GROUP_TITLE)
        data_pictures(GROUP_TITLE);
    else if (group != GROUP_COMMON)
        load_group(group);
}

static uint8_t show_screen(sp_far16_fn_t fn, uint8_t arg)
{
    front_arg = arg;
    return (uint8_t)(uint16_t)sp_far16(fn, SP_BANK16(BANK_FRONT));
}

void title_run(void)
{
    uint8_t what = TITLE_ENDED;

    front_begin();
    for (;;) {
        screens_load(GROUP_TITLE);
        if (show_screen(title_show, what) == TITLE_START)
            break;
        what = drive(DRIVE_ATTRACT);
        if (what == TITLE_START)
            break;
    }
    front_end();
}

void briefing_run(uint8_t n)
{
    front_begin();
    screens_load(GROUP_STAGE1 + n - 1);
    show_screen(briefing_show, n);
    front_end();
}

/* The score goes into the table when it is one of the best. */
static void scores_run(uint8_t *points, uint8_t n)
{
    if (points != score)
        memcpy(score, points, sizeof(score));
    show_screen(scores_show, n);
}

void gameover_run(uint8_t *points)
{
    front_begin();
    drive(DRIVE_ESCAPE);
    screens_load(GROUP_COMMON);
    scores_run(points, stage);
    front_end();
}

void ending_run(uint8_t *points)
{
    front_begin();
    screens_load(GROUP_ENDING);
    if (points != score)
        memcpy(score, points, sizeof(score));
    show_screen(ending_show, 0);
    memcpy(points, score, sizeof(score));
    scores_run(points, 6);
    front_end();
}

/* --- the controls ----------------------------------------------------------*/

/* A key's code has its half row in bits 0 to 2, 7 for CAPS SHIFT's, and its
 * place in the others, 4 for bit 0. */
uint8_t controls_read(void)
{
    uint8_t in = 0, i, k, n = CONTROL_KEYS;

    if (controls_joystick)
        n = 3;                      /* quit, pause and turbo */
    for (i = 0; i < n; ++i) {
        k = controls[i];
        k = z80_inp(((uint16_t)(uint8_t)~(0x80 >> (k & 7)) << 8) | 0xFE) & (0x10 >> (k >> 3));
        in <<= 1;
        if (!k)
            in |= 1;
    }
    if (controls_joystick) {
        k = z80_inp(0x1F);
        /* with no joystick there, the port reads as if everything were held */
        if ((k & 0x0F) == 0x0F)
            k = 0;
        in = (uint8_t)(in << 5) | (k & 0x1F);
        /* the other buttons of a Mega Drive pad */
        if (k & 0x60)
            in |= IN_TURBO;
        if (k & 0x80)
            in |= IN_PAUSE;
    }
    if ((in & (IN_LEFT | IN_RIGHT)) == (IN_LEFT | IN_RIGHT))
        in &= (uint8_t)~(IN_LEFT | IN_RIGHT);
    if ((in & (IN_GAS | IN_BRAKE)) == (IN_GAS | IN_BRAKE))
        in &= (uint8_t)~(IN_GAS | IN_BRAKE);
    return in;
}

uint8_t glyph_of(uint8_t c)
{
    c &= 0x7F;
    if (c >= 'A' && c <= 'Z')
        return (uint8_t)(c - 'A') + 15;
    if (c >= '0' && c <= '9')
        return (uint8_t)(c - '0') + 5;
    switch (c) {
    case '!': return 0;
    case '(': return 1;
    case ')': return 2;
    case ',': return 3;
    case '.': return 4;
    }
    return 0xFF;
}
