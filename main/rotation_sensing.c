//
// Created by Ezra Kahn on 5/26/26.
//

#include "rotation_sensing.h"

#include <calibration.h>
#include <esp_log.h>
#include <freertos/FreeRTOS.h>
#include <FreeRTOSConfig.h>
#include <math.h>
#include <nvs.h>

#include "i2c.h"
#include <portmacro.h>
#include <stdint.h>
#include <freertos/projdefs.h>
#include <freertos/task.h>

#include "../../../.espressif/v6.0.1/esp-idf/components/esp_timer/include/esp_timer.h"

static float current_angle = 0;
static float filtered_vel = 0; // not in rads

void print_values(void)
{
    ESP_LOGI(TAG, "filtered_vel = %f", filtered_vel);
    ESP_LOGI(TAG, "angle = %f\n", current_angle);
    ESP_LOGI(TAG, "angle (degrees) = %f", current_angle * 180 / M_PI);
}

static uint16_t zero_angle = 0;

void set_zero(const uint16_t pos)
{
    zero_angle = pos;
    ESP_LOGI(TAG, "zero_angle = %d", zero_angle);
}

float get_angle(void)
{
    return current_angle;
}

float get_vel(void)
{
    return filtered_vel;
}

static direction_change_cb_t direction_change_cb = nullptr;

void register_direction_change_cb(const direction_change_cb_t cb)
{
    direction_change_cb = cb;
}

static int prev_direction = 0;

// NOTE: ZERO ANGLE WILL BE RESET IF TASK RESTARTED
void sensor_task(void* arg)
{
    TickType_t last_wake_time = xTaskGetTickCount();

    uint16_t prev_angle = read_pos_sensor_angle();
    int64_t prev_time = esp_timer_get_time();

    while (1)
    {
        uint16_t angle = read_pos_sensor_angle();
        int64_t now = esp_timer_get_time();

        //float dt = (now - prev_time) / 1000000.0f;
        float dt = 3.0f/1000;

        int16_t delta_theta_raw = min_displacement(prev_angle, angle);
        float delta_theta = 2.0f * M_PI * ((float) delta_theta_raw / 4096.0f);
        current_angle = 2.0f * M_PI * ((float) min_displacement(zero_angle, angle) / 4096.0f);

        float raw_vel = delta_theta / dt;
        float alpha = dt / (0.05 + dt);
        filtered_vel += alpha * (raw_vel - filtered_vel);
        //
        // int direction = 0;
        // if (filtered_vel > VEL_THRESHOLD)
        // {
        //     direction = 1;
        // } else if (filtered_vel < -VEL_THRESHOLD)
        //     direction = -1;
        //
        // if (direction_change_cb != nullptr && direction != 0 && prev_direction != 0 && prev_direction != direction)
        // {
        //     direction_change_cb(direction);
        // }

        prev_angle = angle;
        prev_time = now;
        // if (direction != 0)
        // {
        //     prev_direction = direction;
        // }

        vTaskDelayUntil(&last_wake_time, pdMS_TO_TICKS(3));
    }
}

void setup_rotation_sensing()
{
    set_zero(read_zero());

    i2c_init();
    xTaskCreate(sensor_task, "sensor_task", 2048, NULL, 5, NULL);
    //xTaskCreate(log_task, "log_task", 2048, NULL, 1, NULL);
}

int16_t min_displacement(uint16_t angleA, uint16_t angleB)
{
    int16_t diff = (int16_t)((angleB - angleA) & 0x0FFF);

    if (diff > 2047)
        diff -= 4096;

    return diff;
}

//ESP_LOGI(TAG, "REL ANGLE: %d", (360 * (angle - zero_angle)) / 4096);

