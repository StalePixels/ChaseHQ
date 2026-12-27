/* The stage's cars, obstacles and roadside objects, from the original's size
 * tables and object tables, as things (view.h).
 *
 * The original has up to six sizes of a picture. Here each size in sizes[] is
 * made from the nearest larger one. The original also repeats short pictures
 * upwards to make a tree, a pole or a building. */
#include <stdint.h>
#include <string.h>
#include <arch/zxn.h>

#include "game/game.h"
#include "game/view.h"

static const uint16_t stage_first[5] = {
    PICS_STAGE1, PICS_STAGE2, PICS_STAGE3, PICS_STAGE4, PICS_STAGE5
};
static const uint8_t stage_count[5] = {
    PICS_STAGE1_COUNT, PICS_STAGE2_COUNT, PICS_STAGE3_COUNT, PICS_STAGE4_COUNT, PICS_STAGE5_COUNT
};

/* --- reading the original --------------------------------------------------*/

/* Copies bytes from an address of the original. The original is at WIN_A while
 * this runs, and PAGE_TABLES stays at WIN_B. */
void orig_read(uint16_t at, void *to, uint8_t n)
{
    uint8_t *p = to, page;
    uint16_t off;

    if (at < COMMON_BASE) {
        page = DATA_STAGE;
        off = at - STAGE_BASE;
    } else {
        off = at - COMMON_BASE;
        page = DAT_PAGE(DATA_COMMON, off);
        off = DAT_OFS(off);
    }
    ZXN_WRITE_MMU2(page);
    while (n--) {
        *p++ = *(uint8_t *)(WIN_A + off);
        if (++off == 0x2000) {
            off = 0;
            ZXN_WRITE_MMU2(++page);
        }
    }
}

uint16_t orig_word(uint16_t at)
{
    uint16_t v;

    orig_read(at, &v, 2);
    return v;
}

/* The picture made from the bitmap at an address of the original. */
void picture_find(uint16_t at, picture_t *im)
{
    const pic_t *p;
    uint8_t n;
    uint16_t src;

    ZXN_WRITE_MMU2(PAGE_PICS);
    p = (const pic_t *)WIN_A;
    if (at < COMMON_BASE) {
        p += stage_first[stage - 1];
        n = stage_count[stage - 1];
        src = at - STAGE_BASE;
    } else {
        p += PICS_COMMON;
        n = PICS_COMMON_COUNT;
        src = at - COMMON_BASE;
    }
    im->w = 0;
    im->h = 0;
    for (; n; --n, ++p) {
        if (p->src == src) {
            im->page = p->page;
            im->at = p->off;
            im->w = (uint8_t)p->w;
            im->h = (uint8_t)p->h;
            return;
        }
    }
}

/* The picture with a number from pics.h. */
void picture_get(uint16_t n, picture_t *im)
{
    const pic_t *p;

    ZXN_WRITE_MMU2(PAGE_PICS);
    p = (const pic_t *)WIN_A + n;
    im->page = p->page;
    im->at = p->off;
    im->w = (uint8_t)p->w;
    im->h = (uint8_t)p->h;
}

/* Reads a size descriptor. Returns 1 when it is drawn mirrored. */
static uint8_t descriptor(uint16_t at, picture_t *im)
{
    uint8_t d[5];

    orig_read(at, d, 5);
    picture_find(d[3] | ((uint16_t)d[4] << 8), im);
    return (d[1] >> 1) & 1;
}

/* The size of a thing of size `full` one segment ahead, at size k. */
static uint8_t sized(uint8_t full, uint8_t k)
{
    uint16_t v = (uint16_t)((((uint32_t)full * sizes[k]) / (HEIGHT_ONE >> 4) + 8) >> 4);

    return v ? (uint8_t)v : 1;
}

/* A thing from pictures of its sizes, largest first: from size `first`, n
 * sizes, or as many as there are. thing_step is 2 to make each second one. */
uint8_t thing_step = 1;

void thing_make(uint8_t t, const picture_t *im, uint8_t n, uint8_t first, uint8_t count)
{
    uint8_t i, k, w, h;

    for (i = 0; i < n; ++i)
        thing_colours(&im[i]);
    if (thing_step == 2)
        count >>= 1;
    while (first + count * thing_step > size_count)
        --count;
    thing_begin(t, first, count);
    if (thing_step == 2)
        TB->things[t].wide |= 2;
    spr_x = 0;
    spr_bottom = 128;
    spr_flip = 0;
    for (k = first; count; --count, k += thing_step) {
        w = sized(im->w, k);
        h = sized(im->h, k);
        for (i = n - 1; i; --i) {
            if (im[i].w >= w)
                break;
        }
        spr_w = w;
        spr_h = h;
        sprite(&im[i]);
        image_cut(w, h);
    }
}

/* The pictures of a size table, largest first, without repeats. */
static picture_t found[6];

static uint8_t table_read(uint16_t table)
{
    uint8_t i, n = 0;
    picture_t im;

    if (!table)
        return 0;
    for (i = 0; i < 6; ++i, table += 7) {
        descriptor(table, &im);
        if (!im.w || (n && im.w == found[n - 1].w && im.h == found[n - 1].h))
            continue;
        found[n++] = im;
    }
    return n;
}

static void model_make(uint8_t t, uint16_t table, uint8_t count)
{
    uint8_t n = table_read(table);

    if (n)
        thing_make(t, found, n, size_one, count);
    else
        TB->things[t].n = 0;
}

/* --- roadside objects ------------------------------------------------------*/

#define CLASSES       5             /* the original's sizes: 1, 3, 5, 7, 9 ahead */
static const uint8_t class_rows[CLASSES] = { 74, 50, 37, 29, 24 };

typedef struct {
    int8_t x;
    uint8_t flip;
    uint8_t rows;
    picture_t im;
    uint8_t ink_from, ink_n;        /* the columns with something in them */
} piece_t;

#define PARTS 9
static piece_t class_parts[CLASSES][PARTS];
static uint8_t class_n[CLASSES];
static piece_t *parts;

/* The parts of an object at distance d, from the ground up. Returns how many. */
static uint8_t parts_read(uint16_t arg, uint8_t flat, uint8_t d, uint8_t left)
{
    piece_t *p = parts;
    uint8_t n = 0, code, pair[2], used = 0, rows, s = class_rows[d >> 1];
    uint16_t set, want;

    for (;;) {
        if (flat) {
            if (n)
                return n;
            code = 2;
            set = arg;
        } else {
            orig_read(arg, &code, 1);
            if (code == 1 || n == PARTS)
                return n;
            set = orig_word(arg + 1);
            arg += 3;
        }
        orig_read(set + (d << 1), pair, 2);
        /* in a part of a stretchy object the offset is of the height byte */
        p->flip = descriptor(orig_word(set) + pair[1] - (flat ? 0 : 2), &p->im);
        p->x = left ? (int8_t)(16 - pair[0] - p->im.w) : (int8_t)pair[0];
        want = s;
        switch (code) {
        case 3: want += s >> 1; break;
        case 4: want = s >> 1; break;
        case 5: want += s >> 3; break;
        case 6: want = (s >> 1) - (s >> 3); break;
        case 7: want = (s >> 1) + (s >> 2); break;
        case 8: want = s >> 2; break;
        case 9: break;
        default: want <<= 1; break;
        }
        rows = p->im.h;
        if (code != 2)
            rows = want > used ? (uint8_t)(want - used) : 1;
        p->rows = rows;
        used += rows;
        if (p->im.w && rows) {
            ++p;
            ++n;
        }
    }
}

/* Left edge and width of the parts that parts_read found. */
static int8_t span_x;
static uint8_t span_w;

static void span(uint8_t n)
{
    const piece_t *p = parts;
    int8_t low = 127;
    int16_t high = -128;

    for (; n; --n, ++p) {
        if (p->x < low)
            low = p->x;
        if (p->x + p->im.w > high)
            high = p->x + p->im.w;
    }
    span_x = low;
    span_w = (uint8_t)(high - low);
}

/* The things made for objects so far, by a sum of what they are made of. */
static uint16_t made[16];
static uint8_t made_n;

/* Reads the parts of an object at each of the original's sizes. Returns a sum
 * that is the same for objects that look the same. */
static uint16_t classes_read(uint16_t arg, uint8_t flat, uint8_t left)
{
    uint16_t sum = 0;
    uint8_t c, i;
    const piece_t *p;

    for (c = 0; c < CLASSES; ++c) {
        parts = class_parts[c];
        class_n[c] = parts_read(arg, flat, (uint8_t)((c << 1) + 1), left);
        span(class_n[c]);
        for (i = class_n[c], p = parts; i; --i, ++p) {
            sum = (uint16_t)(sum << 1) | (uint16_t)(sum >> 15);
            sum += p->im.at + ((uint16_t)p->im.page << 8) + p->rows;
            sum ^= (uint8_t)(p->x - span_x);
            if (!flat)
                sum += p->flip;
        }
    }
    parts = class_parts[0];
    span(class_n[0]);
    return sum;
}

static void ink(piece_t *p)
{
    const uint8_t *q = (const uint8_t *)(WIN_A + p->im.at);
    uint8_t x, y, w = p->im.w, from = w, most = 0;

    ZXN_WRITE_MMU2(p->im.page);
    for (y = p->im.h; y; --y) {
        for (x = 0; x < w; ++x, ++q) {
            if (*q == PIC_TRANSPARENT)
                continue;
            if (x < from)
                from = x;
            if (x > most)
                most = x;
        }
    }
    p->ink_from = from;
    p->ink_n = most + 1 - from;
}

/* The pole of the forks: many stand close together there, and an image for
 * every second size halves what goes to pattern RAM. */
#define SHORT_POLE    3

static void roadside_make(uint8_t t, uint8_t flat, uint8_t step)
{
    uint8_t c, n, i, k, k2, w, w1 = span_w, foot, top, row, high;
    int8_t shift;
    uint16_t across, up;
    const piece_t *p;
    picture_t part;

    for (c = 0; c < CLASSES; ++c) {
        for (i = class_n[c], p = class_parts[c]; i; --i, ++p) {
            thing_colours(&p->im);
            if (p->im.w <= 16)
                ink((piece_t *)p);
        }
    }
    thing_begin(t, 0, step == 2 ? (size_count + 1) >> 1 : size_count);
    if (step == 2)
        TB->things[t].wide |= 2;
    for (k = 0; k < size_count; k += step) {
        w = sized(w1, k);
        for (c = CLASSES - 1; ; --c) {
            parts = class_parts[c];
            n = class_n[c];
            span(n);
            if (!c || span_w >= w)
                break;
        }
        across = ratio(span_w, w);
        up = (uint16_t)((uint32_t)sizes[k] / class_rows[c]);
        row = 0;
        for (p = parts; n; --n, ++p) {
            spr_x = (uint8_t)(((uint8_t)(p->x - span_x) * across + 128) >> 8);
            spr_w = (uint8_t)((p->im.w * across + 128) >> 8);
            if (!spr_w)
                spr_w = 1;
            spr_flip = flat ? 0 : p->flip;
            /* a pole that is under two pixels wide: one column of it, or the
             * steps through the picture can miss it */
            shift = 0;
            if (p->im.w <= 16 && (uint16_t)p->ink_n * across < 2 * 256) {
                /* sprite() takes the column before the middle, or the one after
                 * it when it goes from right to left */
                k2 = p->ink_from + (p->ink_n >> 1);
                shift = (int8_t)(k2 - (p->im.w >> 1)) + (spr_flip & 1 ? 0 : 1);
                if (spr_flip & 1)
                    k2 = p->im.w - 1 - k2;
                spr_x += (uint8_t)((k2 * across) >> 8);
                spr_w = 1;
            }
            for (i = p->rows; i; ) {
                /* the picture again, or as many of its bottom rows as fit */
                part = p->im;
                part.at += shift;
                high = part.h;
                if (i < high) {
                    part.at += (uint16_t)(high - i) * part.w;
                    part.h = high = i;
                }
                foot = (uint8_t)((row * up + 128) >> 8);
                top = (uint8_t)(((uint16_t)(row + high) * up + 128) >> 8);
                if (foot < 128) {
                    spr_bottom = 128 - foot;
                    spr_h = top - foot;
                    sprite(&part);
                }
                row += high;
                i -= high;
            }
        }
        top = (uint8_t)((row * up + 128) >> 8);
        image_cut(w, top ? top : 1);
    }
    parts = class_parts[0];
}

/* How bright a colour is, from its red, green and blue. */
static uint8_t bright(uint8_t c)
{
    uint8_t v;

    ZXN_NEXTREGA(REG_PALETTE_INDEX, c);
    v = ZXN_READ_REG(REG_PALETTE_VALUE_8);
    return (uint8_t)((v >> 5) + ((v >> 1) & 14) + ((v << 1) & 6));
}

/* A piece of the beam that lies on object 2 of both sides, one and a half
 * times the rows from the horizon over the road. The original has a list of
 * rows for it, from the bottom up: of ink, of paper, or half of each. They get
 * the darkest colour of the supports, the lightest and one between. */
#define BEAM_ROWS     24

static void beam_make(uint16_t set)
{
    uint8_t rows[BEAM_ROWS], tone[3], level[3];
    uint8_t i, k, h, y, c, v;
    const picture_t *im = &class_parts[0][0].im;
    const uint8_t *p;
    uint16_t n;

    orig_read(orig_word(set + 23), rows, BEAM_ROWS);
    ZXN_WRITE_MMU2(im->page);
    ZXN_NEXTREG(REG_PALETTE_CONTROL, RPC_SELECT_LAYER_2_PALETTE_0);
    level[0] = 255;
    level[1] = level[2] = 0;
    for (i = 0; i < 2; ++i) {
        p = (const uint8_t *)(WIN_A + im->at);
        for (n = (uint16_t)im->w * im->h; n; --n) {
            c = *p++;
            if (c == PIC_TRANSPARENT)
                continue;
            v = bright(c);
            if (!i) {
                if (v < level[0]) {
                    level[0] = v;
                    tone[0] = c;
                }
                if (v >= level[2]) {
                    level[2] = v;
                    tone[2] = c;
                }
            } else {
                /* the brightest one up to the middle */
                if (v >= level[1] && v <= (uint8_t)(level[0] + level[2] + 1) >> 1) {
                    level[1] = v;
                    tone[1] = c;
                }
            }
        }
    }
    thing_colours(im);
    thing_begin(THING_BEAM, 0, size_count);
    for (k = 0; k < size_count; ++k) {
        h = sized(BEAM_ROWS, k);
        for (y = 0; y < h; ++y) {
            c = rows[(uint8_t)((uint16_t)y * BEAM_ROWS / h)];
            canvas_row(127 - y, tone[c == 0xFF ? 0 : c ? 1 : 2]);
        }
        image_cut(15, h);
    }
}

/* The helicopter, at its own size: five parts and a shadow for each frame. */
#define HELI_W        56
#define HELI_LEFT     16            /* columns left of the cabin */

static void helicopter_make(void)
{
    uint8_t f, i, high, at[2], mirror[5];
    int8_t up[5], x[5];
    uint16_t frame, part;
    picture_t im[5];

    for (f = 0; f < 2; ++f) {
        frame = orig_word(0x5D08 + (f << 1));
        for (i = 0; i < 5; ++i, frame += 2) {
            part = orig_word(frame);
            orig_read(part, at, 2);
            up[i] = (int8_t)at[0];
            x[i] = (int8_t)at[1];
            mirror[i] = descriptor(part + 2, &im[i]);
            thing_colours(&im[i]);
        }
        thing_begin(THING_HELI + f, 0, 1);
        high = 0;
        for (i = 0; i < 5; ++i) {
            spr_x = x[i] + HELI_LEFT;
            spr_bottom = 128 - up[i];
            spr_w = im[i].w;
            spr_h = im[i].h;
            spr_flip = mirror[i];
            if (up[i] + spr_h > high)
                high = up[i] + spr_h;
            sprite(&im[i]);
        }
        image_cut(HELI_W, high);
        descriptor(orig_word(frame) + 1, im);
        thing_colours(im);
        thing_begin(THING_HELI + 2 + f, 0, 1);
        spr_x = 0;
        spr_bottom = 128;
        spr_w = im[0].w;
        spr_h = im[0].h;
        spr_flip = 0;
        sprite(im);
        image_cut(im[0].w, im[0].h);
    }
}

static void objects_make(uint8_t side, uint16_t table)
{
    uint8_t id, i, rec[7], flat;
    uint16_t arg, routine, key;
    object_t *o = &TB->objects[side][1];

    for (id = 1; id < OBJECTS; ++id, ++o) {
        o->thing = 0;
        o->flip = 0;
        orig_read(table + (uint16_t)id * 7, rec, 7);
        arg = rec[3] | ((uint16_t)rec[4] << 8);
        routine = rec[5] | ((uint16_t)rec[6] << 8);
        if (routine == 0x914F || routine == 0x914A || routine == 0x9030)
            flat = 0;
        else if (routine == 0x92BF || routine == 0x9256 || routine == 0x9230 || routine == 0x922B)
            flat = 1;
        else
            continue;
        key = classes_read(arg, flat, side);
        if (!class_n[0])
            continue;
        o->x = span_x;
        o->w = span_w;
        /* the same picture serves both ways round */
        if (flat && parts[0].flip)
            o->flip = FLIP_SIDEWAYS;
        for (i = 0; i < made_n && made[i] != key; ++i)
            ;
        if (i == 16)
            continue;
        o->thing = THING_ROADSIDE + i;
        if (i == made_n) {
            made[made_n++] = key;
            roadside_make(THING_ROADSIDE + i, flat, id == SHORT_POLE ? 2 : 1);
        }
        if (routine == 0x9030)
            beam_make(orig_word(arg + 1));
    }
}

void scenery_make(void)
{
    uint8_t i, k;
    uint16_t at, seen[5];

    made_n = 0;
    parts = class_parts[0];
    seen[0] = orig_word(0x5D10);
    model_make(MODEL_TARGET, seen[0], SIZES_MAX);
    for (i = 1; i < 5; ++i) {
        seen[i] = orig_word(0x5D10 + (i << 1));
        for (k = 0; seen[k] != seen[i]; ++k)
            ;
        if (k < i)
            TB->things[i] = TB->things[k];
        else
            model_make(i, seen[i], SIZES_MAX);
    }
    at = orig_word(0x5CF6);
    model_make(MODEL_LIGHT, orig_word(at + 1), SIZES_MAX);
    model_make(MODEL_HEAVY, orig_word(at + 4), SIZES_MAX);
    TB->things[MODEL_STONE].n = TB->things[MODEL_DUST].n = 0;
    if (stage == 1 || stage == 3) {
        model_make(MODEL_STONE, orig_word(0x5D0C), 12);
        model_make(MODEL_DUST, orig_word(0x5D0E), 1);
    }
    for (i = THING_BEAM; i < THINGS; ++i)
        TB->things[i].n = 0;
    if (stage == 2 || stage == 4)
        helicopter_make();
    /* the tables' addresses are less 7, because ids start at 1 */
    objects_make(0, orig_word(0x5CFA));
    objects_make(1, orig_word(0x5D00));
}
