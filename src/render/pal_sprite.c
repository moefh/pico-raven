#include <string.h>

#include "pal_sprite.h"

#include "../game_data.h"

#include "lib/vga_8bit.h"

void pal_sprite_cycle_palette(uint8_t *palette, int num_colors, int direction)
{
    if (direction != 0) {
        uint8_t save_color = palette[num_colors-1];
        memmove(&palette[2], &palette[1], num_colors - 2);
        palette[1] = save_color;
    } else {
        uint8_t save_color = palette[1];
        memmove(&palette[1], &palette[2], num_colors - 2);
        palette[num_colors-1] = save_color;
    }
}

static void draw_frame_1bpp(const struct RAVEN_PAL_SPRITE *spr, const uint8_t *spr_pal, int frame, int spr_x, int spr_y)
{
    // TODO: check screen limit (don't draw outside screen)
    const uint8_t *spr_data = spr->data + frame * (spr->width / 8) * spr->height;
    for (int y = 0; y < spr->height; y++) {
        uint8_t *dest = vga_screen.lines8[spr_y + y] + spr_x;
        const uint8_t *src = spr_data + y * ((spr->width+7)/8);
        uint8_t block = 0;
        for (int x = 0; x < spr->width; x++) {
            if (x % 8 == 0) { block = *src++; }
            *dest++ = spr_pal[block & 1];
            block >>= 1;
        }
    }
}

static void draw_frame_2bpp(const struct RAVEN_PAL_SPRITE *spr, const uint8_t *spr_pal, int frame, int spr_x, int spr_y)
{
    // TODO: check screen limit (don't draw outside screen)
    const uint8_t *spr_data = spr->data + frame * (spr->width / 4) * spr->height;
    for (int y = 0; y < spr->height; y++) {
        uint8_t *dest = vga_screen.lines8[spr_y + y] + spr_x;
        const uint8_t *src = spr_data + y * ((spr->width+3)/4);
        uint8_t block = 0;
        for (int x = 0; x < spr->width; x++) {
            if (x % 4 == 0) { block = *src++; }
            *dest++ = spr_pal[block & 3];
            block >>= 2;
        }
    }
}

static void draw_frame_4bpp(const struct RAVEN_PAL_SPRITE *spr, const uint8_t *spr_pal, int frame, int spr_x, int spr_y)
{
    const uint8_t *spr_data = spr->data + frame * (spr->width / 2) * spr->height;
    for (int y = 0; y < spr->height; y++) {
        uint8_t *dest = vga_screen.lines8[spr_y + y] + spr_x;
        const uint8_t *src = spr_data + y * ((spr->width+1)/2);
        uint8_t block = 0;
        for (int x = 0; x < spr->width; x++) {
            if (x % 2 == 0) { block = *src++; }
            *dest++ = spr_pal[block & 0xf];
            block >>= 4;
        }
    }
}

void pal_sprite_draw_frame(const struct RAVEN_PAL_SPRITE *spr, int frame, int spr_x, int spr_y)
{
    switch (spr->bpp) {
    case 1: draw_frame_1bpp(spr, spr->palette, frame, spr_x, spr_y); break;
    case 2: draw_frame_2bpp(spr, spr->palette, frame, spr_x, spr_y); break;
    case 4: draw_frame_4bpp(spr, spr->palette, frame, spr_x, spr_y); break;
    }
}

void pal_sprite_draw_frame_with_pal(const struct RAVEN_PAL_SPRITE *spr, const uint8_t *pal, int frame, int spr_x, int spr_y)
{
    switch (spr->bpp) {
    case 1: draw_frame_1bpp(spr, pal, frame, spr_x, spr_y); break;
    case 2: draw_frame_2bpp(spr, pal, frame, spr_x, spr_y); break;
    case 4: draw_frame_4bpp(spr, pal, frame, spr_x, spr_y); break;
    }
}
