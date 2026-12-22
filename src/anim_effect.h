#ifndef ANIM_EFFECT_H_FILE
#define ANIM_EFFECT_H_FILE

#include <stdint.h>

#define ANIM_EFFECT_FLAG_ONE_SHOT  (1<<0)
#define ANIM_EFFECT_FLAG_PAUSE     (1<<1)
#define ANIM_EFFECT_FLAG_HIDE      (1<<2)

enum ANIM_EFFECT_LAYER {
    ANIM_EFFECT_LAYER_BG,
    ANIM_EFFECT_LAYER_FG,
    ANIM_EFFECT_LAYER_DARK,
};

struct RAVEN_SPRITE_ANIMATION;
struct GAME_ANIM_EFFECT;

struct GAME_ANIM_EFFECT *anim_effect_spawn_animation(int x, int y, uint16_t anim_num,
                                                     const struct RAVEN_SPRITE_ANIMATION *anim);
void anim_effect_spawn_for_weapon(int x, int y, int direction, int weapon_index);
void anim_effect_update_all(void);
void anim_effect_remove_by_anim_num(uint16_t anim_num);

#endif /* ANIM_EFFECT_H_FILE */
