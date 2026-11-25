#ifndef DARKNESS_H_FILE
#define DARKNESS_H_FILE

#include <stdint.h>

void darkness_load_circle(int16_t radius, int8_t fall_off, int8_t offset_x, int8_t offset_y);
void darkness_update(void);

#endif /* DARKNESS_H_FILE */
