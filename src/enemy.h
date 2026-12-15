#ifndef ENEMY_H_FILE
#define ENEMY_H_FILE

#include <stdint.h>

struct RAVEN_ROOM_TRIGGER_INFO;

void enemy_init(int enemy_index, const struct RAVEN_ROOM_TRIGGER_INFO *spawn);
void enemy_remove_by_num(uint16_t enemy_num);
void enemy_set_state(uint16_t enemy_num, int direction, int state);
void enemy_update_all(void);

#endif /* ENEMY_H_FILE */
