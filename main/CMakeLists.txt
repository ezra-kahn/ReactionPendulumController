idf_component_register(SRCS "main.c" "wifi.c" "i2c.c" "rotation_sensing.c" "vesc_uart.c" "reaction_control.c" "telemetry.c" "calibration.c" "LED.c"
        PRIV_REQUIRES esp_wifi nvs_flash esp_driver_i2c esp_driver_uart esp_driver_gpio led_strip mdns
        INCLUDE_DIRS ".")