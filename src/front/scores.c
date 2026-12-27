/* Bank front: the table of the best scores, and the player's initials.
 *
 * The table is the original's, in the title's data: ten rows of 33 bytes, each
 * with its rank, score, stage, play and name at fixed columns. A new score goes
 * into its place, and the rows come down through a window until that one shows.
 *
 * All rows are drawn once, off the screen, and each frame copies the part of
 * them that is in the window. */
#include <stdint.h>
#include <string.h>
#include <arch/zxn.h>

#include "dma/dma.h"
#include "front/inside.h"

#define ROWS          10
#define TEXT_TOP      0xC3AFU       /* the first of the original's strings */
#define TABLE         ((uint8_t *)(SCORE_ROWS - 0x8000U))
#define ROW(n)        (TABLE + (uint16_t)(n) * SCORE_STRIDE)
/* in a row */
#define AT_SCORE      5
#define AT_STAGE      17
#define AT_PLAY       25
#define AT_NAME       28
#define ROW_CHARS     31

#define WINDOW_Y      128           /* seven character rows */
#define WINDOW_H      56
#define PITCH         16
#define FIRST_Y       (-32)         /* of row 0 at the start */
#define TRAVEL        160
#define PAGE_ROWS     PICTURES_TITLE    /* five: 160 rows of 256 pixels */
#define SHEET_ROWS    (ROWS * PITCH)

#define TUNE_NAME     3
#define TUNE_DONE     2

#define NAME_X        112           /* the three letters, 16 apart */
#define NAME_Y        96
#define LETTERS       3
#define PROMPT_X      56            /* the clock: it goes along this line, */
#define PROMPT_Y      88
#define PROMPT_CHARS  20
#define HEAD_X        80            /*   then the next letter of the title */
#define HEAD_Y        64
#define HEAD_CHARS    13
#define CLOCK_STEPS   12

#define YELLOW        6
#define RED           2
#define WHITE         7

static uint8_t place;               /* the new row */
static int16_t slid;                /* pixels that the rows have come down */
static uint8_t head_n, prompt_n, gap_left;
static uint8_t name[LETTERS];
static uint8_t name_n;

static void windows(void)
{
    ZXN_WRITE_MMU2(DATA_TITLE);
    ZXN_WRITE_MMU3(DATA_TITLE + 1);
}

/* --- the table -------------------------------------------------------------*/

/* `score` as the table has it, with spaces for leading zeros. */
static void score_text(uint8_t *to)
{
    uint8_t i, d, any = 0;

    for (i = 0; i < 8; ++i) {
        d = score[3 - (i >> 1)];
        d = i & 1 ? d & 15 : d >> 4;
        any |= d;
        to[i] = any ? '0' + d : ' ';
    }
}

/* Finds the place of the score and makes room for it. Returns 0 when it is not
 * one of the best. */
static uint8_t row_make(void)
{
    uint8_t text[8], i, n;
    uint8_t *row;

    score_text(text);
    windows();
    for (place = 0; place < ROWS; ++place) {
        /* a score as high as this one goes under it */
        if (memcmp(text, ROW(place) + AT_SCORE, 8) >= 0)
            break;
    }
    if (place == ROWS)
        return 0;
    for (n = ROWS - 1; n > place; --n)
        memcpy(ROW(n) + AT_SCORE, ROW(n - 1) + AT_SCORE, ROW_CHARS - AT_SCORE);
    row = ROW(place);
    memcpy(row + AT_SCORE, text, 8);
    i = front_arg;
    if (i > 5) {
        row[AT_STAGE] = 'A';
        row[AT_STAGE + 1] = 'L';
        row[AT_STAGE + 2] = 'L';
    } else {
        row[AT_STAGE] = ' ';
        row[AT_STAGE + 1] = '0' + i;
        row[AT_STAGE + 2] = ' ';
    }
    row[AT_PLAY] = '1' + retries;
    row[AT_NAME] = '.';
    row[AT_NAME + 1] = '.';
    row[AT_NAME + 2] = '.' | 0x80;
    return 1;
}

/* A row of the table on the sheet. The sheet has Layer 2's layout, so the text
 * goes there by a change of `screen`. */
static void row_draw(uint8_t n, uint8_t blank)
{
    uint8_t text[ROW_CHARS], i, kept = screen;

    windows();
    memcpy(text, ROW(n), ROW_CHARS);
    screen = PAGE_ROWS;
    box_fill(0, n * PITCH, 255, 8, 0);
    if (!blank) {
        for (i = 0; i < ROW_CHARS; ++i)
            char_put((uint8_t)(i << 3), n * PITCH, text[i], 0, WHITE);
    }
    screen = kept;
}

/* The rows of the sheet that are in the window. */
static void window_put(void)
{
    uint8_t y;
    int16_t from = WINDOW_Y - FIRST_Y - slid;

    for (y = WINDOW_Y; y < WINDOW_Y + WINDOW_H; ++y, ++from) {
        ZXN_WRITE_MMU3(screen + (y >> 5));
        if (from < 0 || from >= SHEET_ROWS) {
            sp_dma_fill((void *)(WIN_B | ((uint16_t)(y & 31) << 8)), 256, 0);
            continue;
        }
        ZXN_WRITE_MMU2(PAGE_ROWS + ((uint8_t)from >> 5));
        sp_dma_copy((const void *)(WIN_A | ((uint16_t)((uint8_t)from & 31) << 8)), (void *)(WIN_B | ((uint16_t)(y & 31) << 8)), 256);
    }
}

/* --- the clock -------------------------------------------------------------*/

/* A character of one of the first two strings, or black in its place. */
static void head_put(uint8_t n, uint8_t on)
{
    box_fill(HEAD_X + (uint8_t)(n << 3), HEAD_Y, 8, 16, 0);
    if (on)
        char_put(HEAD_X + (uint8_t)(n << 3), HEAD_Y, orig(TEXT_TOP + 3 + n), 1, RED);
}

static void prompt_put(uint8_t n, uint8_t on)
{
    if (n >= PROMPT_CHARS - 1)
        return;
    box_fill(PROMPT_X + (uint8_t)(n << 3), PROMPT_Y, 8, 8, 0);
    if (on)
        char_put(PROMPT_X + (uint8_t)(n << 3), PROMPT_Y, orig(TEXT_TOP + 19 + n), 0, YELLOW);
}

/* A gap goes along the line under the title, and each time it gets to the end
 * the next letter of the title flashes. Returns 0 when no letter is left. */
static uint8_t clock_step(uint8_t flash)
{
    if (!--gap_left) {
        gap_left = CLOCK_STEPS;
        prompt_put(prompt_n, 1);
        if (++prompt_n == PROMPT_CHARS) {
            prompt_n = 0;
            head_put(head_n, 1);
            if (++head_n == HEAD_CHARS)
                return 0;
        }
        prompt_put(prompt_n, 0);
    }
    if (!(flash & 3))
        head_put(head_n, (flash >> 2) & 1);
    return 1;
}

/* --- the initials ----------------------------------------------------------*/

static void letter_put(uint8_t n, uint8_t on)
{
    uint8_t c = name[n];

    box_fill(NAME_X + (uint8_t)(n << 4), NAME_Y, 8, 16, 0);
    if (on)
        char_put(NAME_X + (uint8_t)(n << 4), NAME_Y, c == '@' ? '.' : c, 1, RED);
}

/* Puts letter n into the table. */
static void letter_keep(uint8_t n)
{
    uint8_t c = name[n] == '@' ? '.' : name[n];

    windows();
    ROW(place)[AT_NAME + n] = n == LETTERS - 1 ? c | 0x80 : c;
    row_draw(place, 0);
}

/* Each fourth step. Returns 0 when the last letter is chosen. */
static uint8_t letter_choose(uint8_t *held)
{
    uint8_t in = controls_read(), c = name[name_n];

    if (in & IN_GEAR) {
        if (*held)
            return 1;
        *held = 1;
        letter_keep(name_n);
        letter_put(name_n, 1);
        if (name_n == LETTERS - 1)
            return 0;
        ++name_n;
        return 1;
    }
    *held = 0;
    if (in & IN_RIGHT)
        c = c == 'Z' ? '@' : c + 1;
    else if (in & IN_LEFT)
        c = c == '@' ? 'Z' : c - 1;
    name[name_n] = c;
    return 1;
}

/* --- the screen ------------------------------------------------------------*/

void *scores_show(void)
{
    uint8_t i, n, held = 1, going = 1, blink = 0;
    int16_t travel;

    if (!row_make())
        return 0;
    data_page = DATA_TITLE;
    data_base = 0xC000U;
    screen_begin();
    files_map();
    load_palette(SET_TITLE, RPC_SELECT_LAYER_2_PALETTE_0);
    panel_score();
    for (i = 0; i < 5; ++i) {
        ZXN_WRITE_MMU2(PAGE_ROWS + i);
        memset((void *)WIN_A, 0, 0x2000);
    }
    for (i = 0; i < ROWS; ++i)
        row_draw(i, 0);
    text_all(TEXT_TOP);
    /* the row stops on the last line of the window, or higher up for the best */
    travel = TRAVEL - (place > 3 ? (place - 3) * PITCH : 0);
    slid = 0;
    name_n = 0;
    name[0] = name[1] = name[2] = '@';
    playfield_show(1);
    sound_open();
    music_play(TUNE_NAME);

    head_n = 0;
    prompt_n = 0;
    gap_left = CLOCK_STEPS;
    prompt_put(0, 0);
    for (n = 0; going; ++n) {
        step_wait();
        if (slid < travel)
            ++slid;
        /* the new row blinks once it is in its place */
        if (slid == travel && !(n & 7)) {
            blink ^= 1;
            row_draw(place, blink);
        }
        window_put();
        if (!clock_step(n))
            break;
        if (!(n & 3)) {
            letter_put(name_n, (n >> 2) & 1);
            going = letter_choose(&held);
        }
    }
    /* what is there when the time is over counts */
    for (i = name_n; i < LETTERS; ++i)
        letter_keep(i);
    letter_put(name_n, 1);
    prompt_put(prompt_n, 1);
    if (head_n < HEAD_CHARS)
        head_put(head_n, 1);
    slid = travel;
    window_put();
    music_play(TUNE_DONE);
    while (front_music != MUSIC_NONE)
        step_wait();
    sound_close();
    playfield_show(0);
    screen_end();
    return 0;
}
