//
// Created by Ezra Kahn on 5/29/26.
//

#ifndef CALIBRATION_H
#define CALIBRATION_H

#endif //CALIBRATION_H
#include <stdint.h>

uint16_t read_zero(void);
void create_calibrate_ISR(void);

#define CALIBRATE_BUTTON GPIO_NUM_0
