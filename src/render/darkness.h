#ifndef RENDER_DARKNESS_H_FILE
#define RENDER_DARKNESS_H_FILE

struct GAME_DARKNESS_SHAPE;

void darkness_black_outside(struct GAME_DARKNESS_SHAPE *shape, int x, int y, uint8_t color);
void darkness_shade_between(struct GAME_DARKNESS_SHAPE *inner, struct GAME_DARKNESS_SHAPE *outer,
                            int x, int y, int inner_dx, int inner_dy, int level);

#endif /* RENDER_DARKNESS_H_FILE */
