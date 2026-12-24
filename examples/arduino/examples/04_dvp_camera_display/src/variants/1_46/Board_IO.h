#pragma once

#include <stdbool.h>
#include <stdint.h>
#include "esp_err.h"

/* The ESP32-CAM-LCD board connects LCD reset and backlight to its CH32V003. */
void Board_IO_Init(void);
void Board_IO_LCD_Reset(void);
void Board_IO_Set_Backlight(uint8_t percent);
esp_err_t Board_IO_SetCameraPower(bool enabled);
