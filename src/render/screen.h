#ifndef RENDER_SCREEN_H_FILE
#define RENDER_SCREEN_H_FILE

#include "../game.h"

int screen_init(void);
void screen_render(int run_state);
void screen_save_to_scratch(bool clear_after);

#endif /* RENDER_SCREEN_H_FILE */
