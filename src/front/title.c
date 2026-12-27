/* Bank front: the title. Letters fly in by the original's scripts and make the
 * name of the game, then the music plays. From here the player chooses the
 * controls and starts a game.
 *
 * A letter is hardware sprites. The original stores each size of a letter four
 * times, two pixels further right each time. Those are the same picture moved,
 * so a sprite takes the first one and moves, and its patterns change only when
 * its size does. */
#include <stdint.h>
#include <string.h>
#include <arch/zxn.h>
#include <z80.h>

#include "front/inside.h"

/* The title's data at its own address less 0x8000. */
#define AT(a)         ((const uint8_t *)((a) - 0x8000U))
#define IMAGES_MOVED  28            /* before it, and from 31 on, in fours */
#define SPEEDS        0xD272U

#define TEXT_RIGHTS   0xCC50U
#define TEXT_START    0xCC88U
#define TEXT_OPTIONS  0xCC9DU
#define TEXT_MENU     0xFC29U
#define TEXT_KEYS     0xFC9BU
#define TEXT_KEYS_2   0xFCC9U
#define KEY_NAMES     0xFF95U
#define KEYS_SINCLAIR 0xFFE5U
#define KEYS_CURSOR   0xFFEAU
#define KEYS_NOW      0xFFF7U       /* gear, gas, brake, left, right, quit,
                                       pause, turbo */

#define TUNE_TITLE    0
#define DRUM_STEPS    180           /* of drums after the music */

static const uint16_t scenes[5] = { 0xCCB7U, 0xCD4FU, 0xCF10U, 0xCFCDU, 0xD16CU };

/* --- the letters -----------------------------------------------------------*/

#define LETTERS_N     9
#define TILES_EACH    6             /* 48 x 32 pixels */
#define NO_IMAGE      0xFF

typedef struct {
    uint8_t doing;                  /* the script's command, 0 for the next */
    uint8_t count;
    uint8_t by_x, by_y;
    uint16_t at;                    /* in the script */
    uint8_t image;
    uint8_t x, y;                   /* y goes up from row 175 */
    uint8_t loaded;                 /* the picture in its patterns */
    uint8_t w, h;                   /* of that picture */
} letter_t;

static letter_t letters[LETTERS_N];

static void windows(void)
{
    ZXN_WRITE_MMU2(DATA_TITLE);
    ZXN_WRITE_MMU3(DATA_TITLE + 1);
}

/* 16 bytes to the pattern port, or as many of them as there are, then clear
 * ones. */
static void pattern_row(const uint8_t *from, uint8_t n) __naked __z88dk_callee __preserves_regs(iyl,iyh)
{
    (void)from;
    (void)n;
__asm
    pop de
    pop hl
    dec sp
    pop af                      ; a = n
    push de
    ld e,a
    or a,a
    jr z,pattern_row_rest
    ld b,a
    ld c,0x5B
pattern_row_byte:
    outi
    jp nz,pattern_row_byte
pattern_row_rest:
    ld a,16
    sub a,e
    ret z
    ld b,a
    ld a,0xE3
pattern_row_clear:
    out (0x5B),a
    djnz pattern_row_clear
    ret
__endasm;
}

/*
static void pattern_row(const uint8_t *from, uint8_t n)
{
    uint8_t i;

    for (i = 0; i < n; ++i)
        IO_SPRITE_PATTERN = *from++;
    for (; i < 16; ++i)
        IO_SPRITE_PATTERN = PIC_TRANSPARENT;
}
*/

/* Puts a picture into the patterns of letter n. */
static void letter_load(uint8_t n, uint8_t image)
{
    letter_t *l = &letters[n];
    shape_t s;
    uint8_t tx, ty, y, w;
    const uint8_t *p;

    l->loaded = image;
    shape_get(PIC_TITLE_IMAGE0 + image, &s);
    l->w = s.w;
    l->h = s.h;
    ZXN_WRITE_MMU2(s.page);
    for (ty = 0; ty < s.h; ty += 16) {
        for (tx = 0; tx < s.w; tx += 16) {
            IO_SPRITE_SLOT = n * TILES_EACH + (tx >> 4) + (ty ? 3 : 0);
            w = s.w - tx;
            if (w > 16)
                w = 16;
            p = (const uint8_t *)(WIN_A + s.off + (uint16_t)ty * s.w + tx);
            for (y = 0; y < 16; ++y, p += s.w)
                pattern_row(p, ty + y < s.h ? w : 0);
        }
    }
}

static void sprite_put(uint8_t slot, int16_t x, int16_t y, uint8_t pattern, uint8_t on)
{
    x += 32;
    y += 32;
    IO_SPRITE_SLOT = slot;
    IO_SPRITE_ATTRIBUTE = (uint8_t)x;
    IO_SPRITE_ATTRIBUTE = (uint8_t)y;
    IO_SPRITE_ATTRIBUTE = (uint8_t)(x >> 8) & 1;
    IO_SPRITE_ATTRIBUTE = on ? 0x80 | pattern : 0;
}

static void letter_put(uint8_t n)
{
    letter_t *l = &letters[n];
    uint8_t shift = (l->x >> 1) & 3, image = l->image, slot = n * TILES_EACH, tx, ty, on;
    int16_t x = l->x & 0xF8, y = 175 - (int16_t)l->y;

    image += shift;
    x += shift << 1;
    if (image < IMAGES_MOVED) {
        image &= 0xFC;
    } else if (image >= IMAGES_MOVED + 3) {
        /* 31 to 34 and so on */
        shift = (image + 1) & 3;
        image -= shift;
        x = (l->x & 0xF8) + (shift << 1);
    } else {
        x = l->x & 0xF8;
    }
    if (image != l->loaded)
        letter_load(n, image);
    for (ty = 0; ty < 2; ++ty) {
        for (tx = 0; tx < 3; ++tx) {
            on = (tx << 4) < l->w && (ty << 4) < l->h && y > PLAYFIELD_Y - 16 - (ty << 4);
            sprite_put(slot + tx + (ty ? 3 : 0), x + (tx << 4), y + (ty << 4), slot + tx + (ty ? 3 : 0), on);
        }
    }
}

/* --- the scripts -----------------------------------------------------------*/

static uint8_t speed_of(uint8_t n)
{
    return *AT(SPEEDS + n) >> 2;
}

/* A step of a move. The speeds of the curved ones come from a table. */
static void letter_move(letter_t *l)
{
    switch (l->doing) {
    case 0xC9:
        l->x += l->by_x;
        l->y += l->by_y;
        break;
    case 0xCA:
        l->x += l->by_x;
        l->y -= speed_of(l->by_y);
        ++l->by_y;
        break;
    case 0xCB:
        l->x += l->by_x;
        l->y += speed_of(l->by_y);
        --l->by_y;
        break;
    case 0xCC:
        l->y += l->by_y;
        l->x -= speed_of(l->by_x);
        --l->by_x;
        break;
    case 0xCD:
        l->y += l->by_y;
        l->x += speed_of(l->by_x);
        ++l->by_x;
        break;
    case 0xCE:
        l->y += l->by_y;
        l->x += speed_of(l->by_x);
        --l->by_x;
        break;
    case 0xCF:
        break;
    default:
        return;                     /* it stands for good */
    }
    if (!--l->count)
        l->doing = 0;
}

/* Reads the script up to a command that takes time. Returns 0 at its end. */
static uint8_t letter_next(letter_t *l)
{
    const uint8_t *p = AT(l->at);
    uint8_t c, n;

    for (;;) {
        c = *p++;
        if (c < 0x80) {
            /* two bits and a sign for each way, in steps of two */
            n = (c & 3) << 1;
            l->x += c & 4 ? -n : n;
            n = ((c >> 3) & 3) << 1;
            l->y += c & 0x20 ? -n : n;
            continue;
        }
        if (c == 0xC8) {
            l->image = *p++;
            continue;
        }
        if (c == 0xD0) {
            l->x = *p++;
            l->y = *p++;
            continue;
        }
        break;
    }
    if (c == 0xD2)
        return 0;
    l->doing = c;
    switch (c) {
    case 0xC9:
        l->by_x = *p++;
        l->by_y = *p++;
        l->count = *p++;
        break;
    case 0xCA:
    case 0xCB:
        l->by_y = *p++;
        l->count = *p++;
        l->by_x = *p++;
        break;
    case 0xCC:
    case 0xCD:
    case 0xCE:
        l->by_x = *p++;
        l->count = *p++;
        l->by_y = *p++;
        break;
    case 0xCF:
        l->count = *p++;
        break;
    }
    l->at = (uint16_t)p + 0x8000U;
    return 1;
}

/* A fiftieth of a second of all of them. */
static uint8_t letters_step(void)
{
    letter_t *l = letters;
    uint8_t i;

    windows();
    for (i = LETTERS_N; i; --i, ++l) {
        if (!l->doing && !letter_next(l))
            return 0;
        letter_move(l);
    }
    return 1;
}

static void letters_put(void)
{
    uint8_t i;

    for (i = 0; i < LETTERS_N; ++i)
        letter_put(i);
}

static void scene_begin(void)
{
    const uint8_t *p;
    letter_t *l = letters;
    uint8_t i;

    scene_bits = (scene_bits << 1) & 0x1F;
    if (!scene_bits)
        scene_bits = 1;
    for (i = 0; !(scene_bits >> i & 1); ++i)
        ;
    windows();
    p = AT(scenes[i]);
    memset(letters, 0, sizeof(letters));
    for (i = LETTERS_N; i; --i, ++l, p += 5) {
        l->x = p[0];
        l->y = p[1];
        l->image = p[2];
        l->at = *(const uint16_t *)(p + 3);
        l->loaded = NO_IMAGE;
    }
}

/* --- keys ------------------------------------------------------------------*/

static uint8_t enter_held(void)
{
    return ~z80_inp(0xBFFE) & 1;
}

static uint8_t keys_held(void)
{
    return ~z80_inp(0x00FE) & 0x1F;
}

static void keys_up_wait(void)
{
    while (keys_held())
        step_wait();
}

/* --- the choice of controls ------------------------------------------------*/

static void music_loop(void)
{
    if (!front_music)
        music_play(TUNE_TITLE);
}

/* The key that is held, as the original's code, or 0xFF for none or more than
 * one half row. */
static uint8_t key_scan(void)
{
    uint8_t row, k, n, code = 0xFF;

    for (row = 0; row < 8; ++row) {
        k = ~z80_inp(((uint16_t)(uint8_t)~(1 << row) << 8) | 0xFE) & 0x1F;
        if (!k)
            continue;
        if (code != 0xFF)
            return 0xFF;
        for (n = 0; !(k & 1); ++n)
            k >>= 1;
        code = (uint8_t)((4 - n) << 3) | (7 - row);
    }
    return code;
}

static uint8_t *keys_now(void)
{
    windows();
    return (uint8_t *)(KEYS_NOW - 0x8000U);
}

/* A new text comes up whole: the playfield is hidden until it is there. */
static void clear(void)
{
    playfield_show(0);
    playfield_clear(screen);
}

/* The eight keys, one after the other, with their names. */
static void keys_define(void)
{
    uint8_t i, k, code, x = 176, y;
    uint8_t *keys;
    uint16_t name;

    clear();
    text_all(TEXT_KEYS);
    text_all(TEXT_KEYS_2);
    playfield_show(1);
    for (i = 0; i < CONTROL_KEYS; ++i) {
        while (keys_held()) {
            step_wait();
            music_loop();
        }
        for (;;) {
            step_wait();
            music_loop();
            code = key_scan();
            if (code == 0xFF)
                continue;
            keys = keys_now();
            for (k = 0; k < i && keys[k] != code; ++k)
                ;
            if (k == i)
                break;
        }
        keys[i] = code;
        y = 112 + (i << 3) + (i > 4 ? 8 : 0);
        name = KEY_NAMES + (uint8_t)(((code & 7) * 5 + (code >> 3)) << 1);
        char_put(x, y, orig(name), 0, 7);
        char_put(x + 8, y, orig(name + 1), 0, 7);
    }
    for (i = 0; i < 20; ++i) {
        step_wait();
        music_loop();
    }
}

static void keys_copy(uint16_t from)
{
    memcpy(keys_now(), AT(from), 5);
}

static void menu_show(void)
{
    uint8_t k, *keys;

    for (;;) {
        clear();
        text_all(TEXT_MENU);
        playfield_show(1);
        keys_up_wait();
        do {
            step_wait();
            music_loop();
            k = ~z80_inp(0xF7FE) & 0x1F;
        } while (!k);
        if (k & 0x10 && !(k & 0x0F)) {
            keys_define();
            continue;
        }
        break;
    }
    if (k & 1)
        keys_copy(KEYS_SINCLAIR);
    else if (k & 2)
        keys_copy(KEYS_CURSOR);
    controls_joystick = (k & 7) == 4;
    keys = keys_now();
    memcpy(controls, keys + 5, 3);
    memcpy(controls + 3, keys, 5);
    controls_chosen = 1;
    clear();
    while (keys_held()) {
        step_wait();
        music_loop();
    }
}

/* --- the title -------------------------------------------------------------*/

/* One scene and the music after it. Returns TITLE_*, or 0xFF for another one. */
static uint8_t title_scene(void)
{
    uint8_t n;

    clear();
    text_all(TEXT_RIGHTS);
    scene_begin();
    playfield_show(1);
    step_wait();
    do {
        letters_put();
        n = letters_step();
        step_wait();
    } while (n);
    letters_put();
    /* two texts of the list, on their own */
    text_one(TEXT_OPTIONS);
    if (controls_chosen)
        text_one(TEXT_START);

    music_play(TUNE_TITLE);
    n = DRUM_STEPS;
    for (;;) {
        step_wait();
        if (enter_held()) {
            sprites_hide();
            menu_show();
            return 0xFF;
        }
        if (controls_chosen && controls_read() & IN_GEAR)
            return TITLE_START;
        if (front_music == MUSIC_NONE)
            drums_play(0);
        if (front_music == MUSIC_DRUMS && !--n)
            return TITLE_ENDED;
    }
}

void *title_show(void)
{
    uint8_t end;

    data_page = DATA_TITLE;
    data_base = 0xC000U;
    screen_begin();
    files_map();
    load_palette(SET_TITLE, RPC_SELECT_LAYER_2_PALETTE_0);
    load_palette(SET_TITLE, RPC_SELECT_SPRITES_PALETTE_0);
    panel_score();
    sprites_hide();
    sprites_show();
    sound_open();
    if (front_arg == TITLE_MENU)
        menu_show();
    do
        end = title_scene();
    while (end == 0xFF);
    if (end == TITLE_START) {
        front_music = MUSIC_NONE;
        sound_close();
        sound_open();
        speech_next = SPEECH_NOISE;
        steps_wait(45);
    }
    sound_close();
    playfield_show(0);
    sprites_hide();
    screen_end();
    return (void *)(uint16_t)end;
}
