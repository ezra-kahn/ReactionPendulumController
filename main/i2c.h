//
// Created by Ezra Kahn on 5/26/26.
//

#ifndef I2C_POSITION_SENSOR_H
#define I2C_POSITION_SENSOR_H

#include <stdint.h>
static const char *TAG = "I2C Sensor";

#define I2C_MASTER_SCL_IO           CONFIG_I2C_MASTER_SCL       /*!< GPIO number used for I2C master clock */
#define I2C_MASTER_SDA_IO           CONFIG_I2C_MASTER_SDA       /*!< GPIO number used for I2C master data  */
#define I2C_MASTER_NUM              I2C_NUM_0                   /*!< I2C port number for master dev */
#define I2C_MASTER_FREQ_HZ          CONFIG_I2C_MASTER_FREQUENCY /*!< I2C master clock frequency */
#define I2C_MASTER_TX_BUF_DISABLE   0                           /*!< I2C master doesn't need buffer */
#define I2C_MASTER_RX_BUF_DISABLE   0                           /*!< I2C master doesn't need buffer */
#define I2C_MASTER_TIMEOUT_MS       1000

#define AS5600_SENSOR_ADDR          0x36        /*!< Address of the MPU9250 sensor */
#define AS5600_ANGLE_REG_ADDR       0x0E

void i2c_init(void);
void i2c_deinit(void);
uint16_t read_pos_sensor_angle(void);

#endif //I2C_POSITION_SENSOR_H
