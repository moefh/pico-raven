#ifndef MENU_H_FILE
#define MENU_H_FILE

#include <stdint.h>
#include <stdbool.h>

enum GAME_MENU_IDS {
    GAME_MENU_TITLE,
    GAME_MENU_PAUSE,
};

struct GAME_MENU {
    uint8_t top;
    uint8_t width;
    uint8_t height;
    uint8_t num_options;
    const char **options;
};

bool menu_control(uint8_t *cur_option, int menu_id);

extern const struct GAME_MENU game_menus[];

#endif /* MENU_H_FILE */
