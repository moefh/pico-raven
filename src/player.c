#include <stdio.h>
#include <string.h>
#include <stdint.h>
#include <stdbool.h>

#include "player.h"
#include "collision.h"
#include "gamepad.h"
#include "render/sprite_shadow.h"

#include "lib/mem.h"

#define ALT_BUTTON     GAMEPAD_L1
#define JUMP_BUTTON    GAMEPAD_B
#define SHOOT_BUTTON   GAMEPAD_A
#define CONFIRM_BUTTON GAMEPAD_X

static inline void set_state(struct GAME_PLAYER *pl, int state)
{
    pl->state = state;
    pl->char_anim.frame = 0;
}

static void update_animation(struct GAME_ANIMATION *anim, struct GAME_PLAYER *pl, bool no_arms)
{
    int anim_loop = 0;
    switch (pl->state) {
    case PLAYER_STATE_STAND:  anim_loop = RAVEN_SPRITE_ANIMATION_BUNNY_LOOP_STAND;  break;
    case PLAYER_STATE_WALK:   anim_loop = RAVEN_SPRITE_ANIMATION_BUNNY_LOOP_RUN;    break;
    case PLAYER_STATE_JUMP:   anim_loop = RAVEN_SPRITE_ANIMATION_BUNNY_LOOP_JUMP;   break;
    case PLAYER_STATE_FALL:   anim_loop = RAVEN_SPRITE_ANIMATION_BUNNY_LOOP_FALL;   break;
    case PLAYER_STATE_FALL2:  anim_loop = RAVEN_SPRITE_ANIMATION_BUNNY_LOOP_FALL2;  break;
    case PLAYER_STATE_CROUCH: anim_loop = RAVEN_SPRITE_ANIMATION_BUNNY_LOOP_CROUCH; break;
    case PLAYER_STATE_FLOAT:  anim_loop = RAVEN_SPRITE_ANIMATION_BUNNY_LOOP_FLOAT;  break;
    case PLAYER_STATE_AWAKEN: anim_loop = RAVEN_SPRITE_ANIMATION_BUNNY_LOOP_AWAKEN; break;
    case PLAYER_STATE_LOOK:   anim_loop = RAVEN_SPRITE_ANIMATION_BUNNY_LOOP_LOOK;   break;
    case PLAYER_STATE_DEAD:   anim_loop = RAVEN_SPRITE_ANIMATION_BUNNY_LOOP_DEAD;   break;
    }
    anim->loop = anim_loop + ((no_arms) ? PLAYER_NUM_STATES : 0);
    game_update_animation(anim, pl->x, pl->y, pl->direction);
}

void player_update_sprite_info(void)
{
    struct GAME_PLAYER *pl = &game_state.player;

    if (pl->weapon_frames_left != 0) {
        update_animation(&pl->char_anim, pl, true);
        update_animation(&pl->weapon_anim, pl, false);
    } else {
        update_animation(&pl->char_anim, pl, false);
    }
    if (pl->shadow_enabled) {
        sprite_shadow_add_frame(pl->char_anim.sprite_frame, pl->char_anim.sprite_x, pl->char_anim.sprite_y);
    }
}

void player_set_sprite_anim(int animation_index)
{
    const struct RAVEN_SPRITE_ANIMATION *anim = &raven_sprite_animations[animation_index];
    game_state.player.char_anim.sprite = &raven_sprites[anim->sprite_index];
    game_state.player.char_anim.anim = anim;
}

static void set_weapon_sprite_anim(int animation_index)
{
    const struct RAVEN_SPRITE_ANIMATION *anim = &raven_sprite_animations[animation_index];
    if (game_state.player.weapon_anim.anim != anim) {
        game_state.player.weapon_anim.sprite = &raven_sprites[anim->sprite_index];
        game_state.player.weapon_anim.anim = anim;
        game_state.player.weapon_anim.frame = 0;
    }
}

static const struct RAVEN_PLAYER_CHAR_MOVESET *get_moveset(void)
{
    struct GAME_PLAYER *pl = &game_state.player;
    int moveset_index = pl->player_char->suits[pl->suit_index].moveset1_index;
    if (moveset_index < pl->player_char->num_movesets) {
        return &pl->player_char->movesets[moveset_index];
    }
    return &pl->player_char->movesets[0];
}

void player_init(int player_char_id, int suit_index)
{
    struct GAME_PLAYER *pl = &game_state.player;
    pl->player_char = &raven_player_chars[player_char_id];
    pl->suit_index = suit_index;
    pl->suit_weapon_index = 0;
    pl->char_anim.anim = &raven_sprite_animations[pl->player_char->suits[suit_index].animation_index];
    pl->char_anim.sprite = &raven_sprites[pl->char_anim.anim->sprite_index];

    pl->x = 0;
    pl->y = 0;
    pl->state = PLAYER_STATE_STAND;
    pl->direction = RAVEN_DIR_RIGHT;
    memset(pl->ammo, 0, sizeof(pl->ammo));
    pl->weapon_frames_left = 0;
    pl->shoot_wait_frames = 0;
    pl->weapon_index = 0xff;
    pl->shoot_now = 0;
    pl->shadow_enabled = 0;
    pl->last_shot_frame = 0;

    pl->char_anim.frame = 0;
    pl->weapon_anim.frame = 0;

    pl->max_health = 640;
    pl->health = pl->max_health;
    pl->hit_frames_left = 0;

    player_update_sprite_info();
}

void player_update(void)
{
    struct GAME_PLAYER *pl = &game_state.player;
    struct GAME_PLAYER_CONTROL *plc = &game_state.player_control;
    const struct RAVEN_PLAYER_CHAR_MOVESET *move = get_moveset();

    //printf("update player: at (%ld,%ld), delta=0x(%lx,%lx)=(%ld,%ld)\n", pl->x, pl->y, plc->dx, plc->dy, plc->dx>>8, plc->dy>>8);
    int dx = plc->dx >> 8;
    int dy = plc->dy >> 8;
    struct COLLISION_RECT rect = {
        .x = pl->x,
        .y = pl->y,
        .w = pl->char_anim.anim->collision.w,
        .h = pl->char_anim.anim->collision.h,
    };
    int collision = collision_move(&rect, dx, dy);
    if (collision & COLLISION_FLAGS_DOWN) {
        plc->dy = 0;
        if (PAD_HELD(GAMEPAD_RIGHT|GAMEPAD_LEFT)) {
            set_state(pl, PLAYER_STATE_WALK);
        } else if (pl->state != PLAYER_STATE_CROUCH) {
            set_state(pl, PLAYER_STATE_STAND);
        }
    } else if (collision & COLLISION_FLAGS_UP) {
        if (plc->dy < 0) {
            plc->dy = 0;
        }
        if (pl->state == PLAYER_STATE_JUMP) {
            set_state(pl, PLAYER_STATE_FALL);
        }
    } else if (pl->state == PLAYER_STATE_STAND || pl->state == PLAYER_STATE_WALK || pl->state == PLAYER_STATE_CROUCH) {
        int y = rect.y;
        if (collision_move(&rect, 0, 1) == 0) {
            set_state(pl, PLAYER_STATE_FALL);
        }
        rect.y = y;
    }

    pl->x = rect.x;
    pl->y = rect.y;
    pl->char_anim.frame += pl->char_anim.anim->loops[pl->char_anim.loop].frame_adv + 1; // [0-255] -> [1-256]
    if (pl->weapon_frames_left != 0) {
        pl->weapon_frames_left--;
        pl->weapon_anim.frame += pl->weapon_anim.anim->loops[pl->weapon_anim.loop].frame_adv + 1;
    } else {
        pl->weapon_index = 0xff;
        pl->weapon_anim.frame = 0;
    }
    if (pl->state == PLAYER_STATE_FALL) {
        // reaching end of animation in the "FALL" state moves to the "FALL2" state
        const struct RAVEN_SPRITE_ANIMATION_LOOP *loop = &pl->char_anim.anim->loops[pl->char_anim.loop];
        if ((pl->char_anim.frame >> 8) >= loop->length) {
            set_state(pl, PLAYER_STATE_FALL2);
        }
    }
    player_update_sprite_info();

    if (pl->hit_frames_left != 0) {
        pl->hit_frames_left--;
    }
    if (pl->state == PLAYER_STATE_STAND || pl->state == PLAYER_STATE_WALK || pl->state == PLAYER_STATE_CROUCH) {
        if (plc->dx != 0) {
            if (plc->dx > 0) {
                plc->dx -= move->dx_floor_friction;
                if (plc->dx < 0) plc->dx = 0;
            }
            if (plc->dx < 0) {
                plc->dx += move->dx_floor_friction;
                if (plc->dx > 0) plc->dx = 0;
            }
        }
    } else if (plc->dx != 0) {
        if (plc->dx > 0) {
            plc->dx -= move->dx_air_friction;
            if (plc->dx < 0) plc->dx = 0;
        }
        if (plc->dx < 0) {
            plc->dx += move->dx_air_friction;
            if (plc->dx > 0) plc->dx = 0;
        }
    }
}

void player_control_init(void)
{
    struct GAME_PLAYER_CONTROL *plc = &game_state.player_control;
    plc->dx = 0;
    plc->dy = 0;
}

static void control_cycle_suit(void)
{
    struct GAME_PLAYER *pl = &game_state.player;

    int cur_suit_index = pl->suit_index;
    while (42) {
        pl->suit_index++;
        if (pl->suit_index >= pl->player_char->num_suits) { pl->suit_index = 0; }
        if (pl->suit_index == cur_suit_index) { break; }
        const struct RAVEN_PLAYER_CHAR_SUIT *suit = &pl->player_char->suits[pl->suit_index];
        if (suit->req_upgrade_id == 0xffff || game_state_has_upgrade(suit->req_upgrade_id)) {
            const struct RAVEN_SPRITE_ANIMATION *new_anim = &raven_sprite_animations[suit->animation_index];
            int new_y = pl->y + pl->char_anim.anim->collision.h - new_anim->collision.h;
            struct COLLISION_RECT rect = {
                .x = pl->x,
                .y = new_y,
                .w = new_anim->collision.w,
                .h = new_anim->collision.h,
            };
            if (! room_tiles_block_rect(&rect)) {
                pl->y = new_y;
                pl->weapon_index = 0xff;
                pl->weapon_frames_left = 0;
                pl->shoot_now = false;
                player_set_sprite_anim(suit->animation_index);
                break;
            }
        }
    }
}

static void control_cycle_weapon(void)
{
    struct GAME_PLAYER *pl = &game_state.player;
    const struct RAVEN_PLAYER_CHAR_SUIT *suit = &pl->player_char->suits[pl->suit_index];

    if (suit->num_weapon_indices == 0) return;
    int cur_suit_weapon_index = pl->suit_weapon_index;
    while (42) {
        pl->suit_weapon_index++;
        if (pl->suit_weapon_index >= suit->num_weapon_indices) { pl->suit_weapon_index = 0; }
        if (pl->suit_weapon_index == cur_suit_weapon_index) { break; }
        int weapon_index = suit->weapon_indices[pl->suit_weapon_index];
        const struct RAVEN_PLAYER_CHAR_WEAPON *weapon = &pl->player_char->weapons[weapon_index];
        if (weapon->req_collectable_id == 0xffff || game_state_has_collectable(weapon->req_collectable_id)) {
            break;
        }
    }
}

static void control_shoot(void)
{
    struct GAME_PLAYER *pl = &game_state.player;
    const struct RAVEN_PLAYER_CHAR_SUIT *suit = &pl->player_char->suits[pl->suit_index];

    if (pl->suit_weapon_index < suit->num_weapon_indices) {
        int weapon_index = suit->weapon_indices[pl->suit_weapon_index];
        const struct RAVEN_PLAYER_CHAR_WEAPON *weapon = &pl->player_char->weapons[weapon_index];
        if (pl->weapon_index != weapon_index) {
            pl->weapon_index = weapon_index;
            set_weapon_sprite_anim(weapon->shoot_anim_index);
            pl->shoot_wait_frames = weapon->bullet_initial_delay;
        }
        pl->weapon_frames_left = weapon->shoot_anim_len;
        if (pl->shoot_wait_frames == 0 && game_state.frame_counter - pl->last_shot_frame > weapon->bullet_interval) {
            if (weapon->bullet_initial_delay > 0) {
                pl->shoot_wait_frames = weapon->bullet_initial_delay;
            } else {
                pl->shoot_wait_frames = 1;  // will shoot immediatelly below
            }
        }
    }
}

void player_control_update(void)
{
    struct GAME_PLAYER *pl = &game_state.player;
    struct GAME_PLAYER_CONTROL *plc = &game_state.player_control;
    const struct RAVEN_PLAYER_CHAR_MOVESET *move = get_moveset();

    if (PAD_HELD(ALT_BUTTON)) {
        if (PAD_PRESSED(CONFIRM_BUTTON)) {
            control_cycle_suit();
        }
        if (PAD_PRESSED(SHOOT_BUTTON)) {
            control_cycle_weapon();
        }
    } else if (PAD_HELD(SHOOT_BUTTON)) {
        control_shoot();
    }

    if (pl->shoot_wait_frames > 0) {
        pl->shoot_wait_frames -= 1;
        if (pl->shoot_wait_frames == 0) {
            pl->last_shot_frame = game_state.frame_counter;
            pl->shoot_now = 1;
        }
    }

    // walk
    if (pl->state == PLAYER_STATE_STAND || pl->state == PLAYER_STATE_WALK || pl->state == PLAYER_STATE_CROUCH) {
        if (pl->state != PLAYER_STATE_WALK && PAD_HELD(GAMEPAD_RIGHT|GAMEPAD_LEFT)) {
            set_state(pl, PLAYER_STATE_WALK);
        } else if (pl->state == PLAYER_STATE_WALK && ! PAD_HELD(GAMEPAD_RIGHT|GAMEPAD_LEFT)) {
            set_state(pl, PLAYER_STATE_STAND);
        }
    }

    // change direction
    if (PAD_HELD(GAMEPAD_RIGHT|GAMEPAD_LEFT)) {
        pl->direction = PAD_HELD(GAMEPAD_RIGHT) ? RAVEN_DIR_RIGHT : RAVEN_DIR_LEFT;
    }

    // crouch
    if (pl->state == PLAYER_STATE_STAND && PAD_HELD(GAMEPAD_DOWN)) {
        set_state(pl, PLAYER_STATE_CROUCH);
    }
    if (pl->state == PLAYER_STATE_CROUCH && PAD_HELD(GAMEPAD_UP|GAMEPAD_B)) {
        set_state(pl, PLAYER_STATE_STAND);
    }

    // limit x speed
    if (PAD_HELD(GAMEPAD_RIGHT)) {
        plc->dx += move->dx_accel;
        if (plc->dx >= move->dx_max) plc->dx = move->dx_max;
    }
    if (PAD_HELD(GAMEPAD_LEFT)) {
        plc->dx -= move->dx_accel;
        if (plc->dx <= -move->dx_max) plc->dx = -move->dx_max;
    }

    // jump
    if ((pl->state == PLAYER_STATE_STAND || pl->state == PLAYER_STATE_WALK) && PAD_PRESSED(GAMEPAD_B)) {
        plc->dy = move->dy_jump_start;
        set_state(pl, PLAYER_STATE_JUMP);
    }

    // hold jump / start fall
    if (pl->state == PLAYER_STATE_JUMP) {
        if (PAD_HELD(GAMEPAD_B) && plc->dy < 0) {
            plc->dy += move->dy_jump_hold;
        } else {
            set_state(pl, PLAYER_STATE_FALL);
        }
    }

    // apply gravity
    if (pl->state != PLAYER_STATE_STAND && pl->state != PLAYER_STATE_WALK && pl->state != PLAYER_STATE_CROUCH) {
        plc->dy += move->dy_gravity;
    }
    if (plc->dy >= move->dy_max) plc->dy = move->dy_max;
}
