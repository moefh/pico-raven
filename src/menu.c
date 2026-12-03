#include "menu.h"

#include "gamepad.h"

static const char *title_options[] = {
    "New Game",
    "Load Game",
    "Test Room",
};

static const char *pause_options[] = {
    "Continue",
    "Load Game",
    "Save Game",
    "Quit to Title",
};

#define DEF_MENU(top, w, h, name)  { top, w, h, (int) (sizeof(name##_options)/sizeof(*name##_options)), name##_options }

const struct GAME_MENU game_menus[] = {
    DEF_MENU(80, 100, 10+3*12, title),
    DEF_MENU(32,  120, 10+4*12, pause),
};

bool menu_control(uint8_t *cur_option, int menu_id)
{
    const struct GAME_MENU *menu = &game_menus[menu_id];

    if (PAD_PRESSED(GAMEPAD_UP)) {
        if (--*cur_option >= menu->num_options) {
            *cur_option = menu->num_options - 1;
        }
    }
    if (PAD_PRESSED(GAMEPAD_DOWN)) {
        if (++*cur_option >= menu->num_options) {
            *cur_option = 0;
        }
    }

    return PAD_PRESSED(GAMEPAD_B);
}
