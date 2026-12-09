//
// Created by Ezra Kahn on 5/26/26.
//

#ifndef REACTION_CONTROL_H
#define REACTION_CONTROL_H

#include "rotation_sensing.h"
//
// #define HOLD_ZONE 0.4f // Distance from top in radians to switch from swing up to holding
// #define SWING_ZONE 0.5f // Revert back to swing up
// #define DEAD_BAND 0.05f // No output if requested torque is in deadzone
// #define BASE_CURRENT 0.4f // to beat static friction + cogging

typedef struct
{
    float p;
    float d;
    float swing_fac;
    float swing_zone;
    float hold_zone;
    float dead_band;
    float base_current;
    float desat;
} control_params_t;


void direction_change_handler(int dir);
void reaction_control_task(void* arg);
void set_braking(bool brake);
bool is_braking();
bool is_halted();
bool is_swinging();
void set_halted(bool halt);

void config_reaction_params(control_params_t* params);
void kick(void);

void store_rpm(int32_t rpm_val);



#endif //REACTION_CONTROL_H
