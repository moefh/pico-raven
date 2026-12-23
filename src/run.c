#include <stdio.h>
#include <string.h>
#include "pico/stdlib.h"

#include "game.h"

#include "lib/joy_wii_i2c.h"
#include "lib/vga_8bit.h"
#include "lib/vga_image_8bit.h"

#include "config.h"
#include "game_data.h"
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

static const uint16_t mod_event_effect_ids[] = RAVEN_GAME_MOD_EVENT_EFFECT_IDS;

static int clamp(int val, int min, int max) {
    if (val < min) return min;
    if (val > max) return max;
    return val;
}

static const struct RAVEN_MAP_TILE_CHANGE *get_map_tile_change(int map_index, int tile_change_index)
{
    const struct RAVEN_ROOM *room = &raven_rooms[game_state.room_id];
    if (map_index >= room->num_maps) return NULL;
    const struct RAVEN_MAP *map = &raven_maps[room->maps[map_index].map_index];
    if (tile_change_index >= map->num_tile_changes) return NULL;
    return &map->tile_changes[tile_change_index];
}

void game_state_activate_effect(uint16_t effect_id, bool aborting_cutscene)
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

        case RAVEN_ROOM_TRIGGER_TYPE_DISABLE_TILE_ANIMATION:
            if (tr->disable_tile_animation.on_effect_id == effect_id) {
                int xs = clamp(tr->x / TILE_SIZE, 0, game_state.room_tiles_w-1);
                int ys = clamp(tr->y / TILE_SIZE, 0, game_state.room_tiles_h-1);
                int xe = clamp((tr->x + tr->disable_tile_animation.width - 1) / TILE_SIZE, 0, game_state.room_tiles_w-1);
                int ye = clamp((tr->y + tr->disable_tile_animation.height - 1) / TILE_SIZE, 0, game_state.room_tiles_h-1);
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

        case RAVEN_ROOM_TRIGGER_TYPE_SET_ENEMY_STATE:
            if (tr->set_enemy_state.on_effect_id == effect_id) {
                enemy_set_state(tr->set_enemy_state.enemy_num,
                                tr->set_enemy_state.direction,
                                tr->set_enemy_state.state);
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

        case RAVEN_ROOM_TRIGGER_TYPE_PLAY_ONE_SHOT_ANIMATION:
            if ((! aborting_cutscene) && tr->play_one_shot_animation.on_effect_id == effect_id) {
                const struct RAVEN_SPRITE_ANIMATION *anim = &raven_sprite_animations[tr->play_one_shot_animation.anim_index];
                struct GAME_ANIM_EFFECT *eff = anim_effect_spawn_animation(tr->x, tr->y, tr->play_one_shot_animation.anim_num, anim);
                if (eff != NULL) {
                    eff->direction = tr->play_one_shot_animation.direction;
                    eff->layer = tr->play_one_shot_animation.layer;
                    eff->set_effect_id = tr->play_one_shot_animation.set_effect_id;
                }
            }
            break;

        case RAVEN_ROOM_TRIGGER_TYPE_START_ANIMATION:
            if (tr->start_animation.on_effect_id == effect_id) {
                const struct RAVEN_SPRITE_ANIMATION *anim = &raven_sprite_animations[tr->start_animation.anim_index];
                struct GAME_ANIM_EFFECT *eff = anim_effect_spawn_animation(tr->x, tr->y, tr->start_animation.anim_num, anim);
                if (eff != NULL) {
                    eff->flags = tr->start_animation.pause ? ANIM_EFFECT_FLAG_PAUSE : 0;
                    eff->direction = tr->start_animation.direction;
                    eff->layer = tr->start_animation.layer;
                    eff->anim.loop = tr->start_animation.loop_index;
                    eff->anim.frame = tr->start_animation.loop_frame << 8;
                    game_update_animation(&eff->anim, eff->x, eff->y, eff->direction);
                }
            }
            break;

        case RAVEN_ROOM_TRIGGER_TYPE_UPDATE_ANIMATION:
            if (tr->update_animation.on_effect_id == effect_id) {
                for (int i = 0; i < game_state.num_anim_effects; i++) {
                    struct GAME_ANIM_EFFECT *eff = &game_state.anim_effects[i];
                    if (eff->anim_num == tr->update_animation.anim_num) {
                        eff->flags = ((tr->update_animation.pause ? ANIM_EFFECT_FLAG_PAUSE : 0) |
                                      (tr->update_animation.hide ? ANIM_EFFECT_FLAG_HIDE : 0));
                        eff->direction = tr->update_animation.direction;
                        eff->layer = tr->update_animation.layer;
                        eff->anim.loop = tr->update_animation.loop_index;
                        eff->anim.frame = tr->update_animation.loop_frame << 8;
                        game_update_animation(&eff->anim, eff->x, eff->y, eff->direction);
                    }
                }
            }
            break;

        case RAVEN_ROOM_TRIGGER_TYPE_CANCEL_ANIMATION:
            if (tr->cancel_animation.on_effect_id == effect_id) {
                anim_effect_remove_by_anim_num(tr->cancel_animation.anim_num);
            }
            break;

        case RAVEN_ROOM_TRIGGER_TYPE_PLAY_SFX:
            if ((! aborting_cutscene) && tr->play_sfx.on_effect_id == effect_id) {
                game_play_sfx(&raven_sfxs[tr->play_sfx.sfx_index],
                              tr->play_sfx.sfx_id, tr->play_sfx.volume,
                              tr->play_sfx.pitch_shift, tr->play_sfx.loop);
            }
            break;

        case RAVEN_ROOM_TRIGGER_TYPE_STOP_SFX:
            if (tr->stop_sfx.on_effect_id == effect_id) {
                game_stop_sfx(tr->stop_sfx.sfx_id);
            }
            break;

        case RAVEN_ROOM_TRIGGER_TYPE_PLAY_MOD:
            if (tr->play_mod.on_effect_id == effect_id) {
                game_play_mod(tr->play_mod.mod_index, tr->play_mod.volume, tr->play_mod.loop);
                game_state.mod.suspend_on_pause = tr->play_mod.suspend_on_pause;
            }
            break;

        case RAVEN_ROOM_TRIGGER_TYPE_UPDATE_MOD:
            if (tr->update_mod.on_effect_id == effect_id) {
                game_update_mod(tr->update_mod.volume, tr->update_mod.loop, tr->update_mod.pause);
                game_state.mod.suspend_on_pause = tr->update_mod.suspend_on_pause;
            }
            break;

        case RAVEN_ROOM_TRIGGER_TYPE_STOP_MOD:
            if (tr->stop_mod.on_effect_id == effect_id) {
                game_stop_mod();
            }
            break;

        case RAVEN_ROOM_TRIGGER_TYPE_DELAY_EFFECT:
            if (tr->delay_effect.on_effect_id == effect_id &&
                tr->delay_effect.set_effect_id != 0xffff) {
                game_state_add_room_timer(tr->delay_effect.set_effect_id, tr->delay_effect.delay_frames);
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

void game_state_add_room_timer(uint16_t set_effect_id, uint16_t num_frames)
{
    if (game_state.num_room_timers < GAME_STATE_MAX_ROOM_TIMERS) {
        struct GAME_TIMER *timer = &game_state.room_timers[game_state.num_room_timers++];
        timer->set_effect_id = set_effect_id;
        timer->frames_left = num_frames;
    }
}

void game_state_update_timers(void)
{
    for (int t = 0; t < game_state.num_room_timers; ) {
        struct GAME_TIMER *timer = &game_state.room_timers[t];
        if (timer->frames_left > 0) {
            timer->frames_left--;
        }
        if (timer->frames_left == 0) {
            game_state_activate_effect(timer->set_effect_id, false);
            int num_move = game_state.num_room_timers - (t+1);
            memmove(&game_state.room_timers[t],
                    &game_state.room_timers[t+1],
                    sizeof(struct GAME_TIMER) * num_move);
            game_state.num_room_timers--;
        } else {
            t++;
        }
    }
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
    if (RAVEN_GAME_LOAD_ROOM_EFFECT_ID != 0xffff) {
        game_state_activate_effect(RAVEN_GAME_LOAD_ROOM_EFFECT_ID, false);
    }
    if (game_state.cutscene.enabled) {
        // allow the cutscene to run for one frame to avoid rendering
        // the screen before the cutscene can affect any change
        cutscene_advance();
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
                game_state_enter_room_transition(tr);
            }
            break;

        case RAVEN_ROOM_TRIGGER_TYPE_GET_UPGRADE:
            if (game_state_meets_flag_reqs(tr->get_upgrade.req_flag_id, tr->get_upgrade.deny_flag_id) &&
                game_state_meets_effect_req(tr->get_upgrade.req_effect_id) &&
                tr->get_upgrade.get_upgrade_id != 0xffff &&
                ! game_state_has_upgrade(tr->get_upgrade.get_upgrade_id)) {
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

void run_game(void)
{
    game_state.game_frame_counter++;
    game_state.prompt.text = NULL;

    if (game_state.mod.paused) {
        game_update_mod(game_state.mod.volume, game_state.mod.loop, false);
    }

    if (PAD_PRESSED(GAMEPAD_START)) {
        // may be overriden by a door transition:
        game_state_enter_pause();
    }

    // update cutscene
    if (game_state.cutscene.enabled) {
        cutscene_advance();
        if (PAD_PRESSED(GAMEPAD_X)) {
            cutscene_abort();
        }
    } else {
        player_control_update();
    }

    // activate effects for MOD events (TODO: pause MOD on pause?)
    if (game_state.mod.event_chan != 0xffff) {
        game_state_activate_effect(mod_event_effect_ids[game_state.mod.event_data & 0x0f], false);
        game_state.mod.event_chan = 0xffff;
    }

    // update player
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
    game_state_follow_action();

    // update room
    darkness_update();
    check_room_triggers();
    if (game_state.update_room) {
        game_state.update_room();
    }

    // update message display timers
    if (debug_state.display.msg_mod_event_frames_left > 0) {
        debug_state.display.msg_mod_event_frames_left--;
    }
}
