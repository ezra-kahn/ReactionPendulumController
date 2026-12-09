#include <stdio.h>
#include <string.h>
#include <stdint.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/uart.h"

// ===================== CONFIG =====================
#define VESC_UART_NUM      UART_NUM_1
#define VESC_TX_PIN        CONFIG_VESC_TX_PIN
#define VESC_RX_PIN        CONFIG_VESC_RX_PIN
#define VESC_BAUD_RATE     CONFIG_VESC_BAUD_RATE

// ===================== CRC16 (XMODEM) =====================
uint16_t vesc_crc16(const uint8_t *data, int len)
{
    uint16_t crc = 0;
    for (int i = 0; i < len; i++) {
        crc ^= ((uint16_t)data[i]) << 8;
        for (int j = 0; j < 8; j++) {
            if (crc & 0x8000)
                crc = (crc << 1) ^ 0x1021;
            else
                crc <<= 1;
        }
    }
    return crc;
}

// ===================== UART INIT =====================
void vesc_uart_init(void)
{
    uart_config_t config = {
        .baud_rate = VESC_BAUD_RATE,
        .data_bits = UART_DATA_8_BITS,
        .parity    = UART_PARITY_DISABLE,
        .stop_bits = UART_STOP_BITS_1,
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
        .source_clk = UART_SCLK_DEFAULT
    };

    uart_driver_install(VESC_UART_NUM, 4096, 4096, 0, NULL, 0);
    uart_param_config(VESC_UART_NUM, &config);
    uart_set_pin(VESC_UART_NUM, VESC_TX_PIN, VESC_RX_PIN,
                 UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
}

// ===================== BYTE ESCAPE =====================
static int vesc_escape_byte(uint8_t *out, int idx, uint8_t b)
{
    switch (b) {
        case 0x02:
            out[idx++] = 0x04;
            out[idx++] = 0x32;
            break;
        case 0x03:
            out[idx++] = 0x04;
            out[idx++] = 0x33;
            break;
        case 0x04:
            out[idx++] = 0x04;
            out[idx++] = 0x34;
            break;
        default:
            out[idx++] = b;
            break;
    }
    return idx;
}

// ===================== PACKET BUILDER (FIXED) =====================
int vesc_build_packet(uint8_t *out, const uint8_t *payload, int len)
{
    int idx = 0;

    if (len <= 255) {
        out[idx++] = 0x02;           // Short packet start
        out[idx++] = (uint8_t)len;   // Length byte
    } else {
        // Long packet (rarely needed)
        out[idx++] = 0x03;
        out[idx++] = (len >> 8) & 0xFF;
        out[idx++] = len & 0xFF;
    }

    // Raw payload (no escaping)
    memcpy(&out[idx], payload, len);
    idx += len;

    // CRC (raw, no escaping)
    uint16_t crc = vesc_crc16(payload, len);
    out[idx++] = (crc >> 8) & 0xFF;
    out[idx++] = crc & 0xFF;

    // End byte
    out[idx++] = 0x03;

    return idx;
}

// ===================== FLOAT ENCODING =====================
void encode_float32(uint8_t *buf, float value)
{
    union {
        float f;
        uint32_t u;
    } v;

    v.f = value;

    buf[0] = (v.u >> 24) & 0xFF;
    buf[1] = (v.u >> 16) & 0xFF;
    buf[2] = (v.u >> 8) & 0xFF;
    buf[3] = (v.u) & 0xFF;
}

void encode_int32(uint8_t *buf, int32_t value)
{
    buf[0] = (value >> 24) & 0xFF;
    buf[1] = (value >> 16) & 0xFF;
    buf[2] = (value >> 8)  & 0xFF;
    buf[3] =  value        & 0xFF;
}

void vesc_set_current(float amps)
{
    uint8_t payload[5];

    payload[0] = 6; // COMM_SET_CURRENT
    encode_int32(&payload[1], (int32_t)(amps * 1000.0f));

    uint8_t packet[32];
    int len = vesc_build_packet(packet, payload, 5);

    int written = uart_write_bytes(VESC_UART_NUM, (const char *)packet, len);
    if (written != len) {
        // handle write error
    }
}

// ===================== UART READ =====================
int vesc_read(uint8_t *data, int max_len)
{
    return uart_read_bytes(VESC_UART_NUM, data, max_len, pdMS_TO_TICKS(100));
}



// ===================== VESC GET VALUES RESPONSE PARSER =====================
// VESC V7.0 COMM_GET_VALUES (cmd 0x04) response payload layout (big-endian):
//
//  Offset  Size  Type     Field
//  ------  ----  ----     -----
//   0       1    uint8    command echo (0x04)
//   1       4    int16    temp_mos       (×10)
//   3       2    int16    temp_motor     (×10)   <- 3, not 5 — see note
//   5       4    int32    avg_motor_current (×100)
//   9       4    int32    avg_input_current (×100)
//  13       4    int32    avg_id         (×100)
//  17       4    int32    avg_iq         (×100)
//  21       2    int16    duty_cycle     (×1000)
//  23       4    int32    rpm            ← electrical RPM (raw int32)
//  27       4    int32    v_in           (×10)
//  31       4    int32    amp_hours      (×10000)
//  ...      ...  ...      (remaining fields not needed here)
//
// Note: temp_mos and temp_motor are each 2 bytes (int16), not 4.

#define COMM_GET_VALUES     0x04
#define RPM_OFFSET          23   // byte offset of rpm field in payload

// ===================== REQUEST: SEND COMM_GET_VALUES =====================
static void vesc_request_values(void)
{
    uint8_t payload[1] = { COMM_GET_VALUES };
    uint8_t packet[16];
    int len = vesc_build_packet(packet, payload, 1);
    uart_write_bytes(VESC_UART_NUM, (const char *)packet, len);
}

// ===================== RESPONSE PARSER =====================
// Returns true and writes electrical RPM into *out_rpm on success.
// Returns false if the packet is malformed or too short.
static bool vesc_parse_rpm(const uint8_t *buf, int buf_len, int32_t *out_rpm)
{
    // Minimum packet: 0x02 + len(1) + payload(≥28) + crc(2) + 0x03
    if (buf_len < 34) return false;

    // Validate framing bytes
    if (buf[0] != 0x02) return false;

    uint8_t payload_len = buf[1];
    if (buf_len < (int)(2 + payload_len + 2 + 1)) return false;

    // Payload starts at buf[2]
    const uint8_t *payload = &buf[2];

    // Verify command echo
    if (payload[0] != COMM_GET_VALUES) return false;

    // Validate CRC
    uint16_t crc_recv = ((uint16_t)buf[2 + payload_len] << 8)
                      |  (uint16_t)buf[2 + payload_len + 1];
    uint16_t crc_calc = vesc_crc16(payload, payload_len);
    if (crc_recv != crc_calc) return false;

    // Verify end byte
    if (buf[2 + payload_len + 2] != 0x03) return false;

    // Extract RPM (big-endian int32 at RPM_OFFSET within payload)
    if (payload_len < (RPM_OFFSET + 4)) return false;

    int32_t rpm = ((int32_t)payload[RPM_OFFSET]     << 24)
                | ((int32_t)payload[RPM_OFFSET + 1] << 16)
                | ((int32_t)payload[RPM_OFFSET + 2] <<  8)
                |  (int32_t)payload[RPM_OFFSET + 3];

    *out_rpm = rpm;
    return true;
}

// ===================== PUBLIC API =====================
// Sends a COMM_GET_VALUES request and reads back the electrical RPM.
// Returns true on success, false on timeout or parse failure.
// 'timeout_ms' controls how long to wait for the full response.
bool vesc_get_electrical_rpm(int32_t *out_rpm, uint32_t timeout_ms)
{
    // Flush any stale bytes in the RX buffer
    uart_flush_input(VESC_UART_NUM);

    // Send the request
    vesc_request_values();

    // Read response (COMM_GET_VALUES reply is ~70 bytes in practice)
    uint8_t buf[128];
    int received = uart_read_bytes(VESC_UART_NUM, buf, sizeof(buf),
                                   pdMS_TO_TICKS(timeout_ms));
    if (received <= 0) return false;

    return vesc_parse_rpm(buf, received, out_rpm);
}







// #include <stdio.h>
// #include <string.h>
// #include <stdint.h>
//
// #include "freertos/FreeRTOS.h"
// #include "freertos/task.h"
// #include "driver/uart.h"
//
// // ===================== CONFIG =====================
// #define VESC_UART_NUM      UART_NUM_1
// #define VESC_TX_PIN        CONFIG_VESC_TX_PIN
// #define VESC_RX_PIN        CONFIG_VESC_RX_PIN
// #define VESC_BAUD_RATE     CONFIG_VESC_BAUD_RATE
//
// // ===================== CRC16 (XMODEM) =====================
// uint16_t vesc_crc16(const uint8_t *data, int len)
// {
//     uint16_t crc = 0;
//     for (int i = 0; i < len; i++) {
//         crc ^= ((uint16_t)data[i]) << 8;
//         for (int j = 0; j < 8; j++) {
//             if (crc & 0x8000)
//                 crc = (crc << 1) ^ 0x1021;
//             else
//                 crc <<= 1;
//         }
//     }
//     return crc;
// }
//
// static int vesc_append_byte(uint8_t *out, int idx, uint8_t b)
// {
//     if (b == 0x02) {
//         out[idx++] = 0x04;
//         out[idx++] = 0x32;
//     } else if (b == 0x03) {
//         out[idx++] = 0x04;
//         out[idx++] = 0x33;
//     } else if (b == 0x04) {
//         out[idx++] = 0x04;
//         out[idx++] = 0x34;
//     } else {
//         out[idx++] = b;
//     }
//     return idx;
// }
//
// // ===================== UART INIT =====================
// void vesc_uart_init(void)
// {
//     uart_config_t config = {
//         .baud_rate = VESC_BAUD_RATE,
//         .data_bits = UART_DATA_8_BITS,
//         .parity    = UART_PARITY_DISABLE,
//         .stop_bits = UART_STOP_BITS_1,
//         .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
//         .source_clk = UART_SCLK_DEFAULT
//     };
//
//     uart_driver_install(VESC_UART_NUM, 4096, 4096, 0, NULL, 0);
//     uart_param_config(VESC_UART_NUM, &config);
//     uart_set_pin(VESC_UART_NUM, VESC_TX_PIN, VESC_RX_PIN,
//                  UART_PIN_NO_CHANGE, UART_PIN_NO_CHANGE);
// }
//
// // ===================== PACKET BUILDER =====================
// int vesc_build_packet(uint8_t *out, const uint8_t *payload, int len)
// {
//     int idx = 0;
//
//     out[idx++] = 0x02; // START
//
//     out[idx++] = (uint8_t)len;
//
//     memcpy(&out[idx], payload, len);
//     idx += len;
//
//     uint16_t crc = vesc_crc16(payload, len);
//
//     out[idx++] = (crc >> 8) & 0xFF;
//     out[idx++] = (crc & 0xFF);
//
//     out[idx++] = 0x03; // END
//
//     return idx;
// }
//
// // ===================== FLOAT ENCODING (VESC uses big-endian) =====================
// void encode_float32(uint8_t *buf, float value)
// {
//     union {
//         float f;
//         uint32_t u;
//     } v;
//
//     v.f = value;
//
//     // VESC expects big-endian float
//     buf[0] = (v.u >> 24) & 0xFF;
//     buf[1] = (v.u >> 16) & 0xFF;
//     buf[2] = (v.u >> 8) & 0xFF;
//     buf[3] = (v.u) & 0xFF;
// }
//
// // ===================== ⭐ NEW: SET CURRENT COMMAND =====================
// // COMM_SET_CURRENT = 6
// void vesc_set_current(float amps)
// {
//     uint8_t payload[5];
//
//     payload[0] = 6; // COMM_SET_CURRENT
//     encode_float32(&payload[1], amps);
//
//     uint8_t packet[64];
//     int len = vesc_build_packet(packet, payload, 5);
//
//     uart_write_bytes(VESC_UART_NUM, (const char *)packet, len);
// }
//
// // ===================== UART READ =====================
// int vesc_read(uint8_t *data, int max_len)
// {
//     return uart_read_bytes(VESC_UART_NUM, data, max_len, pdMS_TO_TICKS(100));
// }
//


// #include "vesc_uart.h"
//
// #include <string.h>
//
// #include "driver/uart.h"
// #include "esp_log.h"
//
// #define VESC_TX_BUF_SIZE 256
// #define VESC_RX_BUF_SIZE 256
//
// #define PACKET_START 0x02
// #define PACKET_END   0x03
//
// #define COMM_GET_VALUES 4
// #define COMM_SET_DUTY 5
// #define COMM_SET_CURRENT 6
// #define COMM_SET_RPM 8
//
// static const char *TAG = "vesc_uart";
//
// static uart_port_t s_uart;
//
// static uint16_t crc16(const uint8_t *buf, uint16_t len)
// {
//     uint16_t crc = 0;
//
//     for (uint16_t i = 0; i < len; i++) {
//         crc ^= ((uint16_t)buf[i]) << 8;
//
//         for (uint8_t j = 0; j < 8; j++) {
//             if (crc & 0x8000) {
//                 crc = (crc << 1) ^ 0x1021;
//             } else {
//                 crc <<= 1;
//             }
//         }
//     }
//
//     return crc;
// }
//
// static void buffer_append_int32(uint8_t *buffer, int32_t number, int32_t *index)
// {
//     buffer[(*index)++] = (number >> 24) & 0xFF;
//     buffer[(*index)++] = (number >> 16) & 0xFF;
//     buffer[(*index)++] = (number >> 8) & 0xFF;
//     buffer[(*index)++] = number & 0xFF;
// }
//
// static int32_t buffer_get_int32(const uint8_t *buffer, int32_t *index)
// {
//     int32_t res =
//         ((uint32_t)buffer[*index] << 24) |
//         ((uint32_t)buffer[*index + 1] << 16) |
//         ((uint32_t)buffer[*index + 2] << 8) |
//         ((uint32_t)buffer[*index + 3]);
//
//     *index += 4;
//
//     return res;
// }
//
// static bool send_packet(const uint8_t *payload, uint8_t len)
// {
//     uint8_t tx[VESC_TX_BUF_SIZE];
//
//     uint16_t crc = crc16(payload, len);
//
//     int32_t idx = 0;
//
//     tx[idx++] = PACKET_START;
//     tx[idx++] = len;
//
//     memcpy(&tx[idx], payload, len);
//     idx += len;
//
//     tx[idx++] = (crc >> 8) & 0xFF;
//     tx[idx++] = crc & 0xFF;
//
//     tx[idx++] = PACKET_END;
//
//     int written = uart_write_bytes(s_uart, (const char *)tx, idx);
//
//     return written == idx;
// }
//
// static bool recv_packet(uint8_t *payload, uint8_t *payload_len)
// {
//     uint8_t hdr[2];
//
//     int r = uart_read_bytes(s_uart, hdr, 2, pdMS_TO_TICKS(100));
//
//     if (r != 2) {
//         return false;
//     }
//
//     if (hdr[0] != PACKET_START) {
//         return false;
//     }
//
//     uint8_t len = hdr[1];
//
//     uint8_t rx[VESC_RX_BUF_SIZE];
//
//     r = uart_read_bytes(s_uart, rx, len + 3, pdMS_TO_TICKS(100));
//
//     if (r != (len + 3)) {
//         return false;
//     }
//
//     uint16_t rx_crc =
//         ((uint16_t)rx[len] << 8) |
//         rx[len + 1];
//
//     uint16_t calc_crc = crc16(rx, len);
//
//     if (rx[len + 2] != PACKET_END) {
//         return false;
//     }
//
//     if (rx_crc != calc_crc) {
//         return false;
//     }
//
//     memcpy(payload, rx, len);
//     *payload_len = len;
//
//     return true;
// }
//
// bool vesc_uart_init(
//     uart_port_t uart_num,
//     int tx_pin,
//     int rx_pin,
//     int baudrate
// )
// {
//     s_uart = uart_num;
//
//     uart_config_t cfg = {
//         .baud_rate = baudrate,
//         .data_bits = UART_DATA_8_BITS,
//         .parity = UART_PARITY_DISABLE,
//         .stop_bits = UART_STOP_BITS_1,
//         .flow_ctrl = UART_HW_FLOWCTRL_DISABLE,
//         .source_clk = UART_SCLK_APB,
//     };
//
//     ESP_ERROR_CHECK(uart_param_config(s_uart, &cfg));
//
//     ESP_ERROR_CHECK(
//         uart_set_pin(
//             s_uart,
//             tx_pin,
//             rx_pin,
//             UART_PIN_NO_CHANGE,
//             UART_PIN_NO_CHANGE
//         )
//     );
//
//     ESP_ERROR_CHECK(
//         uart_driver_install(
//             s_uart,
//             1024,
//             0,
//             0,
//             NULL,
//             0
//         )
//     );
//
//     return true;
// }
//
// bool vesc_set_current(float current)
// {
//     uint8_t payload[16];
//
//     int32_t idx = 0;
//
//     payload[idx++] = COMM_SET_CURRENT;
//
//     buffer_append_int32(
//         payload,
//         (int32_t)(current * 1000.0f),
//         &idx
//     );
//
//     return send_packet(payload, idx);
// }
//
// bool vesc_set_duty(float duty)
// {
//     uint8_t payload[16];
//
//     int32_t idx = 0;
//
//     payload[idx++] = COMM_SET_DUTY;
//
//     buffer_append_int32(
//         payload,
//         (int32_t)(duty * 100000.0f),
//         &idx
//     );
//
//     return send_packet(payload, idx);
// }
//
// bool vesc_set_rpm(int rpm)
// {
//     uint8_t payload[16];
//
//     int32_t idx = 0;
//
//     payload[idx++] = COMM_SET_RPM;
//
//     buffer_append_int32(payload, rpm, &idx);
//
//     return send_packet(payload, idx);
// }
//
// bool vesc_get_values(vesc_values_t *values)
// {
//     uint8_t cmd = COMM_GET_VALUES;
//
//     if (!send_packet(&cmd, 1)) {
//         return false;
//     }
//
//     uint8_t payload[128];
//     uint8_t len = 0;
//
//     if (!recv_packet(payload, &len)) {
//         return false;
//     }
//
//     int32_t idx = 1;
//
//     idx += 4 * 5;
//
//     int32_t motor_current = buffer_get_int32(payload, &idx);
//     idx += 4;
//
//     idx += 4 * 4;
//
//     int32_t rpm = buffer_get_int32(payload, &idx);
//
//     idx += 4;
//
//     int32_t vin = buffer_get_int32(payload, &idx);
//
//     values->motor_current = motor_current / 100.0f;
//     values->rpm = rpm;
//     values->input_voltage = vin / 10.0f;
//
//     values->duty_cycle = 0.0f;
//
//     return true;
// }