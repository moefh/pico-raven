#ifndef RENDER_SCREEN_H_FILE
#define RENDER_SCREEN_H_FILE

#include "../game.h"

int screen_init(void);
void screen_render(void);
void screen_render_title(void);
void screen_render_pause(void);

void screen_fade(int level);

void screen_save_to_scratch(int clear_after);
void screen_load_from_scratch(void);
void screen_fade_from_scratch(int level);

#endif /* RENDER_SCREEN_H_FILE */
