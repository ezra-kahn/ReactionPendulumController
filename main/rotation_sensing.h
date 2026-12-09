//
// Created by Ezra Kahn on 5/26/26.
//

#ifndef ROTATION_SENSING_H
#define ROTATION_SENSING_H
#include <stdint.h>

#define VEL_THRESHOLD 0.5f

int16_t min_displacement(uint16_t, uint16_t);
void setup_rotation_sensing(void);
void print_values(void);

void set_zero(uint16_t pos);

typedef void (*direction_change_cb_t)(int new_direction);
void register_direction_change_cb(direction_change_cb_t cb);

float get_angle(void);
float get_vel(void);

#endif //ROTATION_SENSING_H
