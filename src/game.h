#ifndef GAME_H_FILE
#define GAME_H_FILE

#include <stdint.h>
#include <stdbool.h>
#include "game_data.h"
#include "enemy.h"
#include "bullet.h"
#include "anim_effect.h"
#include "darkness.h"

#define GAME_STATE_MAX_ANIM_EFFECTS 32
#define GAME_STATE_MAX_BULLETS      32
#define GAME_STATE_MAX_ENEMIES      32
#define GAME_STATE_MAX_ROOM_PICKUPS 32
#define GAME_STATE_MAX_ROOM_TIMERS  32

#define GAME_STATE_MAX_UPGRADES      64
#define GAME_STATE_MAX_COLLECTABLES  256
#define GAME_STATE_MAX_FLAGS         256
#define GAME_STATE_MAX_EFFECTS       512

#define GAME_DARKNESS_MAX_ROWS 256
#define GAME_HUD_HEIGHT        32

#define GAME_FADE_IN_FRAMES_PER_SHADE  6
#define GAME_FADE_OUT_FRAMES_PER_SHADE 6

#define GAME_PLAYER_HIT_FRAMES_TOTAL 120
#define GAME_PLAYER_HIT_FRAMES_BLINK 114

enum GAME_RUN_STATE {
    GAME_RUN_STATE_TITLE,
    GAME_RUN_STATE_GAME_RUN,
    GAME_RUN_STATE_PAUSE,
    GAME_RUN_STATE_LOAD,
    GAME_RUN_STATE_ROOM_TRANSITION,
    GAME_RUN_STATE_FADE_OUT,
    GAME_RUN_STATE_FADE_IN,
};

enum GAME_AFTER_RENDER_ACTION {
    GAME_AFTER_RENDER_ACTION_NOTHING,
    GAME_AFTER_RENDER_ACTION_CLEAR,
    GAME_AFTER_RENDER_ACTION_SAVE_TO_SCRATCH,
    GAME_AFTER_RENDER_ACTION_SAVE_TO_SCRATCH_AND_CLEAR,
};

enum PLAYER_STATE {
    PLAYER_STATE_STAND,
    PLAYER_STATE_WALK,
    PLAYER_STATE_JUMP,
    PLAYER_STATE_FALL,
    PLAYER_STATE_FALL2,
    PLAYER_STATE_CROUCH,
    PLAYER_STATE_FLOAT,
    PLAYER_STATE_AWAKEN,
    PLAYER_STATE_LOOK,
    PLAYER_STATE_DEAD,
    PLAYER_NUM_STATES,
};

struct GAME_ANIMATION {
    const struct RAVEN_SPRITE_ANIMATION *anim;
    const struct VGA_IMAGE *sprite;
    uint16_t loop;
    uint16_t frame;  // 8.8 fixpoint
    int16_t sprite_x;
    int16_t sprite_y;
    uint8_t sprite_frame;
};

struct GAME_PLAYER_CONTROL {
    int32_t dx;  // 24.8 fixpoint
    int32_t dy;
};

struct GAME_PLAYER {
    const struct RAVEN_PLAYER_CHAR *player_char;
    int32_t x;
    int32_t y;
    uint16_t health;
    uint16_t max_health;
    uint16_t ammo[8];
    uint8_t suit_index;           // selected suit:   index into player_char->suits[]
    uint8_t suit_weapon_index;    // selected weapon: index into player_char->suits[suit_index]->weapon_indices[]
    uint8_t hit_frames_left;
    uint8_t state;
    uint8_t direction;
    uint8_t weapon_frames_left;
    uint8_t shoot_wait_frames;
    uint8_t weapon_index;         // shooting weapon: index into player_char->weapons[] or 0xff
    uint8_t shoot_now;
    uint8_t shadow_enabled;
    uint32_t last_shot_frame;
    struct GAME_ANIMATION char_anim;
    struct GAME_ANIMATION weapon_anim;
};

struct GAME_ENEMY_CONTROL {
    int8_t enemy_type;
    int16_t wait;
    int16_t dx;  // 8.8 fixpoint
    int16_t dy;
};

struct GAME_ENEMY {
    int32_t x;
    int32_t y;
    int8_t draw_off_x;        // offset when drawing
    int8_t draw_off_y;        // offset when drawing
    uint8_t state;
    uint8_t direction;
    uint8_t shadow_enabled;
    uint8_t hit_frames_left;
    uint16_t health;
    uint16_t enemy_num;
    uint16_t enemy_index;     // index for raven_enemies[]
    uint16_t effect_id_on_death;
    struct GAME_ANIMATION anim;
};

struct GAME_BULLET {
    int32_t x;   // 24.8 fixpoint
    int32_t y;   // 24.8 fixpoint
    int16_t dx;  // 8.8 fixpoint
    int16_t dy;  // 8.8 fixpoint
    uint8_t direction;
    uint8_t weapon_index;
    struct GAME_ANIMATION anim;
};

struct GAME_ANIM_EFFECT {
    int32_t x;
    int32_t y;
    uint8_t flags;
    uint8_t direction;
    uint8_t layer;
    uint16_t anim_num;
    uint16_t set_effect_id;
    struct GAME_ANIMATION anim;
};

struct GAME_STATE_LED {
    uint8_t frames;
    uint8_t state;
};

struct GAME_STATE_FADE_IN {
    uint8_t frame;
    uint8_t next_run_state;
};

struct GAME_STATE_FADE_OUT {
    uint8_t frame;
    uint8_t next_run_state;
};

struct GAME_STATE_ROOM_TRANSITION {
    uint32_t dst_room_id;
    uint32_t src_room_id;
    uint16_t dst_door_trigger_id;
    uint16_t src_door_trigger_id;
    uint16_t frame;    // transition frame
    int8_t player_x;   // relative to door
    int8_t player_y;   // relative to door
};

struct GAME_STATE_PAUSE {
    uint8_t cur_item;
};

struct GAME_STATE_TITLE {
    uint8_t cur_item;
    uint8_t palette[16];
    uint8_t frame;
};

struct GAME_STATE_MOD {
    uint16_t mod_index;  // raven_mods[]
    uint16_t volume;
    bool loop;
    bool paused;
    bool suspend_on_pause;
    uint16_t event_chan;
    uint16_t event_data;
};

struct GAME_PICKUP_RESPAWN {
    uint16_t trigger_id;
    uint16_t delay;  // 0 = still in room, 0xffff = no respawn, other = ticking down to respawn
};

struct GAME_TIMER {
    uint16_t frames_left;
    uint16_t set_effect_id;
};

struct GAME_PROMPT {
    int16_t x;
    int16_t y;
    const char *text;
};

struct GAME_CUTSCENE {
    bool enabled;
    uint16_t cutscene_index;
    uint16_t action_index;
    uint16_t action_frame;
};

struct GAME_DARKNESS_SHAPE {
    int num_rows;
    struct {
        int16_t xs;
        int16_t xe;
    } row[GAME_DARKNESS_MAX_ROWS];
};

struct GAME_DARKNESS {
    bool enabled;
    uint32_t radius;       // 24.8 fixpoint
    int16_t offset_x;      // 8.8 fixpoint
    int16_t offset_y;      // 8.8 fixpoint
    uint16_t fall_off;
    uint16_t enemy_index;  // index for game_state.enemies[] or 0xffff for player
    struct GAME_DARKNESS_SHAPE shape[3];
};

struct GAME_DARKNESS_CONTROL {
    bool enabled;

    int32_t delta_radius;      // 24.8 fixpoint
    uint32_t target_radius;    // 24.8 fixpoint
    int16_t delta_offset_x;    // 8.8 fixpoint
    int16_t delta_offset_y;    // 8.8 fixpoint
    int16_t target_offset_x;   // 8.8 fixpoint
    int16_t target_offset_y;   // 8.8 fixpoint
};

struct GAME_STATE {
    struct GAME_STATE_LED led;
    struct GAME_STATE_MOD mod;
    struct GAME_STATE_TITLE title;
    struct GAME_STATE_PAUSE pause;
    struct GAME_STATE_FADE_IN fade_in;
    struct GAME_STATE_FADE_OUT fade_out;
    struct GAME_STATE_ROOM_TRANSITION room_transition;

    int fps_count;
    uint32_t frame_counter;         // increases every vsync
    uint32_t game_frame_counter;    // increases every actual game frame (not while paused, fading, etc.)
    uint8_t run_state;              // GAME_RUN_STATE_xxx
    uint8_t render_run_state;       // if != 0xff, render this instead of run_state and save to scratch
    uint8_t after_render_action;    // GAME_RENDER_ACTION_xxx
    uint8_t next_run_state;         // if != 0xff, transition to this for the next frame

    void (*update_room)(void);

    int32_t room_id;
    int32_t room_w;
    int32_t room_h;
    int32_t screen_x;
    int32_t screen_y;

    bool hud_disabled;

    int32_t room_tiles_w;
    int32_t room_tiles_h;
    uint8_t *fg_tiles;
    uint8_t *bg_tiles;
    uint8_t *fx_tiles;
    uint8_t *bb_tiles;  // NULL if room has no bb tiles
    uint8_t tiles[0x10000];

    struct GAME_CUTSCENE cutscene;
    struct GAME_DARKNESS darkness;
    struct GAME_DARKNESS_CONTROL darkness_control;

    uint32_t enemy_collision_bits[GAME_STATE_MAX_ENEMIES];
    struct GAME_PROMPT prompt;

    struct GAME_PLAYER player;
    struct GAME_PLAYER_CONTROL player_control;

    int32_t num_enemies;
    struct GAME_ENEMY enemies[GAME_STATE_MAX_ENEMIES];
    struct GAME_ENEMY_CONTROL enemies_control[GAME_STATE_MAX_ENEMIES];

    int32_t num_bullets;
    struct GAME_BULLET bullets[GAME_STATE_MAX_BULLETS];

    int32_t num_anim_effects;
    struct GAME_ANIM_EFFECT anim_effects[GAME_STATE_MAX_ANIM_EFFECTS];

    int num_pickup_respawns;
    struct GAME_PICKUP_RESPAWN pickup_respawn[GAME_STATE_MAX_ROOM_PICKUPS];

    int num_room_timers;
    struct GAME_TIMER room_timers[GAME_STATE_MAX_ROOM_TIMERS];

    uint32_t upgrade_bits[((GAME_STATE_MAX_UPGRADES+31)&~31)/32];
    uint32_t collectable_bits[((GAME_STATE_MAX_COLLECTABLES+31)&~31)/32];
    uint32_t flag_bits[((GAME_STATE_MAX_FLAGS+31)&~31)/32];
    uint32_t effect_bits[((GAME_STATE_MAX_EFFECTS+31)&~31)/32];
};

struct GAMEPAD_STATE {
    uint32_t cur_state;
    uint32_t last_state;
    int num_updates;
};

struct DEBUG_STATE_PERF {
    uint32_t frame_start_us;
    uint32_t update_us;
    uint32_t room_fg_us;
    uint32_t player_us;
    uint32_t enemies_us;
    uint32_t room_bg_us;
    uint32_t render_us;
    uint32_t vsync_us;
};

struct DEBUG_STATE_DISPLAY {
    uint16_t msg_mod_event_frames_left;
    uint8_t show_perf;
};

struct DEBUG_STATE {
    struct DEBUG_STATE_PERF perf;
    struct DEBUG_STATE_PERF last_perf;
    struct DEBUG_STATE_DISPLAY display;
};

struct GAME_SETTINGS {
    uint16_t master_volume; // 8.8 fixpoint
    uint16_t sfx_volume;    // 8.8 fixpoint
    uint16_t mod_volume;    // 8.8 fixpoint
};

extern struct GAME_STATE game_state;
extern struct GAMEPAD_STATE gamepad_state;
extern struct GAME_SETTINGS game_settings;
extern struct DEBUG_STATE debug_state;

#define RUN_PERF_START()         (debug_state.perf.frame_start_us = time_us_32())
#define RUN_PERF(name)           RUN_PERF_AT(name, time_us_32())
#define RUN_PERF_AT(name, time)  (debug_state.perf.name = (time) - debug_state.perf.frame_start_us)

static inline const struct RAVEN_TILE_ANIMATION *get_tile_animation(int index) {
    if (index == 0xffff) { return NULL; }
    return &raven_tile_animations[index];
}

static inline const struct RAVEN_SPRITE_ANIMATION *get_sprite_animation(int index) {
    if (index == 0xffff) { return NULL; }
    return &raven_sprite_animations[index];
}

static inline const struct RAVEN_SFX *get_sfx(int index) {
    if (index == 0xffff) { return NULL; }
    return &raven_sfxs[index];
}

static inline int game_state_is_pickup_trigger_enabled(uint16_t trigger_id) {
    for (int i = 0; i < game_state.num_pickup_respawns; i++) {
        struct GAME_PICKUP_RESPAWN *respawn = &game_state.pickup_respawn[i];
        if (respawn->trigger_id == trigger_id) {
            return respawn->delay == 0;
        }
    }
    return 0;
}

static inline void game_state_disable_pickup_trigger(uint16_t trigger_id, uint16_t delay) {
    for (int i = 0; i < game_state.num_pickup_respawns; i++) {
        struct GAME_PICKUP_RESPAWN *respawn = &game_state.pickup_respawn[i];
        if (respawn->trigger_id == trigger_id) {
            respawn->delay = (delay == 0) ? 0xffff : delay;
            return;
        }
    }
}

static inline void game_state_advance_pickup_trigger_respawns() {
    for (int i = 0; i < game_state.num_pickup_respawns; i++) {
        struct GAME_PICKUP_RESPAWN *respawn = &game_state.pickup_respawn[i];
        if (respawn->delay != 0 && respawn->delay != 0xffff) {
            respawn->delay--;
        }
    }
}

static inline bool game_state_has_upgrade(uint32_t upgrade_id) {
    uint32_t index = upgrade_id / 32;
    uint32_t bit = upgrade_id % 32;
    if (index < sizeof(game_state.upgrade_bits)/sizeof(game_state.upgrade_bits[0])) {
        return (game_state.upgrade_bits[index] & (1<<bit)) != 0;
    }
    return false;
}

static inline bool game_state_has_collectable(uint32_t collectable_id) {
    uint32_t index = collectable_id / 32;
    uint32_t bit = collectable_id % 32;
    if (index < sizeof(game_state.collectable_bits)/sizeof(game_state.collectable_bits[0])) {
        return (game_state.collectable_bits[index] & (1<<bit)) != 0;
    }
    return false;
}

static inline bool game_state_has_flag(uint32_t flag_id) {
    uint32_t index = flag_id / 32;
    uint32_t bit = flag_id % 32;
    if (index < sizeof(game_state.flag_bits)/sizeof(game_state.flag_bits[0])) {
        return (game_state.flag_bits[index] & (1<<bit)) != 0;
    }
    return false;
}

static inline bool game_state_has_effect(uint32_t effect_id) {
    uint32_t index = effect_id / 32;
    uint32_t bit = effect_id % 32;
    if (index < sizeof(game_state.effect_bits)/sizeof(game_state.effect_bits[0])) {
        return (game_state.effect_bits[index] & (1<<bit)) != 0;
    }
    return false;
}

static inline bool game_state_meets_flag_reqs(uint32_t req_flag_id, uint32_t deny_flag_id) {
    return (req_flag_id == 0xffff || game_state_has_flag(req_flag_id)) &&
        (deny_flag_id == 0xffff || ! game_state_has_flag(deny_flag_id));
}

static inline bool game_state_meets_effect_req(uint32_t req_effect_id) {
    return req_effect_id == 0xffff || game_state_has_effect(req_effect_id);
}

static inline bool game_state_meets_upgrade_req(uint32_t req_upgrade_id) {
    return req_upgrade_id == 0xffff || game_state_has_upgrade(req_upgrade_id);
}

static inline bool game_state_meets_collectable_req(uint32_t req_collectable_id) {
    return req_collectable_id == 0xffff || game_state_has_collectable(req_collectable_id);
}

static inline void game_state_set_upgrade(uint32_t upgrade_id) {
    uint32_t index = upgrade_id / 32;
    uint32_t bit = upgrade_id % 32;
    if (index < sizeof(game_state.upgrade_bits)/sizeof(game_state.upgrade_bits[0])) {
        game_state.upgrade_bits[index] |= 1u << bit;
    }
}

static inline void game_state_set_collectable(uint32_t collectable_id) {
    uint32_t index = collectable_id / 32;
    uint32_t bit = collectable_id % 32;
    if (index < sizeof(game_state.collectable_bits)/sizeof(game_state.collectable_bits[0])) {
        game_state.collectable_bits[index] |= 1u << bit;
    }
}

static inline void game_state_set_flag(uint32_t flag_id) {
    uint32_t index = flag_id / 32;
    uint32_t bit = flag_id % 32;
    if (index < sizeof(game_state.flag_bits)/sizeof(game_state.flag_bits[0])) {
        game_state.flag_bits[index] |= 1u << bit;
    }
}

static inline void game_state_set_effect(uint32_t effect_id) {
    uint32_t index = effect_id / 32;
    uint32_t bit = effect_id % 32;
    if (index < sizeof(game_state.effect_bits)/sizeof(game_state.effect_bits[0])) {
        game_state.effect_bits[index] |= 1u << bit;
    }
}

static inline void game_state_update_enemies(void) { enemy_update_all(); }
static inline void game_state_update_bullets(void) { bullet_update_all(); }
static inline void game_state_update_anim_effects(void) { anim_effect_update_all(); }

void game_state_enter_title(bool fade_out);
void game_state_enter_game_run(bool is_new_room);
void game_state_enter_load(bool fade_out);
void game_state_enter_pause(void);
void game_state_enter_fade_out(int next_run_state, int from_run_state);
void game_state_enter_fade_in(int next_run_state);
void game_state_enter_room_transition(const struct RAVEN_ROOM_TRIGGER_INFO *door);

void game_state_follow_action(void);
void game_state_place_player_on_spawn(void);
void game_state_setup_pickup_respawns(void);
void game_state_spawn_load_room_enemies(void);
void game_state_activate_load_room_effects(void);
void game_state_update_timers(void);
void game_state_add_room_timer(uint16_t set_effect_id, uint16_t num_frames);
void game_update_animation(struct GAME_ANIMATION *anim, int x, int y, int direction);
void game_state_activate_effect(uint16_t effect_id, bool aborting_cutscene);
const struct RAVEN_ROOM_TRIGGER_INFO *game_state_check_player_trigger(uint32_t trigger_type_flags);
bool game_check_enemies_player_collision(void);

void game_play_sfx(const struct RAVEN_SFX *sfx, int sfx_id, int volume, int pitch_shift, bool loop);
void game_stop_sfx(int sfx_id);
void game_play_mod(int mod_index, uint16_t volume, bool loop);
void game_update_mod(uint16_t volume, bool loop, bool paused);
void game_stop_mod(void);

void game_main_loop(void);

#endif /* GAME_H_FILE */
