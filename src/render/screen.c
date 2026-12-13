#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "pico/stdlib.h"

#include "screen.h"
#include "perf.h"
#include "draw_room.h"
#include "sprite_shadow.h"
#include "darkness.h"
#include "pal_sprite.h"

#include "../config.h"
#include "../gamepad.h"
#include "../menu.h"

#include "lib/vga_8bit.h"
#include "lib/vga_image_8bit.h"
#include "lib/vga_font_8bit.h"
#include "lib/mem.h"

static struct MEM_ARENA draw_frame_arena;

static const uint8_t sprite_shadow_colors[SPRITE_SHADOW_NUM_FRAMES] = {
    0, 1, 2, 3, 4, 5, 6, 7, // red
    //0x00, 0x01, 0x0a, 0x0b, 0x14, 0x15, 0x1e, 0x1f, // orange
    //0x09, 0x0a, 0x13, 0x14, 0x15, 0x0f, 0x27, 0x27, // black->orange->red
    //0<<3, 1<<3, 2<<3, 3<<3, 4<<3, 5<<3, 6<<3, 7<<3, // green
    //0|(0<<6), 1|(0<<6), 2|(1<<6), 3|(1<<6), 4|(2<<6), 5|(2<<6), 6|(3<<6), 7|(3<<6), // magenta
};

static int clamp(int val, int min, int max) {
    if (val < min) return min;
    if (val > max) return max;
    return val;
}

int screen_init(void)
{
    if (vga_init(&vga_mode_320x240, VGA_PIO_NUM, VGA_PIN_BASE, true) < 0) {
        printf("ERROR initializing VGA\n");
        fflush(stdout);
        return -1;
    }
    vga_image_init();

    size_t scratch_size = vga_screen.width * vga_screen.height;
    void *scratch = malloc(scratch_size);
    if (scratch == NULL) {
        printf("ERROR allocating screen memory arena\n");
        fflush(stdout);
        return -1;
    }
    mem_init(&draw_frame_arena, scratch, scratch_size);

    font_set_font(&raven_fonts[RAVEN_FONT_ID_6X8__NORMAL]);
    font_set_color(0xff);

    return 0;
}

// ============================================================================
// ==== FADE ==================================================================
// ============================================================================

static void save_screen_to_scratch(void)
{
    int len = vga_screen.width * vga_screen.height;
    memcpy(draw_frame_arena.data, vga_screen.framebuffer, len);
}

/*
static void load_screen_from_scratch(void)
{
    int len = vga_screen.width * vga_screen.height;
    memcpy(vga_screen.framebuffer, draw_frame_arena.data, len);
}

static void fade_screen_framebuffer(int level)
{
    int len = vga_screen.width * vga_screen.height;
    uint32_t *p = vga_screen.framebuffer;
    switch (level) {
    case 2:
        for (int i = len/4; i > 0; i--) {
            *p = (*p >> 1) & 0x5b5b5b5b;
            p++;
        }
        break;

    case 1:
        for (int i = len/4; i > 0; i--) {
            *p = (*p >> 2) & 0x09090909;
            p++;
        }
        break;

    default:
        memset(p, 0, len);
        break;
    }
}
*/

static void fade_screen_from_scratch(int level)
{
    int len = vga_screen.width * vga_screen.height;
    uint32_t *src = draw_frame_arena.data;
    uint32_t *dst = vga_screen.framebuffer;
    switch (level) {
    case 2:   // bright
        for (int i = len/4; i > 0; i--) {
            *dst++ = (*src++ >> 1) & 0x5b5b5b5b;
        }
        break;

    case 1:   // dark
        for (int i = len/4; i > 0; i--) {
            *dst++ = (*src++ >> 2) & 0x09090909;
        }
        break;

    default:  // black
        memset(dst, 0, len);
        break;
    }
}

// ============================================================================
// === RENDER GAME ============================================================
// ============================================================================

static void draw_player(void)
{
    if (game_state.player.shadow_enabled) {
        sprite_shadow_draw(game_state.player.char_anim.sprite, sprite_shadow_colors);
    }

    struct GAME_ANIMATION *char_anim = &game_state.player.char_anim;
    struct GAME_ANIMATION *weapon_anim = &game_state.player.weapon_anim;
    if (game_state.player.hit_frames_left > GAME_PLAYER_HIT_FRAMES_BLINK) {
        vga_image_draw_frame_mask(char_anim->sprite,
                                  char_anim->sprite_frame,
                                  char_anim->sprite_x - game_state.screen_x,
                                  char_anim->sprite_y - game_state.screen_y + vga_image_screen.y_min,
                                  0x07);
        if (game_state.player.weapon_frames_left) {
            vga_image_draw_frame_mask(weapon_anim->sprite,
                                 weapon_anim->sprite_frame,
                                 weapon_anim->sprite_x - game_state.screen_x,
                                 weapon_anim->sprite_y - game_state.screen_y + vga_image_screen.y_min,
                                 0x07);
        }
    } else if ((game_state.player.hit_frames_left & 1) == 0) {
        vga_image_draw_frame(char_anim->sprite,
                             char_anim->sprite_frame,
                             char_anim->sprite_x - game_state.screen_x,
                             char_anim->sprite_y - game_state.screen_y + vga_image_screen.y_min,
                             1);
        if (game_state.player.weapon_frames_left) {
            vga_image_draw_frame(weapon_anim->sprite,
                                 weapon_anim->sprite_frame,
                                 weapon_anim->sprite_x - game_state.screen_x,
                                 weapon_anim->sprite_y - game_state.screen_y + vga_image_screen.y_min,
                                 1);
        }
    }
}

static void draw_enemies(void)
{
    for (int i = 0; i < game_state.num_enemies; i++) {
        struct GAME_ENEMY *enemy = &game_state.enemies[i];
        int x = enemy->anim.sprite_x + enemy->draw_off_x - game_state.screen_x;
        int y = enemy->anim.sprite_y + enemy->draw_off_y - game_state.screen_y + vga_image_screen.y_min;
        if (enemy->hit_frames_left != 0) {
            vga_image_draw_frame_mask(enemy->anim.sprite, enemy->anim.sprite_frame, x, y, 0x07);
        } else {
            vga_image_draw_frame(enemy->anim.sprite, enemy->anim.sprite_frame, x, y, 1);
        }
    }
}

static void draw_bullets(void)
{
    for (int i = 0; i < game_state.num_bullets; i++) {
        struct GAME_BULLET *bullet = &game_state.bullets[i];
        vga_image_draw_frame(bullet->anim.sprite,
                             bullet->anim.sprite_frame,
                             bullet->anim.sprite_x - game_state.screen_x,
                             bullet->anim.sprite_y - game_state.screen_y + vga_image_screen.y_min,
                             1);
    }
}

static void draw_effects(int layer)
{
    for (int i = 0; i < game_state.num_effects; i++) {
        struct GAME_EFFECT *effect = &game_state.effects[i];
        if (effect->layer != layer) continue;
        vga_image_draw_frame(effect->anim.sprite,
                             effect->anim.sprite_frame,
                             effect->anim.sprite_x - game_state.screen_x,
                             effect->anim.sprite_y - game_state.screen_y + vga_image_screen.y_min,
                             1);
    }
}

static void draw_room_items(const struct RAVEN_ROOM *room)
{
    for (int i = 0; i < room->num_triggers; i++) {
        const struct RAVEN_IMAGE *sprite = NULL;
        const struct RAVEN_ROOM_TRIGGER_INFO *tr = &room->triggers[i];
        switch (tr->type) {
        case RAVEN_ROOM_TRIGGER_TYPE_GET_UPGRADE:
            if (game_state_meets_flag_reqs(tr->get_upgrade.req_flag_id, tr->get_upgrade.deny_flag_id) &&
                game_state_meets_effect_req(tr->get_upgrade.req_effect_id) &&
                tr->get_upgrade.get_upgrade_id != 0xffff &&
                ! game_state_has_upgrade(tr->get_upgrade.get_upgrade_id)) {
                sprite = &raven_sprites[raven_table_upgrades[tr->get_upgrade.get_upgrade_id].sprite_index];
            }
            break;
        case RAVEN_ROOM_TRIGGER_TYPE_GET_COLLECTABLE:
            if (game_state_meets_flag_reqs(tr->get_collectable.req_flag_id, tr->get_collectable.deny_flag_id) &&
                game_state_meets_effect_req(tr->get_collectable.req_effect_id) &&
                tr->get_collectable.get_collectable_id != 0xffff
                && ! game_state_has_collectable(tr->get_collectable.get_collectable_id)) {
                sprite = &raven_sprites[raven_table_collectables[tr->get_collectable.get_collectable_id].sprite_index];
            }
            break;
        case RAVEN_ROOM_TRIGGER_TYPE_GET_PICKUP:
            if (game_state_meets_flag_reqs(tr->get_pickup.req_flag_id, tr->get_pickup.deny_flag_id) &&
                game_state_meets_effect_req(tr->get_pickup.req_effect_id) &&
                tr->get_pickup.get_pickup_id != 0xffff &&
                game_state_is_pickup_trigger_enabled(tr->trigger_id)) {
                sprite = &raven_sprites[raven_table_pickups[tr->get_pickup.get_pickup_id].sprite_index];
            }
            break;
        }
        if (sprite != NULL) {
            vga_image_draw_frame(sprite, 0, tr->x - game_state.screen_x, tr->y - game_state.screen_y + vga_image_screen.y_min, 1);
        }
    }
}

static void draw_texts(void)
{
    if (game_state.prompt.text != NULL) {
        const char *text = game_state.prompt.text;
        const struct VGA_IMAGE *sprite = NULL;
        int sprite_frame = 0;
        if (text[0] == '!') {
            sprite = &raven_sprites[game_state.player.player_char->msg_nintendo_gamepad_sprite_index];
            switch (text[1]) {
            case 'B': sprite_frame = 0; text += 2; break;
            case 'A': sprite_frame = 1; text += 2; break;
            case 'Y': sprite_frame = 2; text += 2; break;
            case 'X': sprite_frame = 3; text += 2; break;
            default: sprite = NULL;
            }
            if (*text == ' ') text++;
        }

        int font_height;
        const void *old_font;
        bool old_is_prop;
        const struct RAVEN_FONT_REF *font = &game_state.player.player_char->font;
        if (font->type == RAVEN_FONT_TYPE_FIXED) {
            const struct VGA_FONT *ffont = &raven_fonts[font->fixed_index];
            old_font = font_set_font(ffont);
            old_is_prop = font_set_is_prop(false);
            font_height = ffont->h;
        } else {
            const struct VGA_PROP_FONT *pfont = &raven_prop_fonts[font->prop_index];
            old_font = font_set_prop_font(pfont);
            old_is_prop = font_set_is_prop(true);
            font_height = pfont->h;
        }

        int x = game_state.prompt.x - font_measure(text) / 2 - game_state.screen_x;
        int y = game_state.prompt.y - 6 - font_height - game_state.screen_y + vga_image_screen.y_min;
        if (sprite != NULL) {
            int sx = x - sprite->width/2 - 3;
            int sy = y - sprite->height/2 + font_height/2;
            vga_image_draw_frame(sprite, sprite_frame, sx, sy, 1);
            x += sprite->width / 2 + 3;
        }

        bool old_border = font_set_border(true, 0x00);
        uint8_t old_color = font_set_color(0xff);
        font_move(x, y);
        font_print(text);

        font_set_border(old_border, 0x00);
        font_set_color(old_color);
        font_set_is_prop(old_is_prop);
        if (font->type == RAVEN_FONT_TYPE_FIXED) {
            font_set_font(old_font);
        } else {
            font_set_prop_font(old_font);
        }
    }
}

static void draw_room(void)
{
    struct DRAW_ROOM_INFO *info = draw_room_init_frame(&draw_frame_arena);
    const struct RAVEN_ROOM *room = &raven_rooms[game_state.room_id];

    draw_room_bg(info);
    RUN_PERF(room_bg_us);

    draw_effects(EFFECT_LAYER_BG);
    draw_bullets();
    draw_room_items(room);
    draw_player();
    RUN_PERF(player_us);

    draw_enemies();
    RUN_PERF(enemies_us);

    draw_room_fg(info);
    draw_effects(EFFECT_LAYER_FG);

    if (game_state.darkness.enabled) {
        if (game_state.darkness.radius == 0) {
            memset(vga_screen.lines[GAME_HUD_HEIGHT], 0, vga_screen.width * (vga_screen.height - GAME_HUD_HEIGHT));
        } else {
            int x = 0;
            int y = 0;
            if (game_state.darkness.enemy_index < game_state.num_enemies) {
                // draw at enemy
                struct GAME_ENEMY *enemy = &game_state.enemies[game_state.darkness.enemy_index];
                int offset_x = (enemy->direction == 0) ? game_state.darkness.offset_x : -game_state.darkness.offset_x;
                x = enemy->x + enemy->anim.anim->collision.w/2 + (offset_x>>8);
                y = enemy->y + enemy->anim.anim->collision.h/2 + (game_state.darkness.offset_y>>8);
            } else {
                // draw at player
                struct GAME_PLAYER *pl = &game_state.player;
                int offset_x = (pl->direction == 0) ? game_state.darkness.offset_x : -game_state.darkness.offset_x;
                x = pl->x + pl->char_anim.anim->collision.w/2 + (offset_x>>8);
                y = pl->y + pl->char_anim.anim->collision.h/2 + (game_state.darkness.offset_y>>8);
            }
            if (game_state.darkness.fall_off) {
                int f = game_state.darkness.fall_off;
                darkness_shade_between(&game_state.darkness.shape[1], &game_state.darkness.shape[2], x, y, f, f, 2);
                darkness_shade_between(&game_state.darkness.shape[0], &game_state.darkness.shape[1], x, y, f, f, 1);
            }
            darkness_black_outside(&game_state.darkness.shape[0], x, y, 0x00);
        }
    }

    draw_effects(EFFECT_LAYER_DARK);
    draw_texts();
    RUN_PERF(room_fg_us);
}

static void draw_hud(void)
{
    memset(vga_screen.framebuffer, 0, vga_screen.width * GAME_HUD_HEIGHT);
    if (game_state.hud_disabled) { return; }

    struct GAME_PLAYER *pl = &game_state.player;
    const struct RAVEN_PLAYER_CHAR_SUIT *suit = &pl->player_char->suits[pl->suit_index];

    int energy_x = 2;
    int energy_y = 0;
    int cup_amount = pl->health & 0x7f;
    int num_cups = pl->health >> 7;
    int max_cups = (pl->max_health >> 7) - 1;
    if (cup_amount == 0 && num_cups > 0) { cup_amount = 0x7f; num_cups--; }

    // meter cup
    if (cup_amount != 0) {
        int bar_h = clamp((cup_amount + 1) >> 3, 1, 16);
        int bar_y = 8 + 16 - bar_h;
        for (int y = bar_y; y < 24; y++) {
            memset(vga_screen.lines8[energy_y + y] + energy_x, 0x07, 32);
        }
    }
    const struct RAVEN_IMAGE *meter_spr = &raven_sprites[pl->player_char->hud_health_meter_sprite_index];
    vga_image_draw_frame(meter_spr, 0, energy_x, energy_y, 1);

    // tank cups
    const struct RAVEN_IMAGE *tank_spr = &raven_sprites[pl->player_char->hud_health_tanks_sprite_index];
    for (int cup = 0; cup < max_cups; cup++) {
        int x = 32 + 16 * (cup / 2) + energy_x + 2;
        int y = 16 - 10 * (cup % 2) + energy_y;
        vga_image_draw_frame(tank_spr, (cup < num_cups) ? 1 : 0, x, y, 0);
    }

    // weapon
    int weapon_x = vga_screen.width - 64 - 4;
    int weapon_y = 0;
    const struct RAVEN_IMAGE *weapon_spr = &raven_sprites[pl->player_char->hud_weapons_sprite_index];
    int weapon_index = (pl->suit_weapon_index < suit->num_weapon_indices) ? suit->weapon_indices[pl->suit_weapon_index] : -1;
    vga_image_draw_frame(weapon_spr, weapon_index + 1, weapon_x, weapon_y, 0);
    if (weapon_index >= 0 && pl->player_char->weapons[weapon_index].ammo_pickup_id != 0xffff) {
        font_align(FONT_ALIGN_RIGHT);
        font_move(weapon_x + 28, weapon_y + 20);
        font_printf("%d", pl->ammo[weapon_index]);
        font_align(FONT_ALIGN_LEFT);
    }

    // suit
    int suit_x = vga_screen.width - 32 - 2;
    int suit_y = 0;
    const struct RAVEN_IMAGE *suit_spr = &raven_sprites[pl->player_char->hud_suits_sprite_index];
    vga_image_draw_frame(suit_spr, pl->suit_index, suit_x, suit_y, 0);
}

static void render_game(void)
{
    mem_clear(&draw_frame_arena);

    vga_image_screen.y_min = 0;
    draw_hud();
    vga_image_screen.y_min = GAME_HUD_HEIGHT;
    draw_room();
    vga_image_screen.y_min = 0;
}

// ============================================================================
// ==== RENDER OTHER STATES ===================================================
// ============================================================================

static void render_menu(const struct GAME_MENU *menu, int cur_option)
{
    int x = (vga_screen.width - menu->width) / 2;
    int y = menu->top + (vga_screen.height - menu->height - menu->top) / 2;

    memset(vga_screen.lines8[y] + x, 0xff, menu->width);
    for (int line = 0; line < menu->height-2; line++) {
        uint8_t color = (line >= 4 && cur_option == (line - 4) / 12) ? 0x89 : 0;
        uint8_t *fb_line = vga_screen.lines8[line + y + 1];
        memset(fb_line + x + 1, color, menu->width - 2);
        fb_line[x] = 0xff;
        fb_line[x + menu->width - 1] = 0xff;
    }
    memset(vga_screen.lines8[y+menu->height-1] + x, 0xff, menu->width);

    font_align(FONT_ALIGN_CENTER);
    for (int i = 0; i < menu->num_options; i++) {
        font_move(vga_screen.width/2, y + 8 + 12*i);
        font_print(menu->options[i]);
    }
    font_align(FONT_ALIGN_LEFT);
}

static void render_pause(void)
{
    fade_screen_from_scratch(2);
    render_menu(&game_menus[GAME_MENU_PAUSE], game_state.pause.cur_item);
}

static void render_title(void)
{
    vga_clear_screen(0);

    const struct RAVEN_PAL_SPRITE *spr = &raven_pal_sprites[RAVEN_PAL_SPRITE_ID_TITLE];

    if (game_state.title.frame == 0 && spr->bpp != 1) {
        game_state.title.frame = 1;
        // prepare palette
        int num_colors = 1 << spr->bpp;
        memcpy(game_state.title.palette, spr->palette, num_colors);
        for (int i = 0; i < num_colors/2; i++) {
            pal_sprite_cycle_palette(game_state.title.palette, num_colors, 1);
        }
        memset(game_state.title.palette, 0, num_colors/2);
    }

    // draw title image
    int spr_x = (vga_screen.width - spr->width) / 2;
    int spr_y = (vga_screen.height - spr->height - game_menus[GAME_MENU_TITLE].top) / 2;
    pal_sprite_draw_frame_with_pal(spr, game_state.title.palette, 0, spr_x, spr_y);

    // cycle palette
    if (game_state.title.frame < (1<<spr->bpp)/2 && spr->bpp != 1 && game_state.frame_counter % 4 == 0) {
        if (++game_state.title.frame == (1<<spr->bpp)/2) {
            game_state.title.frame = 0xf0;
        }
        pal_sprite_cycle_palette(game_state.title.palette, 1<<spr->bpp, 1);
    }

    // draw menu
    if (game_state.title.frame == 0xf0) {
        render_menu(&game_menus[GAME_MENU_TITLE], game_state.title.cur_item);
    }
}

static void render_fade_in(void)
{
    fade_screen_from_scratch(game_state.fade_in.frame / GAME_FADE_IN_FRAMES_PER_SHADE + 1);
}

static void render_fade_out(void)
{
    fade_screen_from_scratch(2 - game_state.fade_out.frame / GAME_FADE_OUT_FRAMES_PER_SHADE);
}

void screen_save_to_scratch(bool clear_after)
{
    save_screen_to_scratch();
    if (clear_after) {
        memset(vga_screen.framebuffer, 0, vga_screen.width * vga_screen.height);
    }
}

void screen_render(int run_state)
{
    switch (run_state) {
    case GAME_RUN_STATE_TITLE: render_title(); break;
    case GAME_RUN_STATE_GAME_RUN: render_game(); break;
    case GAME_RUN_STATE_PAUSE: render_pause(); break;
    case GAME_RUN_STATE_FADE_IN: render_fade_in(); break;
    case GAME_RUN_STATE_FADE_OUT: render_fade_out(); break;
    case GAME_RUN_STATE_LOAD: vga_clear_screen(0); break;
    case GAME_RUN_STATE_ROOM_TRANSITION: vga_clear_screen(0); break;
    default: vga_clear_screen(0xc0); break;
    }
}
