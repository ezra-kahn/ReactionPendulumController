#include <reaction_control.h>
#include <string.h>
#include <tgmath.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "lwip/sockets.h"

#define PORT 3333

void handle_recv(int sock, const char* buf, int len)
{
    ESP_LOGI("Telemetry", "Received %d bytes", len);
    ESP_LOGI("Telemetry", "Command %d", buf[0]);
    switch (buf[0])
    {
        case 0x1: // Enable Reaction Brake
            set_braking(!is_braking());
            // if (is_braking())
            // {
            //     send(sock, "Braking enabled\n", 17, 0);
            //     ESP_LOGI("Telemetry", "Braking enabled");
            // } else
            // {
            //     send(sock, "Braking disabled\n", 18, 0);
            //     ESP_LOGI("Telemetry", "Braking disabled");
            // }

            break;
        case 0x2: // Set Controller Params
            uint32_t bits;

            control_params_t params;
            _Static_assert(sizeof(control_params_t) == 8 * sizeof(float),
               "control_params_t must be exactly 8 floats");

            bool allocated = false;
            if (len < sizeof(params) + 1)
            {
                char* new_buf = malloc(sizeof(params) + 1);
                allocated = true;
                memcpy(new_buf, buf, len);
                while (len < sizeof(params) + 1)
                {
                    const int r = recv(sock, (void*) new_buf + len, sizeof(params) + 1 - len, 0);
                    if (r < 0) return;
                    len += r;
                }
                buf = new_buf;
            }

            constexpr size_t num_floats = sizeof(params) / sizeof(float);

            for (int i = 0; i < num_floats; i++)
            {
                memcpy(&bits, buf + 1 + i * sizeof(uint32_t), sizeof(uint32_t));
                bits = ntohl(bits);
                memcpy((float*)&params + i, &bits, sizeof(float));
            }

            if (allocated) free((void*)buf);

            config_reaction_params(&params);

            char buffer[60];
            snprintf(buffer, sizeof(buffer), "Set P = %.2f, D = %.2f, Base Current = %.2f", params.p, params.d, params.base_current);

            send(sock, buffer, strlen(buffer), 0);
            break;
        case 0x3: // kick
            kick();
            send(sock, "Kicked\n", 8, 0);
            break;
        case 0x4: // toggle halt
            set_halted(!is_halted());
            break;
        default: return;
    }
}

static bool connected = false;

void transmit_data_task(void* sock_ptr)
{
    int sock = *((int*)sock_ptr);
    while (connected)
    {
        float angle = get_angle();
        float vel = get_vel();

        char buffer[2 + 2 * sizeof(uint32_t)];

        buffer[0] = 0x01; // message type
        buffer[1] = (char) ( is_braking() |
                             is_halted() << 1 |
                             is_swinging() << 2);

        uint32_t angle_bits;
        uint32_t vel_bits;

        // safely reinterpret float bits
        memcpy(&angle_bits, &angle, sizeof(float));
        memcpy(&vel_bits, &vel, sizeof(float));

        // convert to network byte order
        angle_bits = htonl(angle_bits);
        vel_bits = htonl(vel_bits);

        // copy into buffer
        memcpy(buffer + 2, &angle_bits, sizeof(uint32_t));
        memcpy(buffer + 2 + sizeof(uint32_t), &vel_bits, sizeof(uint32_t));

        send(sock, buffer, sizeof(buffer), 0);

        vTaskDelay(pdMS_TO_TICKS(10));
    }
    vTaskDelete(NULL);
 }

void tcp_server_task(void *pvParameters)
{
    char rx_buffer[128];
    struct sockaddr_in dest_addr = {0};
    dest_addr.sin_family = AF_INET;
    dest_addr.sin_addr.s_addr = htonl(INADDR_ANY);
    dest_addr.sin_port = htons(PORT);

    // Set socket options and bind
    int listen_sock = socket(AF_INET, SOCK_STREAM, IPPROTO_IP);
    if (listen_sock < 0) {
        ESP_LOGE("TCP Server", "socket() failed");
        return;
    }

    int err = bind(listen_sock,
                   (struct sockaddr *)&dest_addr,
                   sizeof(dest_addr));
    if (err != 0) {
        ESP_LOGE("TCP Server", "bind failed: errno=%d", errno);
        close(listen_sock);
        return;
    }

    err = listen(listen_sock, 1);
    if (err != 0) {
        ESP_LOGE("TCP Server", "listen failed: errno=%d", errno);
        close(listen_sock);
        return;
    }

    ESP_LOGI("TCP Server", "Waiting for client connection...");

    while (1) {
        struct sockaddr_storage source_addr;
        int sock = accept(listen_sock, (struct sockaddr *)&source_addr, (socklen_t[]){sizeof(source_addr)});
        ESP_LOGI("TCP Server", "Accepted connection from %d", sock);

        TaskHandle_t transmit_task_handle;
        int* sock_ptr = malloc(sizeof(int));
        *sock_ptr = sock;
        connected = true;

        xTaskCreate(transmit_data_task, "transmit_data_task", 2048, sock_ptr, 1, &transmit_task_handle);
        while (1) {
            int len = recv(sock, rx_buffer, sizeof(rx_buffer) - 1, 0);
            if (len <= 0) break;
            handle_recv(sock, rx_buffer, len);
        }
        set_halted(true); // Halt on controller disconnect
        free(sock_ptr);
        connected = false;
        ESP_LOGI("TCP Server", "Closing connection");
        close(sock);
    }
}
