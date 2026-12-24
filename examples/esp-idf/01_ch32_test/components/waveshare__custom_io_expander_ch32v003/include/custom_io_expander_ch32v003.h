/*
 * SPDX-FileCopyrightText: 2022 Espressif Systems (Shanghai) CO LTD
 *
 * SPDX-License-Identifier: Apache-2.0
 */

#pragma once

#include <stdint.h>
#include "esp_err.h"
#include "driver/i2c_master.h"
#include "esp_io_expander.h"

#ifdef __cplusplus
extern "C" {
#endif

esp_err_t custom_io_expander_new_i2c_ch32v003(i2c_master_bus_handle_t i2c_bus,
                                               uint32_t dev_addr,
                                               esp_io_expander_handle_t *handle_ret);
esp_err_t custom_io_expander_set_pwm(esp_io_expander_t *handle, uint8_t value);
esp_err_t custom_io_expander_get_adc(esp_io_expander_t *handle, uint16_t *adc_value);
esp_err_t custom_io_expander_get_int(esp_io_expander_t *handle, uint8_t *int_value);

#define CUSTOM_IO_EXPANDER_I2C_CH32V003_ADDRESS    (0x24)

#ifdef __cplusplus
}
#endif
