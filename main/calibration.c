//
// Created by Ezra Kahn on 5/29/26.
//

#include "calibration.h"

#include <i2c.h>
#include <rotation_sensing.h>

#include <nvs.h>
#include <stdint.h>

#include <driver/gpio.h>

#include <freertos/FreeRTOS.h>
#include <freertos/task.h>

#include "esp_log.h"

// returns stored zero
uint16_t read_zero(void) {
    nvs_handle_t nvs_handle;
    esp_err_t err = nvs_open("nvs", NVS_READONLY, &nvs_handle);
    if (err == ESP_OK)
    {
        uint16_t zero_angle = 0;
        err = nvs_get_u16(nvs_handle, "zero_angle", &zero_angle);
        if (err != ESP_OK) return 0;
        return zero_angle;
    }
    return 0;
}

// Reads sensor and updates zero while at top
void update_zero_from_top(void* arg) {
    uint16_t top_angle = read_pos_sensor_angle();
    uint16_t zero_angle = (top_angle + 2048) % 4096;
    nvs_handle_t nvs_handle;
    esp_err_t err = nvs_open("nvs", NVS_READWRITE, &nvs_handle);
    if (err == ESP_OK)
    {
        nvs_set_u16(nvs_handle, "zero_angle", zero_angle);
        set_zero(zero_angle);
    }
    vTaskDelete(NULL);
}

void calibrate_ISR_handler(void* arg)
{
    xTaskCreate(update_zero_from_top, "update_zero_from_top", 2048, NULL, 6, NULL);
}

void create_calibrate_ISR(void)
{
    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << CALIBRATE_BUTTON),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,

        // Trigger interrupt on falling edge
        // (button press pulls pin LOW)
        .intr_type = GPIO_INTR_NEGEDGE
    };

    gpio_config(&io_conf);

    // Install GPIO ISR service
    gpio_install_isr_service(0);

    // Attach ISR handler
    gpio_isr_handler_add(
        CALIBRATE_BUTTON,
        calibrate_ISR_handler,
        NULL
    );
}
