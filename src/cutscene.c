#include "cutscene.h"
#include "game.h"

static uint16_t find_enemy(uint16_t enemy_num)
{
    for (int i = 0; i < game_state.num_enemies; i++) {
        if (game_state.enemies[i].enemy_num == enemy_num) {
            return i;
        }
    }
    return 0xffff;
}

/*
 * Return true to immediatelly proceed to the next action.
 */
static bool run_action(const struct RAVEN_ROOM_CUTSCENE_ACTION *action, bool aborting)
{
    switch (action->type) {
    case RAVEN_ROOM_ACTION_TYPE_UNKNOWN:
        return true;

    case RAVEN_ROOM_ACTION_TYPE_WAIT_FRAMES:
        return game_state.cutscene.action_frame++ >= action->wait_frames.num_frames;

    case RAVEN_ROOM_ACTION_TYPE_WAIT_PLAYER_ANIM_END:
        {
            const struct GAME_ANIMATION *anim = &game_state.player.char_anim;
            const struct RAVEN_SPRITE_ANIMATION_LOOP *loop = &anim->anim->loops[anim->loop];
            return (((anim->frame + loop->frame_adv + 1) >> 8) >= loop->length);
        }

    case RAVEN_ROOM_ACTION_TYPE_SET_DARKNESS:
        {
            uint8_t off_x = action->set_darkness.off_x;
            uint8_t off_y = action->set_darkness.off_y;
            uint8_t fall_off = action->set_darkness.fall_off;
            uint16_t radius = action->set_darkness.radius;
            darkness_load_circle(radius, fall_off, off_x, off_y);
            //game_state.darkness.enemy_index = 0xffff;
            game_state.darkness.enemy_index = find_enemy(action->set_darkness.enemy_num);
            game_state.darkness.enabled = true;
        }
        return true;

    case RAVEN_ROOM_ACTION_TYPE_MOVE_DARKNESS:
        {
            int16_t off_x = action->move_darkness.off_x << 8;
            int16_t off_y = action->move_darkness.off_y << 8;
            game_state.darkness_control.target_offset_x = off_x;
            game_state.darkness_control.target_offset_y = off_y;

            uint16_t speed = action->move_darkness.speed;
            int dx = off_x - game_state.darkness.offset_x;
            int dy = off_y - game_state.darkness.offset_y;
            game_state.darkness_control.delta_offset_x = (dx < 0) ? -speed : (dx > 0) ? speed : 0;
            game_state.darkness_control.delta_offset_y = (dy < 0) ? -speed : (dy > 0) ? speed : 0;

            if (! game_state.darkness_control.enabled) {
                game_state.darkness_control.delta_radius = 0;
            }
            game_state.darkness_control.enabled = true;
        }
        return true;

    case RAVEN_ROOM_ACTION_TYPE_RESIZE_DARKNESS:
        {
            int32_t radius = action->resize_darkness.radius << 8;
            int32_t speed = action->resize_darkness.speed;
            int dr = radius - game_state.darkness.radius;
            game_state.darkness_control.target_radius = radius;
            game_state.darkness_control.delta_radius = (dr < 0) ? -speed : (dr > 0) ? speed : 0;

            if (! game_state.darkness_control.enabled) {
                game_state.darkness_control.delta_offset_x = 0;
                game_state.darkness_control.delta_offset_y = 0;
            }
            game_state.darkness_control.enabled = true;
        }
        return true;

    case RAVEN_ROOM_ACTION_TYPE_SET_PLAYER_STATE:
        game_state.player.state = action->set_player_state.state;
        game_state.player.char_anim.frame = 0;
        if (action->set_player_state.stop_movement) {
            game_state.player_control.dx = 0;
            game_state.player_control.dy = 0;
        }
        return true;

    case RAVEN_ROOM_ACTION_TYPE_ACTIVATE_EFFECT:
        game_state_activate_effect(action->activate_effect.set_effect_id, aborting);
        return true;

    case RAVEN_ROOM_ACTION_TYPE_SET_HUD_ENABLED:
        game_state.hud_disabled = ! action->set_hud_enabled.enabled;
        return true;
    }

    return true;
}

void cutscene_advance(void)
{
    const struct RAVEN_ROOM *room = &raven_rooms[game_state.room_id];
    const struct RAVEN_ROOM_CUTSCENE *cutscene = &room->cutscenes[game_state.cutscene.cutscene_index];
    while (game_state.cutscene.enabled) {
        if (game_state.cutscene.action_index >= cutscene->num_actions) {
            game_state.hud_disabled = false;
            game_state.cutscene.enabled = false;
            return;
        }
        if (! run_action(&cutscene->actions[game_state.cutscene.action_index], false)) {
            return;
        }
        game_state.cutscene.action_index++;
        game_state.cutscene.action_frame = 0;
    }
}

void cutscene_abort(void)
{
    const struct RAVEN_ROOM *room = &raven_rooms[game_state.room_id];
    const struct RAVEN_ROOM_CUTSCENE *cutscene = &room->cutscenes[game_state.cutscene.cutscene_index];
    while (game_state.cutscene.action_index < cutscene->num_actions) {
        game_state.cutscene.action_frame = 0;
        run_action(&cutscene->actions[game_state.cutscene.action_index++], true);
    }
    game_state.cutscene.enabled = false;
    game_state.hud_disabled = false;
}
