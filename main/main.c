#include <calibration.h>
#include <esp_log.h>
#include <esp_log_level.h>
#include <freertos/FreeRTOS.h>
#include <FreeRTOSConfig.h>
#include <LED.h>
#include <portmacro.h>
#include <freertos/task.h>

#include "nvs_flash.h"
#include "wifi.h"
#include "vesc_uart.h"
#include "rotation_sensing.h"
#include "reaction_control.h"
#include "telemetry.h"
#include "mdns.h"


void rpm_task(void *pvParameters)
{
    TickType_t last_wake_time = xTaskGetTickCount();
    while (1)
    {
        int32_t erpm = 0;
        if (vesc_get_electrical_rpm(&erpm, 100)) {
            // Convert to mechanical RPM if needed:
            // mechanical_rpm = erpm / pole_pairs;
            ESP_LOGI("VESC", "Electrical RPM: %" PRId32, erpm);
            store_rpm(erpm);
        } else {
            ESP_LOGE("VESC", "Failed to read RPM");
        }
        vTaskDelayUntil(&last_wake_time, pdMS_TO_TICKS(50));
    }
}

void app_main(void)
{
    //Initialize NVS
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);

    if (CONFIG_LOG_MAXIMUM_LEVEL > CONFIG_LOG_DEFAULT_LEVEL) {
        /* If you only want to open more logs in the wifi module, you need to make the max level greater than the default level,
         * and call esp_log_level_set() before esp_wifi_init() to improve the log level of the wifi module. */
        esp_log_level_set("wifi", CONFIG_LOG_MAXIMUM_LEVEL);
    }

    configure_led();

    //Initialize Wifi
    // ESP_LOGI("wifi", "ESP_WIFI_MODE_STA");
    // wifi_init_sta();

    ESP_LOGI("wifi", "ESP_WIFI_MODE_SOFTAP");
    wifi_init_softap();

    ESP_ERROR_CHECK(mdns_init());

    ESP_ERROR_CHECK(mdns_hostname_set("esp"));
    ESP_ERROR_CHECK(mdns_instance_name_set("ESP32 Pendulum"));


    setup_rotation_sensing();
    register_direction_change_cb(direction_change_handler);

    // vesc_uart_init(
    //     UART_NUM_1,
    //     CONFIG_VESC_TX_PIN,
    //     CONFIG_VESC_RX_PIN,
    //     CONFIG_VESC_BAUD_RATE
    // );

    vesc_uart_init();

    xTaskCreate(reaction_control_task, "Reaction Control", 2048, NULL, 4, NULL);
    //xTaskCreate(tcp_client_task, "TCP Client Task", 4096, NULL, 2, NULL);
    xTaskCreate(tcp_server_task, "tcp_server", 4096, NULL, 3, NULL);


    create_calibrate_ISR();

    //vesc_set_current(5.0f);

    xTaskCreate(rpm_task, "RPM_TASK", 2048, NULL, 3, NULL);

    while (1) {

        vTaskDelay(pdMS_TO_TICKS(200));
    }
}
