#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"

#include "game.h"

#include "lib/joy_wii_i2c.h"
#include "lib/vga_8bit.h"
#include "lib/vga_image_8bit.h"

#include "config.h"
#include "core_msg.h"
#include "game_data.h"
#include "player.h"
#include "enemy.h"
#include "bullet.h"
#include "effect.h"
#include "cutscene.h"
#include "collision.h"
#include "menu.h"
#include "savegame.h"
#include "gamepad.h"
#include "render/screen.h"
#include "rooms/default.h"

struct GAMEPAD_STATE gamepad_state;
struct GAME_STATE game_state;

static struct SAVEGAME tmp_savegame;
static const struct SAVEGAME new_savegame = {
    .room_id = RAVEN_ROOM_ID_WEST__LAB,
    .player_char_id = RAVEN_PLAYER_CHAR_ID_BUNNETTE,
    .player_suit_index = 0,
    .upgrades = 0,
    .collectables = { 0 },
    .flags = { 0 },
};
static const struct SAVEGAME test_savegame = {
    .room_id = RAVEN_ROOM_ID_TEST__TEST,
    .player_char_id = RAVEN_PLAYER_CHAR_ID_BUNNETTE,
    .player_suit_index = 0,
    .upgrades = 0,
    .collectables = { 0 },
    .flags = { 0 },
};

void game_state_init(void)
{
    memset(&game_state, 0, sizeof(struct GAME_STATE));

    msg_set_master_volume(0x30);
    game_state.mod.index = RAVEN_MOD_ID_BWV_106;
    game_state.mod.volume = 0;
}

static void enter_state_title(void)
{
    game_state.run_state = GAME_RUN_STATE_TITLE_SCREEN;
    game_state.menus.title_cur_item = 0xff;
}

static void enter_state_pause(void)
{
    game_state.run_state = GAME_RUN_STATE_PAUSED;
    game_state.menus.pause_cur_item = 0xff;
}

static void enter_state_room_transition(const struct RAVEN_ROOM_TRIGGER_INFO *door)
{
    game_state.run_state = GAME_RUN_STATE_ROOM_TRANSITION;
    game_state.room_transition.frame = 0;
    game_state.room_transition.src_room_id = game_state.room_id;
    game_state.room_transition.src_door_trigger_id = door->trigger_id;
    game_state.room_transition.dst_room_id = door->door.dest_room_index;
    game_state.room_transition.dst_door_trigger_id = door->door.dest_trigger_id;
    game_state.room_transition.player_x = game_state.player.x - door->x;
    game_state.room_transition.player_y = game_state.player.y - door->y;
}

static int clamp(int val, int min, int max) {
    if (val < min) return min;
    if (val > max) return max;
    return val;
}

const struct RAVEN_ROOM_TRIGGER_INFO *game_get_trigger_from_id(int room_id, int trigger_id)
{
    const struct RAVEN_ROOM *room = &raven_rooms[room_id];
    for (int i = 0; i < room->num_triggers; i++) {
        if (room->triggers[i].trigger_id == trigger_id) {
            return &room->triggers[i];
        }
    }
    return NULL;
}

const struct RAVEN_ROOM_TRIGGER_INFO *game_state_check_player_trigger(uint32_t trigger_type_flags)
{
    int p1_x = game_state.player.x;
    int p1_y = game_state.player.y;
    int p2_x = game_state.player.x + game_state.player.char_anim.anim->collision.w - 1;
    int p2_y = game_state.player.y + game_state.player.char_anim.anim->collision.h - 1;

    const struct RAVEN_ROOM *room = &raven_rooms[game_state.room_id];
    for (int tr_index = 0; tr_index < room->num_triggers; tr_index++) {
        const struct RAVEN_ROOM_TRIGGER_INFO *tr = &room->triggers[tr_index];
        if ((trigger_type_flags & (1 << tr->type)) == 0) {
            continue;
        }
        int tr_w = 0;
        int tr_h = 0;
        switch (tr->type) {
        case RAVEN_ROOM_TRIGGER_TYPE_GET_UPGRADE:
        case RAVEN_ROOM_TRIGGER_TYPE_GET_COLLECTABLE:
        case RAVEN_ROOM_TRIGGER_TYPE_GET_PICKUP:
            tr_w = 16;
            tr_h = 16;
            break;
        case RAVEN_ROOM_TRIGGER_TYPE_DOOR:
            tr_w = 16;
            tr_h = 64;
            break;
        case RAVEN_ROOM_TRIGGER_TYPE_WALL_BUTTON:
            tr_w = tr->wall_button.width;
            tr_h = tr->wall_button.height;
            break;
        case RAVEN_ROOM_TRIGGER_TYPE_DETECTOR_BUTTON:
            tr_w = tr->detector_button.width;
            tr_h = tr->detector_button.height;
            break;
        default:
            continue;
        }

        int t1_x = tr->x;
        int t2_x = tr->x + tr_w - 1;
        int t1_y = tr->y;
        int t2_y = tr->y + tr_h - 1;
        if (p1_x <= t2_x && t1_x <= p2_x && p1_y <= t2_y && t1_y <= p2_y) {
            return tr;
        }
    }
    return NULL;
}

static void limit_screen_scroll(void)
{
    int32_t screen_width = vga_screen.width;
    int32_t screen_height = vga_screen.height - GAME_HUD_HEIGHT;
    if (game_state.screen_x < 0) game_state.screen_x = 0;
    if (game_state.screen_y < 0) game_state.screen_y = 0;
    if (game_state.screen_x >= game_state.room_w - screen_width) game_state.screen_x = game_state.room_w - screen_width;
    if (game_state.screen_y >= game_state.room_h - screen_height) game_state.screen_y = game_state.room_h - screen_height;
}

static void screen_follow_action(void)
{
    int32_t screen_width = vga_screen.width;
    int32_t screen_height = vga_screen.height - GAME_HUD_HEIGHT;
    if (game_state.cutscene.enabled && game_state.darkness.enabled && game_state.darkness.enemy_index < game_state.num_enemies) {
        struct GAME_ENEMY *enemy = &game_state.enemies[game_state.darkness.enemy_index];
        int offset_x = (enemy->direction == 0) ? game_state.darkness.offset_x : -game_state.darkness.offset_x;
        int x = enemy->x + enemy->anim.anim->collision.w/2 + (offset_x>>8);
        int y = enemy->y + enemy->anim.anim->collision.h/2 + (game_state.darkness.offset_y>>8);
        game_state.screen_x = x - screen_width/2;
        game_state.screen_y = y - screen_height/2;
    } else {
        struct GAME_PLAYER *pl = &game_state.player;
        const struct RAVEN_SPRITE_ANIMATION *anim = pl->char_anim.anim;
        game_state.screen_x = pl->x + anim->collision.w/2 - screen_width/2;
        game_state.screen_y = pl->y + anim->collision.h - 32 - screen_height/2;
    }
    limit_screen_scroll();
}

static int move_player_to_door_transition(void)
{
    const struct RAVEN_ROOM_TRIGGER_INFO *door = game_get_trigger_from_id(game_state.room_id,
                                                                          game_state.room_transition.dst_door_trigger_id);
    if (door == NULL) {
        return -1;
    }

    int tile_x = door->x / TILE_SIZE;
    int tile_y = door->y / TILE_SIZE;
    if (collision_get_room_tile_at(tile_x + 1, tile_y) == TILE_FX_FREE) {
        game_state.player.x = door->x + TILE_SIZE + 2;
        if (game_state.player_control.dx < 0) game_state.player_control.dx = 0;
    } else {
        game_state.player.x = door->x - 2 - game_state.player.char_anim.anim->collision.w;
        if (game_state.player_control.dx > 0) game_state.player_control.dx = 0;
    }
    game_state.player.y = door->y + game_state.room_transition.player_y;
    player_update_sprite_info();
    return 0;
}

static void load_room_tiles(const struct RAVEN_ROOM *room)
{
    game_state.room_w = 0;
    game_state.room_h = 0;
    game_state.room_tiles_w = 0;
    game_state.room_tiles_h = 0;
    for (int i = 0; i < room->num_maps; i++) {
        int w = room->maps[i].x + raven_maps[room->maps[i].map_index].w;
        int h = room->maps[i].y + raven_maps[room->maps[i].map_index].h;
        if (game_state.room_tiles_w < w) game_state.room_tiles_w = w;
        if (game_state.room_tiles_h < h) game_state.room_tiles_h = h;
        if (game_state.room_w < w*TILE_SIZE) game_state.room_w = w*TILE_SIZE;
        if (game_state.room_h < h*TILE_SIZE) game_state.room_h = h*TILE_SIZE;
    }

    memset(game_state.tiles, 0xff, sizeof(game_state.tiles));
    game_state.bg_tiles = &game_state.tiles[0*game_state.room_tiles_w*game_state.room_tiles_h];
    game_state.fg_tiles = &game_state.tiles[1*game_state.room_tiles_w*game_state.room_tiles_h];
    game_state.fx_tiles = &game_state.tiles[2*game_state.room_tiles_w*game_state.room_tiles_h];
    game_state.bb_tiles = &game_state.tiles[3*game_state.room_tiles_w*game_state.room_tiles_h];
    game_state.has_bb = false;

    // copy (bg, fg, fx) from all maps
    for (int i = 0; i < room->num_maps; i++) {
        const struct RAVEN_ROOM_MAP_INFO *room_map = &room->maps[i];
        const struct RAVEN_MAP *map = &raven_maps[room_map->map_index];

        int map_w = map->w;
        int map_h = map->h;
        int src_line = 0;
        int dst_line = game_state.room_tiles_w*room_map->y + room_map->x;
        const uint8_t *map_tiles = map->tiles;
        for (int y = 0; y < map_h; y++) {
            memcpy(game_state.fg_tiles + dst_line, map_tiles + 0*map_w*map_h + src_line, map_w);
            memcpy(game_state.bg_tiles + dst_line, map_tiles + 1*map_w*map_h + src_line, map_w);
            memcpy(game_state.fx_tiles + dst_line, map_tiles + 2*map_w*map_h + src_line, map_w);
            if (map->has_bb_layer) {
                memcpy(game_state.bb_tiles + dst_line, map_tiles + 3*map_w*map_h + src_line, map_w);
                game_state.has_bb = true;
            }
            src_line += map_w;
            dst_line += game_state.room_tiles_w;
        }
    }
}

static void load_room(uint32_t room_id)
{
    const struct RAVEN_ROOM *room = &raven_rooms[room_id];
    game_state.room_id = room_id;
    load_room_tiles(room);
    memset(&game_state.effect_bits[0], 0, sizeof(game_state.effect_bits));

    game_state.num_bullets = 0;
    game_state.num_effects = 0;
    game_state.num_enemies = 0;
    game_state.num_pickup_respawns = 0;

    // run room init
    const struct RAVEN_ROOM_SCRIPT *script_table = raven_room_script_table[room_id];
    if (script_table) {
        script_table->init(room_id);
        game_state.update_room = script_table->update;
    } else {
        default_room_init(room_id);
        game_state.update_room = default_room_update;
    }
}

static void apply_savegame(const struct SAVEGAME *savegame)
{
    game_state_init();
    player_init(savegame->player_char_id, savegame->player_suit_index);
    player_control_init();
    load_room(savegame->room_id);
    screen_follow_action();
    msg_mod_play(&raven_mods[game_state.mod.index], game_state.mod.volume>>4, true);
    game_state.run_state = GAME_RUN_STATE_RUNNING;
}

static void load_game(void)
{
    int ret = savegame_read(&tmp_savegame, 0);
    if (ret == 0) {
        apply_savegame(&tmp_savegame);
    }
    game_state.display.load_success = (ret == 0);
    game_state.display.msg_load_frames_left = 180;
}

static void save_game(void)
{
    memset(&tmp_savegame, 0, sizeof(struct SAVEGAME));
    tmp_savegame.room_id = game_state.room_id;
    int ret = savegame_write(&tmp_savegame, 0);
    game_state.display.save_success = (ret == 0);
    game_state.display.msg_save_frames_left = 180;
    game_state.display.msg_load_frames_left = 0;
}

static void process_gamepad_input(void)
{
    if (PAD_PRESSED(GAMEPAD_START)) {
        enter_state_pause();
        return;
    }

    if (PAD_HELD(GAMEPAD_L2) && PAD_HELD(GAMEPAD_R2)) {
        if (PAD_HELD(GAMEPAD_L1)) {
            game_state.mod.volume = (game_state.mod.volume > 1) ? game_state.mod.volume - 1 : 0;
            msg_mod_set_volume(game_state.mod.volume>>4);
        }
        if (PAD_HELD(GAMEPAD_R1)) {
            game_state.mod.volume = (game_state.mod.volume < 0x100) ? game_state.mod.volume + 1 : 0x100;
            msg_mod_set_volume(game_state.mod.volume>>4);
        }
        if (PAD_PRESSED(GAMEPAD_UP)) {
            game_state.mod.index = (game_state.mod.index+1) % RAVEN_MOD_COUNT;
            msg_mod_play(&raven_mods[game_state.mod.index], game_state.mod.volume>>4, true);
        }
        if (PAD_PRESSED(GAMEPAD_Y)) {
            msg_sfx_play_once(0, &raven_sfxs[0], 0x10, 0x3<<10);
        }
        if (PAD_PRESSED(GAMEPAD_X)) {
            game_state.display.show_perf = (game_state.display.show_perf + 1) % 5;
        }
        if (PAD_PRESSED(GAMEPAD_A)) {
            darkness_load_circle(40, 0, 0, -8);
            game_state.darkness.enemy_index = 0xffff; // follow player
            game_state.darkness.enabled = ! game_state.darkness.enabled;
        }
    }

    player_control_update();
}

static void check_room_triggers(void)
{
    uint32_t trigger_flags = ((1u<<RAVEN_ROOM_TRIGGER_TYPE_DOOR) |
                              (1u<<RAVEN_ROOM_TRIGGER_TYPE_GET_UPGRADE) |
                              (1u<<RAVEN_ROOM_TRIGGER_TYPE_GET_PICKUP) |
                              (1u<<RAVEN_ROOM_TRIGGER_TYPE_GET_COLLECTABLE) |
                              (1u<<RAVEN_ROOM_TRIGGER_TYPE_WALL_BUTTON) |
                              (1u<<RAVEN_ROOM_TRIGGER_TYPE_DETECTOR_BUTTON));
    const struct RAVEN_ROOM_TRIGGER_INFO *tr = game_state_check_player_trigger(trigger_flags);
    if (tr != NULL) {
        switch (tr->type) {
        case RAVEN_ROOM_TRIGGER_TYPE_DOOR:
            if (game_state_meets_flag_reqs(tr->door.req_flag_id, tr->door.deny_flag_id)) {
                enter_state_room_transition(tr);
            }
            break;

        case RAVEN_ROOM_TRIGGER_TYPE_GET_UPGRADE:
            if (game_state_meets_flag_reqs(tr->get_upgrade.req_flag_id, tr->get_upgrade.deny_flag_id) &&
                game_state_meets_effect_req(tr->get_upgrade.req_effect_id) &&
                tr->get_upgrade.get_upgrade_id != 0xffff) {
                game_state_set_upgrade(tr->get_upgrade.get_upgrade_id);
                if (tr->get_upgrade.set_effect_id != 0xffff) {
                    game_state_activate_effect(tr->get_upgrade.set_effect_id, false);
                }
            }
            break;

        case RAVEN_ROOM_TRIGGER_TYPE_GET_COLLECTABLE:
            if (game_state_meets_flag_reqs(tr->get_collectable.req_flag_id, tr->get_collectable.deny_flag_id) &&
                game_state_meets_effect_req(tr->get_collectable.req_effect_id) &&
                tr->get_collectable.get_collectable_id != 0xffff &&
                ! game_state_has_collectable(tr->get_collectable.get_collectable_id)) {
                if (tr->get_collectable.interact_prompt_id != 0xffff) {
                    uint16_t sprite_index = raven_table_collectables[tr->get_collectable.get_collectable_id].sprite_index;
                    const struct VGA_IMAGE *sprite = &raven_sprites[sprite_index];
                    game_state.prompt.x = tr->x + sprite->width / 2;
                    game_state.prompt.y = tr->y;
                    game_state.prompt.text = raven_table_interact_prompts[tr->get_collectable.interact_prompt_id];
                }
                if (PAD_PRESSED(GAMEPAD_X) && ! PAD_HELD(GAMEPAD_L1)) {
                    game_state_set_collectable(tr->get_collectable.get_collectable_id);
                    if (tr->get_collectable.set_effect_id != 0xffff) {
                        game_state_activate_effect(tr->get_collectable.set_effect_id, false);
                    }
                }
            }
            break;

        case RAVEN_ROOM_TRIGGER_TYPE_GET_PICKUP:
            if (game_state_meets_flag_reqs(tr->get_pickup.req_flag_id, tr->get_pickup.deny_flag_id) &&
                game_state_meets_effect_req(tr->get_pickup.req_effect_id) &&
                tr->get_pickup.get_pickup_id != 0xffff &&
                game_state_is_pickup_trigger_enabled(tr->trigger_id)) {
                game_state_disable_pickup_trigger(tr->trigger_id, tr->get_pickup.respawn_delay);
                if (tr->get_pickup.set_effect_id != 0xffff) {
                    game_state_activate_effect(tr->get_pickup.set_effect_id, false);
                }
                struct GAME_PLAYER *pl = &game_state.player;
                if (tr->get_pickup.get_pickup_id == pl->player_char->health_pickup_id) {
                    pl->health = clamp(pl->health + tr->get_pickup.value, 0, pl->max_health);
                } else {
                    for (int weapon_index = 0; weapon_index < pl->player_char->num_weapons; weapon_index++) {
                        if (tr->get_pickup.get_pickup_id == pl->player_char->weapons[weapon_index].ammo_pickup_id) {
                            pl->ammo[weapon_index] = clamp(pl->ammo[weapon_index] + tr->get_pickup.value, 0, 0xffff);
                        }
                    }
                }
            }
            break;

        case RAVEN_ROOM_TRIGGER_TYPE_DETECTOR_BUTTON:
            if (! game_state_has_effect(tr->detector_button.set_effect_id)) {
                int req_ok = (game_state_meets_flag_reqs(tr->detector_button.req_flag_id, tr->detector_button.deny_flag_id) &&
                              game_state_meets_effect_req(tr->detector_button.req_effect_id));
                if (req_ok && tr->detector_button.set_effect_id != 0xffff) {
                    game_state_activate_effect(tr->detector_button.set_effect_id, false);
                }
            }
            break;

        case RAVEN_ROOM_TRIGGER_TYPE_WALL_BUTTON:
            if (! game_state_has_effect(tr->wall_button.set_effect_id)) {
                int req_ok = (game_state_meets_flag_reqs(tr->wall_button.req_flag_id, tr->wall_button.deny_flag_id) &&
                              game_state_meets_effect_req(tr->wall_button.req_effect_id));
                if (req_ok) {
                    if (tr->wall_button.interact_prompt_id != 0xffff) {
                        game_state.prompt.x = tr->x + tr->wall_button.width/2;
                        game_state.prompt.y = tr->y;
                        game_state.prompt.text = raven_table_interact_prompts[tr->wall_button.interact_prompt_id];
                    }
                    if (PAD_PRESSED(GAMEPAD_X) && ! PAD_HELD(GAMEPAD_L1)) {
                        if (tr->wall_button.set_effect_id != 0xffff) {
                            game_state_activate_effect(tr->wall_button.set_effect_id, false);
                        }
                    }
                } else if (tr->wall_button.deny_prompt_id != 0xffff) {
                    game_state.prompt.x = tr->x + tr->wall_button.width/2;
                    game_state.prompt.y = tr->y;
                    game_state.prompt.text = raven_table_interact_prompts[tr->wall_button.deny_prompt_id];
                }
            }
            break;
        }
    }
}

static void update_game_state(void)
{
    game_state.game_frame_counter++;
    game_state.prompt.text = NULL;

    // advance message display timers
    if (game_state.display.msg_mod_event_frames_left > 0) game_state.display.msg_mod_event_frames_left--;
    if (game_state.display.msg_load_frames_left > 0) game_state.display.msg_load_frames_left--;
    if (game_state.display.msg_save_frames_left > 0) game_state.display.msg_save_frames_left--;

    // update character
    struct GAME_PLAYER *pl = &game_state.player;
    player_update();
    if (pl->shoot_now && pl->weapon_index != 0xff) {
        pl->shoot_now = 0;
        const struct RAVEN_PLAYER_CHAR_WEAPON *weapon = &pl->player_char->weapons[pl->weapon_index];
        if (weapon->ammo_pickup_id == 0xffff || pl->ammo[pl->weapon_index] > 0) {
            if (pl->ammo[pl->weapon_index] > 0) pl->ammo[pl->weapon_index]--;
            bullet_spawn(pl->weapon_index);
        }
    }

    screen_follow_action();

    // update room
    darkness_update();
    check_room_triggers();
    if (game_state.update_room) {
        game_state.update_room();
    }
}

static void process_mod_event(uint8_t chan, uint8_t event)
{
    game_state.mod.event_chan = chan;
    game_state.mod.event_data = event;
    game_state.display.msg_mod_event_frames_left = 60;
}

static void process_core_messages(void)
{
    uint32_t gamepad_last_state = gamepad_state.cur_state;
    gamepad_state.num_updates = 0;

    union CORE_MSG msg;
    while (core0_msg_try_recv(&msg)) {
        switch (msg.msg_header.type) {
        case CORE0_MSG_TYPE_MOD_EVENT:
            process_mod_event(msg.mod_event.chan, msg.mod_event.event);
            break;

        case CORE0_MSG_TYPE_JOY_STATE:
            gamepad_state.cur_state = msg.joy_state.cur;
            gamepad_state.last_state = gamepad_last_state;
            gamepad_state.num_updates++;
            break;

        default:
            printf("ERROR processing message: invalid messaged type %d\n", msg.msg_header.type);
            break;
        }
    }
}

static const struct RAVEN_MAP_TILE_CHANGE *get_map_tile_change(int map_index, int tile_change_index)
{
    const struct RAVEN_ROOM *room = &raven_rooms[game_state.room_id];
    if (map_index >= room->num_maps) return NULL;
    const struct RAVEN_MAP *map = &raven_maps[room->maps[map_index].map_index];
    if (tile_change_index >= map->num_tile_changes) return NULL;
    return &map->tile_changes[tile_change_index];
}

void game_state_activate_effect(uint32_t effect_id, bool aborting_cutscene)
{
    const struct RAVEN_ROOM *room = &raven_rooms[game_state.room_id];
    for (int tr_index = 0; tr_index < room->num_triggers; tr_index++) {
        const struct RAVEN_ROOM_TRIGGER_INFO *tr = &room->triggers[tr_index];
        switch (tr->type) {
        case RAVEN_ROOM_TRIGGER_TYPE_UNBLOCK_TILES:
            if (tr->unblock_tiles.on_effect_id == effect_id) {
                int xs = clamp(tr->x / TILE_SIZE, 0, game_state.room_tiles_w-1);
                int ys = clamp(tr->y / TILE_SIZE, 0, game_state.room_tiles_h-1);
                int xe = clamp((tr->x + tr->unblock_tiles.width - 1) / TILE_SIZE, 0, game_state.room_tiles_w-1);
                int ye = clamp((tr->y + tr->unblock_tiles.height - 1) / TILE_SIZE, 0, game_state.room_tiles_h-1);
                for (int y = ys; y <= ye; y++) {
                    for (int x = xs; x <= xe; x++) {
                        game_state.fx_tiles[game_state.room_tiles_w*y + x] |= 0x0f;
                    }
                }
            }
            break;

        case RAVEN_ROOM_TRIGGER_TYPE_CHANGE_TILES:
            if (tr->change_tiles.on_effect_id == effect_id) {
                const struct RAVEN_MAP_TILE_CHANGE *change = get_map_tile_change(tr->change_tiles.map_index,
                                                                                 tr->change_tiles.tile_change_index);
                if (change != NULL) {
                    int xs = tr->x / TILE_SIZE;
                    int ys = tr->y / TILE_SIZE;
                    uint8_t *tiles;
                    switch (tr->change_tiles.map_layer) {
                    case 0:  tiles = game_state.bb_tiles; break;
                    case 1:  tiles = game_state.bg_tiles; break;
                    default: tiles = game_state.fg_tiles; break;
                    }
                    int bit_index = 0;
                    const uint8_t *change_tile = change->tiles;
                    for (int y = 0; y < change->h; y++) {
                        for (int x = 0; x < change->w; x++) {
                            int bit = change->tile_bitmap[bit_index / 32] & (1 << (bit_index % 32));
                            if (bit) {
                                if (x+xs >= 0 && x+xs < game_state.room_tiles_w && y+ys >= 0 && y+ys < game_state.room_tiles_h) {
                                    tiles[game_state.room_tiles_w*(y+ys) + x+xs] = *change_tile;
                                }
                                change_tile++;
                            }
                            bit_index++;
                        }
                    }
                }
            }
            break;

        case RAVEN_ROOM_TRIGGER_TYPE_DISABLE_ANIMATION:
            if (tr->disable_animation.on_effect_id == effect_id) {
                int xs = clamp(tr->x / TILE_SIZE, 0, game_state.room_tiles_w-1);
                int ys = clamp(tr->y / TILE_SIZE, 0, game_state.room_tiles_h-1);
                int xe = clamp((tr->x + tr->disable_animation.width - 1) / TILE_SIZE, 0, game_state.room_tiles_w-1);
                int ye = clamp((tr->y + tr->disable_animation.height - 1) / TILE_SIZE, 0, game_state.room_tiles_h-1);
                for (int y = ys; y <= ye; y++) {
                    for (int x = xs; x <= xe; x++) {
                        game_state.fx_tiles[game_state.room_tiles_w*y + x] |= 0xf0;
                    }
                }
            }
            break;

        case RAVEN_ROOM_TRIGGER_TYPE_ENEMY_SPAWN:
            if (tr->enemy_spawn.on_effect_id == effect_id &&
                game_state_meets_flag_reqs(tr->enemy_spawn.req_flag_id, tr->enemy_spawn.deny_flag_id) &&
                game_state.num_enemies < GAME_STATE_MAX_ENEMIES) {
                int enemy_index = game_state.num_enemies++;
                enemy_init(enemy_index, tr);
            }
            break;

        case RAVEN_ROOM_TRIGGER_TYPE_REMOVE_ENEMY:
            if (tr->remove_enemy.on_effect_id == effect_id) {
                enemy_remove_by_num(tr->remove_enemy.enemy_num);
            }
            break;

        case RAVEN_ROOM_TRIGGER_TYPE_PLAY_CUTSCENE:
            if ((! aborting_cutscene) &&
                tr->play_cutscene.on_effect_id == effect_id &&
                game_state_meets_flag_reqs(tr->play_cutscene.req_flag_id, tr->play_cutscene.deny_flag_id)) {
                game_state.cutscene.cutscene_index = tr->play_cutscene.cutscene_index;
                game_state.cutscene.action_index = 0;
                game_state.cutscene.action_frame = 0;
                game_state.cutscene.enabled = true;
            }
            break;

        case RAVEN_ROOM_TRIGGER_TYPE_PLAY_ANIMATION:
            if ((! aborting_cutscene) && tr->play_animation.on_effect_id == effect_id) {
                const struct RAVEN_SPRITE_ANIMATION *anim = &raven_sprite_animations[tr->play_animation.anim_index];
                effect_spawn_animation(tr->x, tr->y,
                                       tr->play_animation.direction,
                                       tr->play_animation.layer,
                                       tr->play_animation.anim_num,
                                       tr->play_animation.set_effect_id,
                                       anim);
            }
            break;

        case RAVEN_ROOM_TRIGGER_TYPE_STOP_ANIMATION:
            if (tr->stop_animation.on_effect_id == effect_id) {
                effect_remove_by_effect_num(tr->stop_animation.anim_num);
            }
            break;

        case RAVEN_ROOM_TRIGGER_TYPE_PLAY_SFX:
            if ((! aborting_cutscene) && tr->play_sfx.on_effect_id == effect_id) {
                const struct RAVEN_SFX *sfx = &raven_sfxs[tr->play_sfx.sfx_index];
                if (tr->play_sfx.loop) {
                    msg_sfx_play_loop(tr->play_sfx.sfx_id, sfx, tr->play_sfx.volume, tr->play_sfx.pitch_shift);
                } else {
                    msg_sfx_play_once(tr->play_sfx.sfx_id, sfx, tr->play_sfx.volume, tr->play_sfx.pitch_shift);
                }
            }
            break;

        case RAVEN_ROOM_TRIGGER_TYPE_STOP_SFX:
            if (tr->play_sfx.on_effect_id == effect_id) {
                msg_sfx_stop(tr->play_sfx.sfx_id);
            }
            break;

        case RAVEN_ROOM_TRIGGER_TYPE_SET_EFFECT:
            if (tr->set_effect.on_effect_id == effect_id &&
                tr->set_effect.set_effect_id != 0xffff &&
                game_state_meets_flag_reqs(tr->set_effect.req_flag_id, tr->set_effect.deny_flag_id) &&
                game_state_meets_upgrade_req(tr->set_effect.req_upgrade_id) &&
                game_state_meets_collectable_req(tr->set_effect.req_collectable_id)) {
                game_state_activate_effect(tr->set_effect.set_effect_id, false);
            }
            break;

        case RAVEN_ROOM_TRIGGER_TYPE_SET_FLAG:
            if (tr->set_flag.on_effect_id == effect_id && tr->set_flag.set_flag_id != 0xffff) {
                game_state_set_flag(tr->set_flag.set_flag_id);
            }
            break;
        }
    }

    game_state_set_effect(effect_id);
}

void game_update_animation(struct GAME_ANIMATION *anim, int x, int y, int direction)
{
    const struct RAVEN_SPRITE_ANIMATION_LOOP *loop = &anim->anim->loops[anim->loop];
    int loop_frame = anim->frame >> 8;
    if (loop_frame >= loop->length) {
        if (loop->dont_loop && loop->length > 0) {
            loop_frame = loop->length - 1;
            anim->frame = (loop_frame << 8) + 0xff;
        } else {
            loop_frame = 0;
            anim->frame &= 0xff;  // keep fractional part only
        }
    }
    anim->sprite_frame = anim->anim->frame_indices[loop->offset + loop_frame];
    if (direction == RAVEN_DIR_LEFT) {
        anim->sprite_frame += anim->sprite->num_frames/2;
        anim->sprite_x = x - (anim->sprite->width - (anim->anim->collision.x + anim->anim->collision.w));
        anim->sprite_y = y - anim->anim->collision.y;
    } else {
        anim->sprite_x = x - anim->anim->collision.x;
        anim->sprite_y = y - anim->anim->collision.y;
    }
}

bool game_check_enemies_player_collision(void)
{
    struct GAME_PLAYER *pl = &game_state.player;
    if (pl->hit_frames_left != 0) {
        return false;
    }

    struct COLLISION_RECT rect = {
        .x = pl->x,
        .y = pl->y,
        .w = pl->char_anim.anim->collision.w,
        .h = pl->char_anim.anim->collision.h,
    };
    int x_start = pl->x >> 12;
    int x_end = (pl->x + pl->char_anim.anim->collision.w) >> 12;
    if (x_start < 0) x_start = 0; else if (x_start >= 32) x_start = 31;
    if (x_end   < 0) x_end   = 0; else if (x_end   >= 32) x_end   = 31;
    uint32_t player_collision_bits = (1<<x_start) | (1<<x_end);

    for (int ei = 0; ei < game_state.num_enemies; ei++) {
        if ((game_state.enemy_collision_bits[ei] & player_collision_bits) != 0) {
            struct GAME_ENEMY *enemy = &game_state.enemies[ei];
            struct COLLISION_RECT enemy_rect = {
                .x = enemy->x,
                .y = enemy->y,
                .w = enemy->anim.anim->collision.w,
                .h = enemy->anim.anim->collision.h,
            };
            if (collision_rects_intersect(&rect, &enemy_rect)) {
                const struct RAVEN_ENEMY *raven_enemy = &raven_enemies[enemy->enemy_index];
                int new_health = pl->health - raven_enemy->damage1;
                pl->health = (new_health < 0) ? 0 : new_health;
                pl->hit_frames_left = GAME_PLAYER_HIT_FRAMES_TOTAL;
                return true;
            }
        }
    }
    return false;
}

void game_state_place_player_on_spawn(void)
{
    const struct RAVEN_ROOM *room = &raven_rooms[game_state.room_id];
    for (int t = 0; t < room->num_triggers; t++) {
        const struct RAVEN_ROOM_TRIGGER_INFO *tr = &room->triggers[t];
        switch (tr->type) {
        case RAVEN_ROOM_TRIGGER_TYPE_PLAYER_SPAWN:
            game_state.player.x = tr->x + (4*TILE_SIZE - game_state.player.char_anim.anim->collision.w) / 2;
            game_state.player.y = tr->y + 4*TILE_SIZE - game_state.player.char_anim.anim->collision.h;
            game_state.player.direction = tr->player_spawn.direction;
            break;
        }
    }
}

void game_state_setup_pickup_respawns(void)
{
    game_state.num_pickup_respawns = 0;

    const struct RAVEN_ROOM *room = &raven_rooms[game_state.room_id];
    for (int t = 0; t < room->num_triggers; t++) {
        if (game_state.num_pickup_respawns >= GAME_STATE_MAX_ROOM_PICKUPS) { break; }

        const struct RAVEN_ROOM_TRIGGER_INFO *tr = &room->triggers[t];
        if (tr->type == RAVEN_ROOM_TRIGGER_TYPE_GET_PICKUP) {
            struct GAME_PICKUP_RESPAWN *respawn = &game_state.pickup_respawn[game_state.num_pickup_respawns++];
            respawn->trigger_id = tr->trigger_id;
            respawn->delay = 0;
        }
    }
}

void game_state_activate_load_room_effects(void)
{
    const struct RAVEN_ROOM *room = &raven_rooms[game_state.room_id];
    for (int tr_index = 0; tr_index < room->num_triggers; tr_index++) {
        const struct RAVEN_ROOM_TRIGGER_INFO *tr = &room->triggers[tr_index];
        if (tr->type == RAVEN_ROOM_TRIGGER_TYPE_ON_LOAD_ROOM &&
            tr->on_load_room.set_effect_id != 0xffff &&
            game_state_meets_flag_reqs(tr->on_load_room.req_flag_id, tr->on_load_room.deny_flag_id)) {
            game_state_activate_effect(tr->on_load_room.set_effect_id, false);
        }
    }
}

void game_state_spawn_load_room_enemies(void)
{
    const struct RAVEN_ROOM *room = &raven_rooms[game_state.room_id];
    for (int tr_index = 0; tr_index < room->num_triggers; tr_index++) {
        const struct RAVEN_ROOM_TRIGGER_INFO *tr = &room->triggers[tr_index];
        if (tr->type == RAVEN_ROOM_TRIGGER_TYPE_ENEMY_SPAWN && game_state.num_enemies < GAME_STATE_MAX_ENEMIES) {
            int has_requirements =
                tr->enemy_spawn.on_effect_id == 0xffff &&
                game_state_meets_flag_reqs(tr->enemy_spawn.req_flag_id, tr->enemy_spawn.deny_flag_id);
            if (has_requirements) {
                int enemy_index = game_state.num_enemies++;
                enemy_init(enemy_index, tr);
            }
        }
    }
}

static void count_fps(void)
{
    static uint32_t last_millis;
    static uint16_t frame_count;

    uint32_t cur_millis = to_ms_since_boot(get_absolute_time());
    if (cur_millis/1000 != last_millis/1000) {
        game_state.fps_count = frame_count;
        frame_count = 1;
    } else {
        frame_count++;
    }
    last_millis = cur_millis;
}

static void blink_led(void)
{
    if (game_state.led.frames-- <= 0) {
        game_state.led.frames = 15;
        game_state.led.state = !game_state.led.state;
        gpio_put(LED_PIN, game_state.led.state);
    }
}

static void run_perf_fake_render(void)
{
    RUN_PERF(room_bg_us);
    RUN_PERF(player_us);
    RUN_PERF(enemies_us);
    RUN_PERF(room_fg_us);
}

static void advance_room_transition(void)
{
#define FADE_OUT_FRAMES 16
#define BLACKOUT_FRAMES 8
#define FADE_IN_FRAMES  16
#define START_FADE_OUT  0
#define END_FADE_OUT    (START_FADE_OUT+FADE_OUT_FRAMES-1)
#define START_BLACKOUT  (END_FADE_OUT+1)
#define END_BLACKOUT    (START_BLACKOUT+BLACKOUT_FRAMES-1)
#define START_FADE_IN   (END_BLACKOUT+1)
#define END_FADE_IN     (START_FADE_IN+FADE_IN_FRAMES)
#define END_TRANSITION  (END_FADE_IN+1)
    if (game_state.room_transition.frame <= START_FADE_OUT) {
        // render and capture exiting old room
        RUN_PERF(update_us);
        screen_render();
        screen_save_to_scratch(0);
    } else if (game_state.room_transition.frame <= END_FADE_OUT) {
        // render fade out [2, 1]
        RUN_PERF(update_us);
        run_perf_fake_render();
        screen_fade_from_scratch(2 - (game_state.room_transition.frame-START_FADE_OUT) / (FADE_OUT_FRAMES/2));
        RUN_PERF(render_us);
    } else if (game_state.room_transition.frame <= END_BLACKOUT) {
        // render black screen [0]
        RUN_PERF(update_us);
        screen_fade_from_scratch(0);
        RUN_PERF(render_us);
    } else if (game_state.room_transition.frame <= START_FADE_IN) {
        // render and capture entering new room
        load_room(game_state.room_transition.dst_room_id);
        move_player_to_door_transition();
        screen_follow_action();
        RUN_PERF(update_us);
        screen_render();
        screen_save_to_scratch(1);
    } else if (game_state.room_transition.frame <= END_FADE_IN) {
        // render fade in [1, 2]
        RUN_PERF(update_us);
        run_perf_fake_render();
        screen_fade_from_scratch(1 + (game_state.room_transition.frame-START_FADE_IN) / (FADE_IN_FRAMES/2));
        RUN_PERF(render_us);
    } else {
        RUN_PERF(update_us);
        run_perf_fake_render();
        RUN_PERF(render_us);
    }

    if (++game_state.room_transition.frame >= END_TRANSITION) {
        // end door transition (current frame will be the last)
        game_state.run_state = GAME_RUN_STATE_RUNNING;
    }
}

static void advance_title_screen(void)
{
    if (game_state.menus.title_cur_item == 0xff) {
        game_state.menus.title_cur_item = 0;
        game_state.menus.frame = 0;
    }

    if (menu_control(&game_state.menus.title_cur_item, GAME_MENU_TITLE)) {
        game_state.run_state = GAME_RUN_STATE_RUNNING;
        switch (game_state.menus.title_cur_item) {
        case 0: apply_savegame(&new_savegame); break;
        case 1: load_game(); break;
        case 2: apply_savegame(&test_savegame); break;
        }
    }

    RUN_PERF(update_us);
    run_perf_fake_render();
    screen_render_title();
}

static void advance_pause_screen(void)
{
    if (game_state.menus.pause_cur_item == 0xff) {
        game_state.menus.pause_cur_item = 0;
        RUN_PERF(update_us);
        screen_render();
        screen_fade(2);
        screen_save_to_scratch(0);
        return;
    }

    if (PAD_PRESSED(GAMEPAD_START)) {
        game_state.run_state = GAME_RUN_STATE_RUNNING;
    }

    if (menu_control(&game_state.menus.pause_cur_item, GAME_MENU_PAUSE)) {
        game_state.run_state = GAME_RUN_STATE_RUNNING;
        switch (game_state.menus.pause_cur_item) {
        case 0: break; // continue game
        case 1: load_game(); break;
        case 2: save_game(); break;
        case 3: enter_state_title(); break;
        }
    }

    RUN_PERF(update_us);
    run_perf_fake_render();
    screen_render_pause();
}

static void advance_game_state(void)
{
    if (game_state.cutscene.enabled) {
        cutscene_advance();
        if (PAD_PRESSED(GAMEPAD_START)) {
            cutscene_abort();
        }
    } else {
        process_gamepad_input();
    }
    update_game_state();
    RUN_PERF(update_us);

    screen_render();
}

void game_main_loop(void)
{
    apply_savegame(&new_savegame);

    while (true) {
        game_state.frame_counter++;
        RUN_PERF_START();

        // process core 1 messages
        process_core_messages();
        count_fps();
        blink_led();

        // advance game state
        switch (game_state.run_state) {
        case GAME_RUN_STATE_RUNNING: advance_game_state(); break;
        case GAME_RUN_STATE_PAUSED: advance_pause_screen(); break;
        case GAME_RUN_STATE_ROOM_TRANSITION: advance_room_transition(); break;
        case GAME_RUN_STATE_TITLE_SCREEN: advance_title_screen(); break;
        }

        vga_swap_buffers(true);
        RUN_PERF(vsync_us);
    }
}
