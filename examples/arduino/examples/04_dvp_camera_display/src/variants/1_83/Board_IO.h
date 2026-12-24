#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "driver/i2c_master.h"
#include "esp_err.h"

#define I2C_MASTER_NUM I2C_NUM_0

/* I2C0 is shared by the CH32 I/O expander and camera SCCB. */
esp_err_t I2C_Init(void);

/* LCD reset, backlight and camera PWDN are controlled by the CH32V003. */
esp_err_t Board_IO_Init(void);
esp_err_t Board_IO_LCD_Reset(void);
esp_err_t Board_IO_Set_Backlight(uint8_t percent);
esp_err_t Board_IO_SetCameraPower(bool enabled);
