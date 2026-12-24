#pragma once

// LCD_146, LCD_147, LCD_154, LCD_183, LCD_185, LCD_19, LCD_20, LCD_28, LCD_28_V2, LCD_35
#ifndef LCD_MODULE
#define LCD_MODULE LCD_154
#endif
#include <CamLCD_Panel.h>

// 0 = LVGL Widgets, 1 = swipe between the two photographs.
#ifndef CONFIG_LCD_MODE_IMAGES
#define CONFIG_LCD_MODE_IMAGES 0
#endif
#define CONFIG_LCD_MODE_WIDGETS (!CONFIG_LCD_MODE_IMAGES)
