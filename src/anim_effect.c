#include <stdio.h>
#include <string.h>

#include "anim_effect.h"
#include "game.h"

static struct GAME_ANIM_EFFECT *anim_effect_spawn(void)
{
    int anim_effect_index = game_state.num_anim_effects;
    if (anim_effect_index >= GAME_STATE_MAX_EFFECTS) {
        return NULL;
    }
    game_state.num_anim_effects++;
    return &game_state.anim_effects[anim_effect_index];
}

struct GAME_ANIM_EFFECT *anim_effect_spawn_animation(int x, int y, uint16_t anim_num,
                                                     const struct RAVEN_SPRITE_ANIMATION *anim)
{
    struct GAME_ANIM_EFFECT *effect = anim_effect_spawn();
    if (effect == NULL) { return NULL; }

    effect->x = x;
    effect->y = y;
    effect->flags = ANIM_EFFECT_FLAG_ONE_SHOT;
    effect->direction = 0;
    effect->layer = ANIM_EFFECT_LAYER_DARK;
    effect->anim_num = anim_num;
    effect->set_effect_id = 0xffff;
    effect->anim.anim = anim;
    effect->anim.sprite = &raven_sprites[effect->anim.anim->sprite_index];
    effect->anim.loop = 0;
    effect->anim.frame = 0;
    game_update_animation(&effect->anim, effect->x, effect->y, effect->direction);

    return effect;
}

void anim_effect_spawn_for_weapon(int x, int y, int direction, int weapon_index)
{
    struct GAME_ANIM_EFFECT *effect = anim_effect_spawn();
    if (effect == NULL) { return; }
    const struct RAVEN_PLAYER_CHAR_WEAPON *weapon = &game_state.player.player_char->weapons[weapon_index];
    const struct RAVEN_SPRITE_ANIMATION *hit_anim = get_sprite_animation(weapon->bullet_hit_anim_index);
    if (hit_anim == NULL) return;

    effect->x = x - hit_anim->collision.w / 2;
    effect->y = y - hit_anim->collision.h / 2;
    effect->flags = ANIM_EFFECT_FLAG_ONE_SHOT;
    effect->direction = direction;
    effect->layer = ANIM_EFFECT_LAYER_DARK;
    effect->anim_num = 0xffff;
    effect->set_effect_id = 0xffff;
    effect->anim.anim = hit_anim;
    effect->anim.sprite = &raven_sprites[hit_anim->sprite_index];
    effect->anim.loop = 0;
    effect->anim.frame = 0;
    game_update_animation(&effect->anim, effect->x, effect->y, effect->direction);
}

static void remove_effect(int index)
{
    memmove(&game_state.anim_effects[index],
            &game_state.anim_effects[index+1],
            sizeof(struct GAME_ANIM_EFFECT) * (game_state.num_anim_effects-(index+1)));
    game_state.num_anim_effects--;
}

void anim_effect_remove_by_anim_num(uint16_t anim_num)
{
    for (int index = 0; index < game_state.num_anim_effects; ) {
        if (game_state.anim_effects[index].anim_num == anim_num) {
            remove_effect(index);
        } else {
            index--;
        }
    }
}

void anim_effect_update_all(void)
{
    for (int i = 0; i < game_state.num_anim_effects; i++) {
        struct GAME_ANIM_EFFECT *effect = &game_state.anim_effects[i];
        if ((effect->flags & ANIM_EFFECT_FLAG_PAUSE) == 0) {
            effect->anim.frame += effect->anim.anim->loops[effect->anim.loop].frame_adv + 1; // [0-255] -> [1-256]
        }
        const struct RAVEN_SPRITE_ANIMATION_LOOP *loop = &effect->anim.anim->loops[effect->anim.loop];
        if ((effect->flags & ANIM_EFFECT_FLAG_ONE_SHOT) != 0 && (effect->anim.frame >> 8) >= loop->length) {
            if (effect->set_effect_id != 0xffff) {
                game_state_activate_effect(effect->set_effect_id, false);
            }
            remove_effect(i);
            i--;
        } else {
            game_update_animation(&effect->anim, effect->x, effect->y, effect->direction);
        }
    }
}
