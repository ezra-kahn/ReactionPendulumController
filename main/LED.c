//
// Created by Ezra Kahn on 6/2/26.
//

#include "LED.h"

#include <esp_log.h>
#include <led_strip.h>

static const char *TAG = "LED";
// Define the onboard LED configuration for ESP32-S3 DevKit
#define LED_STRIP_BLINK_GPIO  48
#define LED_STRIP_LED_NUMBERS 1

static led_strip_handle_t led_strip;

void configure_led(void)
{
    ESP_LOGI(TAG, "Initializing onboard RGB LED configuration...");

    /* LED strip common configuration */
    led_strip_config_t strip_config = {
        .strip_gpio_num = LED_STRIP_BLINK_GPIO,
        .max_leds = LED_STRIP_LED_NUMBERS,
        .led_pixel_format = LED_PIXEL_FORMAT_GRB, // WS2812 uses GRB format
        .led_model = LED_MODEL_WS2812,
        .flags.invert_out = false,
    };

    /* RMT backend configuration */
    led_strip_rmt_config_t rmt_config = {
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .resolution_hz = 10 * 1000 * 1000, // 10MHz resolution
        .flags.with_dma = false,
    };

    // Create the LED strip object using RMT backend
    ESP_ERROR_CHECK(led_strip_new_rmt_device(&strip_config, &rmt_config, &led_strip));

    /* Clear LED strip (turn off all LEDs) */
    led_strip_clear(led_strip);
}

void set_onboard_led(int r, int g, int b)
{
    led_strip_set_pixel(led_strip, 0, r, g, b);
    led_strip_refresh(led_strip);
}

void clear_onboard_led(void)
{
    led_strip_clear(led_strip);
}