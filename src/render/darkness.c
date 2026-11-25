#include <string.h>

#include "../darkness.h"
#include "../game.h"

#include "lib/vga_8bit.h"

void darkness_black_outside(struct GAME_DARKNESS_SHAPE *shape, int x, int y, uint8_t color)
{
    int shape_x = x - game_state.screen_x - shape->num_rows/2;
    int shape_y = y - game_state.screen_y + vga_image_screen.y_min - shape->num_rows/2;

    if (shape_y > GAME_HUD_HEIGHT) {
        memset(vga_screen.lines[GAME_HUD_HEIGHT], color, vga_screen.width*(shape_y - GAME_HUD_HEIGHT));
    }
    if (shape_y + shape->num_rows < vga_screen.height) {
        memset(vga_screen.lines[shape_y + shape->num_rows],
               color,
               vga_screen.width*(vga_screen.height - (shape_y + shape->num_rows)));
    }
    for (int y = 0; y < shape->num_rows; y++) {
        if (y + shape_y < GAME_HUD_HEIGHT || y + shape_y >= vga_screen.height) continue;
        int xs = shape->row[y].xs + shape_x;
        int xe = shape->row[y].xe + shape_x;
        if (xs > 0) memset(vga_screen.lines8[y + shape_y], color, xs);
        if (xe < vga_screen.width) memset(vga_screen.lines8[y + shape_y] + xe, color, vga_screen.width - xe);
    }
}

static void shade_screen_line(int x, int y, int len, int level)
{
    uint8_t *p = vga_screen.lines8[y] + x;
    if (level == 2) {
        for (int i = len; i > 0; i--) {
            *p = (*p >> 1) & 0x5b;
            p++;
        }
    } else {
        for (int i = len; i > 0; i--) {
            *p = (*p >> 2) & 0x09;
            p++;
        }
    }
}

void darkness_shade_between(struct GAME_DARKNESS_SHAPE *outer, struct GAME_DARKNESS_SHAPE *inner,
                            int x, int y, int inner_dx, int inner_dy, int level)
{
    int outer_x = x - game_state.screen_x - outer->num_rows/2;
    int outer_y = y - game_state.screen_y + vga_image_screen.y_min - outer->num_rows/2;

    for (int i = 0; i < inner_dy; i++) {
        int y = outer_y + i;
        if (y < GAME_HUD_HEIGHT || y >= vga_screen.height) continue;
        int x = outer->row[i].xs + outer_x;
        int len = outer->row[i].xe - outer->row[i].xs;
        shade_screen_line(x, y, len, level);
    }
    for (int i = inner->num_rows + inner_dy; i < outer->num_rows; i++) {
        int y = outer_y + i;
        if (y < GAME_HUD_HEIGHT || y >= vga_screen.height) continue;
        int x = outer->row[i].xs + outer_x;
        int len = outer->row[i].xe - outer->row[i].xs;
        shade_screen_line(x, y, len, level);
    }
    for (int i = 0; i < inner->num_rows; i++) {
        int y = outer_y + inner_dx + i;
        if (y < GAME_HUD_HEIGHT || y >= vga_screen.height) continue;

        int x1 = outer->row[i + inner_dy].xs + outer_x;
        int len1 = inner->row[i].xs + inner_dx - outer->row[i + inner_dy].xs;
        shade_screen_line(x1, y, len1, level);

        int x2 = inner->row[i].xe + inner_dx + outer_x;
        int len2 = outer->row[i + inner_dy].xe - inner->row[i].xe - inner_dx;
        shade_screen_line(x2, y, len2, level);
    }
}
