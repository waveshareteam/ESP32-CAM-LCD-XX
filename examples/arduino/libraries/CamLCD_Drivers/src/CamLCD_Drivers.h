#pragma once
#include "sdkconfig.h"
#if !CONFIG_IDF_TARGET_ESP32
#error "ESP32-CAM-LCD-XX requires a classic ESP32 board, e.g. ESP32 Dev Module"
#endif
#include "custom_io_expander_ch32v003.h"
