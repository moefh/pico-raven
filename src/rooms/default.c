#include <stdio.h>

#include "default.h"
#include "room.h"

void default_room_init(uint32_t room_id)
{
    (void) room_id;
    game_state_place_player_on_spawn();
    game_state_setup_pickup_respawns();
    game_state_spawn_load_room_enemies();
    game_state_activate_load_room_effects();
}

void default_room_update(void)
{
    game_state_update_timers();
    game_state_update_enemies();
    game_state_update_bullets();
    game_state_update_anim_effects();
    game_check_enemies_player_collision();
    game_state_advance_pickup_trigger_respawns();
}
