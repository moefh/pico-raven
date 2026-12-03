#include <stdio.h>

#include "darkness.h"
#include "game.h"

#include "lib/vga_8bit.h"

static void load_circle(struct GAME_DARKNESS_SHAPE *shape, int radius)
{
    int center = (radius <= GAME_DARKNESS_MAX_ROWS/2-1) ? radius : GAME_DARKNESS_MAX_ROWS/2-1;
    int x = radius;
    int y = 0;
    int t1 = radius / 16;

    while (x >= y) {
        if (y <= center) {
            shape->row[center - y].xs = center - x;
            shape->row[center - y].xe = center + x;
            shape->row[center + y].xs = center - x;
            shape->row[center + y].xe = center + x;
        }
        if (x <= center) {
            shape->row[center - x].xs = center - y;
            shape->row[center - x].xe = center + y;
            shape->row[center + x].xs = center - y;
            shape->row[center + x].xe = center + y;
        }

        y++;
        t1 += y;
        int t2 = t1 - x;
        if (t2 >= 0) {
            t1 = t2;
            x--;
        }
    }
    shape->num_rows = center * 2 + 1;
}

static void reload_darkness(void)
{
    int radius = game_state.darkness.radius >> 8;
    if (radius != 0) {
        if (game_state.darkness.fall_off != 0) {
            load_circle(&game_state.darkness.shape[0], radius + 2*game_state.darkness.fall_off);
            load_circle(&game_state.darkness.shape[1], radius + game_state.darkness.fall_off);
            load_circle(&game_state.darkness.shape[2], radius);
        } else {
            load_circle(&game_state.darkness.shape[0], radius);
        }
    }
}

void darkness_update(void)
{
    if (! game_state.darkness.enabled) {
        game_state.darkness_control.enabled = false;
        return;
    }

    if (game_state.darkness_control.enabled) {
        struct GAME_DARKNESS_CONTROL *c = &game_state.darkness_control;
        if (c->delta_radius != 0) {
            int new_radius = game_state.darkness.radius + c->delta_radius;
            game_state.darkness.radius = (new_radius < 0) ? 0 : new_radius;
            if ((c->delta_radius > 0 && game_state.darkness.radius >= c->target_radius) ||
                (c->delta_radius < 0 && game_state.darkness.radius <= c->target_radius)) {
                game_state.darkness.radius = c->target_radius;
                c->delta_radius = 0;
            }
            reload_darkness();
            if (game_state.darkness.radius >= ((uint32_t)vga_screen.width<<8)) {
                game_state.darkness.enabled = false;
            }
        }
        if (c->delta_offset_x != 0) {
            game_state.darkness.offset_x += c->delta_offset_x;
            if ((c->delta_offset_x > 0 && game_state.darkness.offset_x >= c->target_offset_x) ||
                (c->delta_offset_x < 0 && game_state.darkness.offset_x <= c->target_offset_x)) {
                game_state.darkness.offset_x = c->target_offset_x;
                c->delta_offset_x = 0;
            }
        }
        if (c->delta_offset_y != 0) {
            game_state.darkness.offset_y += c->delta_offset_y;
            if ((c->delta_offset_y > 0 && game_state.darkness.offset_y >= c->target_offset_y) ||
                (c->delta_offset_y < 0 && game_state.darkness.offset_y <= c->target_offset_y)) {
                game_state.darkness.offset_y = c->target_offset_y;
                c->delta_offset_y = 0;
            }
        }
        if (c->delta_radius == 0 && c->delta_offset_x == 0 && c->delta_offset_y == 0) {
            game_state.darkness_control.enabled = 0;
        }
    }
}

void darkness_load_circle(int16_t radius, int8_t fall_off, int8_t offset_x, int8_t offset_y)
{
    game_state.darkness.radius = radius << 8;
    game_state.darkness.offset_x = offset_x << 8;
    game_state.darkness.offset_y = offset_y << 8;
    game_state.darkness.fall_off = fall_off;
    reload_darkness();
}
