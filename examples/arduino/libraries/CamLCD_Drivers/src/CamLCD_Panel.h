#pragma once

#define LCD_146   146
#define LCD_147   147
#define LCD_154   154
#define LCD_183   183
#define LCD_185   185
#define LCD_19     19
#define LCD_20     20
#define LCD_28     28
#define LCD_28_V2 282
#define LCD_35     35

#if LCD_MODULE == LCD_146
#define CONFIG_LCD_MODULE_146 1
#define CONFIG_LCD_MODULE_NAME "1.46-inch SPD2010"
#define LCD_H_RES 412
#define LCD_V_RES 412
#elif LCD_MODULE == LCD_147
#define CONFIG_LCD_MODULE_147 1
#define CONFIG_LCD_MODULE_NAME "1.47-inch JD9853"
#define LCD_H_RES 172
#define LCD_V_RES 320
#elif LCD_MODULE == LCD_154
#define CONFIG_LCD_MODULE_154 1
#define CONFIG_LCD_MODULE_NAME "1.54-inch ST7789S"
#define LCD_H_RES 240
#define LCD_V_RES 240
#elif LCD_MODULE == LCD_183
#define CONFIG_LCD_MODULE_183 1
#define CONFIG_LCD_MODULE_NAME "1.83-inch ST7789P"
#define LCD_H_RES 240
#define LCD_V_RES 284
#elif LCD_MODULE == LCD_185
#define CONFIG_LCD_MODULE_185 1
#define CONFIG_LCD_MODULE_NAME "1.85-inch ST77916"
#define LCD_H_RES 360
#define LCD_V_RES 360
#elif LCD_MODULE == LCD_19
#define CONFIG_LCD_MODULE_19 1
#define CONFIG_LCD_MODULE_NAME "1.9-inch ST7789V2"
#define LCD_H_RES 170
#define LCD_V_RES 320
#elif LCD_MODULE == LCD_20
#define CONFIG_LCD_MODULE_20 1
#define CONFIG_LCD_MODULE_NAME "2-inch ST7789T3"
#define LCD_H_RES 240
#define LCD_V_RES 320
#elif LCD_MODULE == LCD_28
#define CONFIG_LCD_MODULE_28 1
#define CONFIG_LCD_MODULE_NAME "2.8-inch V1 ST7789"
#define LCD_H_RES 240
#define LCD_V_RES 320
#elif LCD_MODULE == LCD_28_V2
#define CONFIG_LCD_MODULE_28_V2 1
#define CONFIG_LCD_MODULE_NAME "2.8-inch V2 ST7789"
#define LCD_H_RES 240
#define LCD_V_RES 320
#elif LCD_MODULE == LCD_35
#define CONFIG_LCD_MODULE_35 1
#define CONFIG_LCD_MODULE_NAME "3.5-inch ST7796S"
#define LCD_H_RES 320
#define LCD_V_RES 480
#else
#error "Select a supported LCD_MODULE in config.h"
#endif
