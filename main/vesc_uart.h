#ifndef VESC_UART_H
#define VESC_UART_H

#include <stdint.h>
#include "driver/uart.h"
    //
    // typedef struct {
    //     int32_t rpm;
    //     float input_voltage;
    //     float motor_current;
    //     float duty_cycle;
    // } vesc_values_t;
    //
    // bool vesc_uart_init(
    //     uart_port_t uart_num,
    //     int tx_pin,
    //     int rx_pin,
    //     int baudrate
    // );
    //
    // bool vesc_get_values(vesc_values_t *values);
    //
    // bool vesc_set_current(float current);
    //
    // bool vesc_set_duty(float duty);
    //
    // bool vesc_set_rpm(int rpm);

void vesc_set_current(float amps);
void vesc_uart_init(void);
bool vesc_get_electrical_rpm(int32_t *out_rpm, uint32_t timeout_ms);

#endif

