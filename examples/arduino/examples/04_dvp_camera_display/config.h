#pragma once

// LCD_146, LCD_147, LCD_154, LCD_183, LCD_185, LCD_19, LCD_20, LCD_28, LCD_28_V2, LCD_35
#ifndef LCD_MODULE
#define LCD_MODULE LCD_28_V2
#endif
#include <CamLCD_Panel.h>
// The preview drivers specify their own landscape dimensions after rotation.
#undef LCD_H_RES
#undef LCD_V_RES

#define CONFIG_PREVIEW_KEEP_ASPECT 1
#define CONFIG_PREVIEW_28_PANEL_60HZ 0
#define CONFIG_PREVIEW_28_SCAN_FIT 0
#define CONFIG_PREVIEW_QSPI_TE 0
#define CONFIG_EXAMPLE_CAMERA_XCLK_FREQ_HZ 20000000

#if CONFIG_PREVIEW_28_SCAN_FIT && (!CONFIG_PREVIEW_KEEP_ASPECT || CONFIG_PREVIEW_28_PANEL_60HZ || !(CONFIG_LCD_MODULE_28 || CONFIG_LCD_MODULE_28_V2))
#error "Scan fit requires a 2.8-inch LCD with aspect ratio enabled and 60 Hz disabled"
#endif
#if CONFIG_PREVIEW_QSPI_TE && !(CONFIG_LCD_MODULE_146 || CONFIG_LCD_MODULE_185)
#error "GPIO12 TE synchronization requires a QSPI panel with TE connected"
#endif
