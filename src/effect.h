#ifndef EFFECT_H_FILE
#define EFFECT_H_FILE

#include <stdint.h>

#define EFFECT_FLAG_ONE_SHOT  (1<<0)
#define EFFECT_FLAG_PAUSE     (1<<1)
#define EFFECT_FLAG_HIDE      (1<<2)

enum EFFECT_LAYER {
    EFFECT_LAYER_BG,
    EFFECT_LAYER_FG,
    EFFECT_LAYER_DARK,
};

struct RAVEN_SPRITE_ANIMATION;
struct GAME_EFFECT;

struct GAME_EFFECT *effect_spawn_animation(int x, int y, uint16_t effect_num,
                                           const struct RAVEN_SPRITE_ANIMATION *anim);
void effect_spawn_for_weapon(int x, int y, int direction, int weapon_index);
void effect_update_all(void);
void effect_remove_by_effect_num(uint16_t effect_num);

#endif /* EFFECT_H_FILE */
