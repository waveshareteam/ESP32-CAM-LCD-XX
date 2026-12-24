#pragma once

#include <stdint.h>
#include "driver/i2c_master.h"

/* The ESP32-CAM-LCD board connects LCD reset and backlight to its CH32V003. */
void Board_IO_Init(i2c_master_bus_handle_t bus);
void Board_IO_LCD_Reset(void);
void Board_IO_Set_Backlight(uint8_t percent);
