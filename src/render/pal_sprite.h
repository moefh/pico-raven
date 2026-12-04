#ifndef PAL_SPRITE_H_FILE
#define PAL_SPRITE_H_FILE

#include <stdint.h>

struct RAVEN_PAL_SPRITE;

void pal_sprite_draw_frame(const struct RAVEN_PAL_SPRITE *spr, int frame, int x, int y);
void pal_sprite_draw_frame_with_pal(const struct RAVEN_PAL_SPRITE *spr, const uint8_t *pal, int frame, int spr_x, int spr_y);
void pal_sprite_cycle_palette(uint8_t *palette, int num_colors, int direction);

#endif /* PAL_SPRITE_H_FILE */
