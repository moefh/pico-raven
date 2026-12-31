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
#include "run.h"
#include "player.h"
#include "enemy.h"
#include "bullet.h"
#include "anim_effect.h"
#include "cutscene.h"
#include "collision.h"
#include "menu.h"
#include "savegame.h"
#include "gamepad.h"
#include "render/perf.h"
#include "render/screen.h"
#include "rooms/default.h"

struct GAME_STATE game_state;
struct GAMEPAD_STATE gamepad_state;
struct GAME_SETTINGS game_settings;
struct DEBUG_STATE debug_state;

static struct SAVEGAME tmp_savegame;
static const struct SAVEGAME new_savegame = {
    .room_id = RAVEN_GAME_START_ROOM_ID,
    .player_char_id = RAVEN_GAME_START_PLAYER_CHAR_ID,
    .player_suit_index = 0,
    .upgrades = 0,
    .collectables = { 0 },
    .flags = { 0 },
};
static const struct SAVEGAME test_savegame = {
    .room_id = RAVEN_ROOM_ID_TEST__HUB,
    .player_char_id = RAVEN_GAME_START_PLAYER_CHAR_ID,
    .player_suit_index = 0,
    .upgrades = 0,
    .collectables = { 0 },
    .flags = { 0 },
};

// =======================================================================
// === INTERNAL FUNCTIONS ================================================
// =======================================================================

static void game_state_init(void)
{
    memset(&game_state, 0, sizeof(struct GAME_STATE));

    msg_set_master_volume(game_settings.master_volume);
    game_state.mod.event_chan = 0xffff;
}

static void game_settings_init(void)
{
    game_settings.master_volume = 0x80;
    game_settings.sfx_volume = 0x80;
    game_settings.mod_volume = 0x40;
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
        game_state.player.direction = RAVEN_DIR_RIGHT;
        game_state.player.x = door->x + TILE_SIZE + 2;
        if (game_state.player_control.dx < 0) game_state.player_control.dx = 0;
    } else {
        game_state.player.direction = RAVEN_DIR_LEFT;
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
    bool has_bb = false;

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
                has_bb = true;
            }
            src_line += map_w;
            dst_line += game_state.room_tiles_w;
        }
    }

    if (! has_bb) {
        game_state.bb_tiles = NULL;
    }
}

static void load_room(uint32_t room_id)
{
    const struct RAVEN_ROOM *room = &raven_rooms[room_id];
    game_state.room_id = room_id;
    load_room_tiles(room);
    memset(&game_state.effect_bits[0], 0, sizeof(game_state.effect_bits));

    game_state.num_room_timers = 0;
    game_state.num_bullets = 0;
    game_state.num_anim_effects = 0;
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
    game_state_follow_action();
}

static void load_game(void)
{
    int ret = savegame_read(&tmp_savegame, 0);
    if (ret == 0) {
        apply_savegame(&tmp_savegame);
    }
}

static void save_game(void)
{
    memset(&tmp_savegame, 0, sizeof(struct SAVEGAME));
    tmp_savegame.room_id = game_state.room_id;
    savegame_write(&tmp_savegame, 0);
}

static void process_gamepad_input(void)
{
    if (PAD_HELD(GAMEPAD_L2) && PAD_HELD(GAMEPAD_R2)) {
        if (PAD_HELD(GAMEPAD_L1)) {
            game_settings.master_volume = (game_settings.master_volume>1) ? game_settings.master_volume-1 : 0;
            msg_set_master_volume(game_settings.master_volume);
        }
        if (PAD_HELD(GAMEPAD_R1)) {
            game_settings.master_volume = (game_settings.master_volume<0x100) ? game_settings.master_volume+1 : 0x100;
            msg_set_master_volume(game_settings.master_volume);
        }
        if (PAD_PRESSED(GAMEPAD_X)) {
            debug_state.display.show_perf = (debug_state.display.show_perf + 1) % 5;
        }
        if (PAD_PRESSED(GAMEPAD_A)) {
            darkness_load_circle(40, 0, 0, -8);
            game_state.darkness.enemy_index = 0xffff; // follow player
            game_state.darkness.enabled = ! game_state.darkness.enabled;
        }
    }
}

static void process_mod_event(uint8_t chan, uint8_t event)
{
    game_state.mod.event_chan = chan;
    game_state.mod.event_data = event;
    debug_state.display.msg_mod_event_frames_left = 60;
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

// =======================================================================
// === PUBLIC FUNCTIONS ==================================================
// =======================================================================

static void limit_screen_scroll(void)
{
    int32_t screen_width = vga_screen.width;
    int32_t screen_height = vga_screen.height - GAME_HUD_HEIGHT;
    if (game_state.screen_x < 0) game_state.screen_x = 0;
    if (game_state.screen_y < 0) game_state.screen_y = 0;
    if (game_state.screen_x > game_state.room_w - screen_width) game_state.screen_x = game_state.room_w - screen_width;
    if (game_state.screen_y > game_state.room_h - screen_height) game_state.screen_y = game_state.room_h - screen_height;
}

void game_state_follow_action(void)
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
        game_state.screen_y = pl->y + anim->collision.h - 24 - screen_height/2;
    }
    limit_screen_scroll();
}

void game_play_sfx(const struct RAVEN_SFX *sfx, int sfx_id, int volume, int pitch_shift, bool loop)
{
    volume = (volume * game_settings.sfx_volume) >> 8;
    if (loop) {
        msg_sfx_play_loop(sfx_id, sfx, volume, pitch_shift);
    } else {
        msg_sfx_play_once(sfx_id, sfx, volume, pitch_shift);
    }
}

void game_stop_sfx(int sfx_id)
{
    msg_sfx_stop(sfx_id);
}

void game_play_mod(int mod_index, uint16_t volume, bool loop)
{
    game_state.mod.mod_index = mod_index;
    game_state.mod.volume = volume;
    game_state.mod.loop = loop;
    game_state.mod.paused = false;

    const struct RAVEN_MOD_DATA *mod = &raven_mods[mod_index];
    int msg_volume = (volume * game_settings.mod_volume) >> 8;
    msg_mod_play(mod, msg_volume, loop);
}

void game_update_mod(uint16_t volume, bool loop, bool paused)
{
    game_state.mod.volume = volume;
    game_state.mod.loop = loop;
    game_state.mod.paused = paused;

    int msg_volume = (volume * game_settings.mod_volume) >> 8;
    msg_mod_set_state(msg_volume, loop, paused);
}

void game_stop_mod(void)
{
    msg_mod_stop();
}

// =======================================================================
// === RUN STATES ========================================================
// =======================================================================

void game_state_enter_title(bool fade_out)
{
    game_state.title.cur_item = 0;
    game_state.title.frame = 0;
    if (fade_out) {
        game_state_enter_fade_out(GAME_RUN_STATE_TITLE, 0xff);
    } else {
        game_state.next_run_state = GAME_RUN_STATE_TITLE;
    }
}

static void update_title(void)
{
    if (game_state.title.frame == 0) {
        game_state.title.frame = 1;
        if (RAVEN_GAME_START_TITLE_MOD_DATA_ID != 0xffff) {
            game_play_mod(RAVEN_GAME_START_TITLE_MOD_DATA_ID, 1<<8, true);
        } else if (! game_state.mod.paused) {
            // no title song, pause mod if not paused
            game_update_mod(game_state.mod.volume, game_state.mod.loop, true);
        }
    }

    if (menu_control(&game_state.title.cur_item, GAME_MENU_TITLE)) {
        msg_mod_stop();
        switch (game_state.title.cur_item) {
        case 0:
            apply_savegame(&new_savegame);
            game_state_enter_game_run(true);
            break;
        case 1:
            game_state_enter_load(true);
            break;
        case 2:
            apply_savegame(&test_savegame);
            game_state_enter_game_run(true);
            break;
        }
    }
}

void game_state_enter_game_run(bool is_new_room)
{
    if (is_new_room) {
        game_state_enter_fade_in(GAME_RUN_STATE_GAME_RUN);
    } else {
        game_state.next_run_state = GAME_RUN_STATE_GAME_RUN;
    }
}

static void update_game_run(void)
{
    run_game();
}

void game_state_enter_pause(void)
{
    game_state.next_run_state = GAME_RUN_STATE_PAUSE;
    game_state.after_render_action = GAME_AFTER_RENDER_ACTION_SAVE_TO_SCRATCH;
    game_state.pause.cur_item = 0;
}

static void update_pause(void)
{
    if (! game_state.mod.paused && game_state.mod.suspend_on_pause) {
        game_update_mod(game_state.mod.volume, game_state.mod.loop, true);
    }

    if (PAD_PRESSED(GAMEPAD_START)) {
        game_state_enter_game_run(false);
    }

    if (menu_control(&game_state.pause.cur_item, GAME_MENU_PAUSE)) {
        switch (game_state.pause.cur_item) {
        case 0: game_state_enter_game_run(false); break;
        case 1: game_state_enter_fade_out(GAME_RUN_STATE_LOAD, 0xff); break;
        case 2: save_game(); game_state_enter_game_run(false); break;
        case 3: game_state_enter_title(true); break;
        }
    }
}

void game_state_enter_fade_out(int next_run_state, int from_run_state)
{
    game_state.next_run_state = GAME_RUN_STATE_FADE_OUT;
    game_state.fade_out.frame = 0;
    game_state.render_run_state = from_run_state;
    game_state.after_render_action = GAME_AFTER_RENDER_ACTION_SAVE_TO_SCRATCH;
    game_state.fade_out.next_run_state = next_run_state;
}

static void update_fade_out(void)
{
    game_state.fade_out.frame++;
    if ((game_state.fade_out.frame + 1) / GAME_FADE_OUT_FRAMES_PER_SHADE >= 3) {
        game_state.next_run_state = game_state.fade_out.next_run_state;
    }
}

void game_state_enter_fade_in(int next_run_state)
{
    game_state.next_run_state = GAME_RUN_STATE_FADE_IN;
    game_state.fade_in.frame = 0;
    game_state.render_run_state = next_run_state;
    game_state.after_render_action = GAME_AFTER_RENDER_ACTION_SAVE_TO_SCRATCH_AND_CLEAR;
    game_state.fade_in.next_run_state = next_run_state;
}

static void update_fade_in(void)
{
    game_state.fade_in.frame++;
    if ((game_state.fade_in.frame + 1) / GAME_FADE_IN_FRAMES_PER_SHADE >= 2) {
        game_state.next_run_state = game_state.fade_in.next_run_state;
    }
}

void game_state_enter_room_transition(const struct RAVEN_ROOM_TRIGGER_INFO *door)
{
    game_state_enter_fade_out(GAME_RUN_STATE_ROOM_TRANSITION, 0xff);
    game_state.room_transition.frame = 0;
    game_state.room_transition.src_room_id = game_state.room_id;
    game_state.room_transition.src_door_trigger_id = door->trigger_id;
    game_state.room_transition.dst_room_id = door->door.dest_room_index;
    game_state.room_transition.dst_door_trigger_id = door->door.dest_trigger_id;
    game_state.room_transition.player_x = game_state.player.x - door->x;
    game_state.room_transition.player_y = game_state.player.y - door->y;
}

static void update_room_transition(void)
{
    load_room(game_state.room_transition.dst_room_id);
    move_player_to_door_transition();
    game_state_follow_action();

    game_state_enter_game_run(true);
}

void game_state_enter_load(bool fade_out)
{
    if (fade_out) {
        game_state_enter_fade_out(GAME_RUN_STATE_LOAD, 0xff);
    } else {
        game_state.next_run_state = GAME_RUN_STATE_LOAD;
    }
}

static void update_load(void)
{
    load_game();
    game_state_enter_game_run(true);
}

// =======================================================================
// === MAIN LOOP =========================================================
// =======================================================================

static void update_state(void)
{
    if (game_state.next_run_state != 0xff) {
        game_state.run_state = game_state.next_run_state;
        game_state.next_run_state = 0xff;
    }

    process_gamepad_input();

    switch (game_state.run_state) {
    case GAME_RUN_STATE_TITLE: update_title(); break;
    case GAME_RUN_STATE_LOAD: update_load(); break;
    case GAME_RUN_STATE_GAME_RUN: update_game_run(); break;
    case GAME_RUN_STATE_PAUSE: update_pause(); break;
    case GAME_RUN_STATE_ROOM_TRANSITION: update_room_transition(); break;
    case GAME_RUN_STATE_FADE_IN: update_fade_in(); break;
    case GAME_RUN_STATE_FADE_OUT: update_fade_out(); break;
    }
}

static void render_game(void)
{
    if (game_state.render_run_state != 0xff) {
        screen_render(game_state.render_run_state);
        game_state.render_run_state = 0xff;
    } else {
        screen_render(game_state.run_state);
    }

    switch (game_state.after_render_action) {
    case GAME_AFTER_RENDER_ACTION_CLEAR: vga_clear_screen(0); break;
    case GAME_AFTER_RENDER_ACTION_SAVE_TO_SCRATCH: screen_save_to_scratch(false); break;
    case GAME_AFTER_RENDER_ACTION_SAVE_TO_SCRATCH_AND_CLEAR: screen_save_to_scratch(true); break;
    }
    game_state.after_render_action = GAME_AFTER_RENDER_ACTION_NOTHING;
}

void game_main_loop(void)
{
    game_settings_init();
    msg_set_master_volume(game_settings.master_volume);
    game_state_enter_title(false);

    while (true) {
        game_state.frame_counter++;
        debug_state.last_perf = debug_state.perf;
        memset(&debug_state.perf, 0, sizeof(debug_state.perf));
        RUN_PERF_START();

        // receive core 1 messages
        process_core_messages();
        count_fps();
        blink_led();

        // update state
        update_state();
        RUN_PERF(update_us);

        // render
        render_game();
        perf_render();
        RUN_PERF(render_us);

        vga_swap_buffers(true);
        RUN_PERF(vsync_us);
        perf_update_history();
    }
}
