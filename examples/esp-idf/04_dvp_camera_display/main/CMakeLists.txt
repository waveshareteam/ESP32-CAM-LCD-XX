# REQUIRES must not depend on CONFIG_*: ESP-IDF discovers component
# requirements before sdkconfig is available. Keep the dependency union here.
set(srcs "main.c" "preview_camera.c" "preview_display.c")
set(include_dirs ".")

if(CONFIG_LCD_MODULE_147 OR CONFIG_LCD_MODULE_154 OR CONFIG_LCD_MODULE_19 OR
   CONFIG_LCD_MODULE_20 OR CONFIG_LCD_MODULE_28 OR CONFIG_LCD_MODULE_28_V2)
    # These SPI modules share the camera pipeline and CH32 carrier wiring.
    set(variant "variants/spi_camera")
    list(APPEND srcs "${variant}/Board_IO.c"
                     "${variant}/LCD_Driver/Display_SPI.c")
    if(CONFIG_LCD_MODULE_147)
        list(APPEND srcs "${variant}/LCD_Driver/esp_lcd_jd9853.c")
    endif()
elseif(CONFIG_LCD_MODULE_183)
    set(variant "variants/1_83")
    list(APPEND srcs "${variant}/Board_IO.c"
                     "${variant}/LCD_Driver/Display_ST7789.c")
elseif(CONFIG_LCD_MODULE_185)
    set(variant "variants/1_85")
    list(APPEND srcs "${variant}/LCD_Driver/ST77916.c"
                     "${variant}/LCD_Driver/esp_lcd_st77916/esp_lcd_st77916.c")
    list(APPEND include_dirs "${variant}/LCD_Driver/esp_lcd_st77916")
elseif(CONFIG_LCD_MODULE_35)
    set(variant "variants/3_5")
    list(APPEND srcs "${variant}/Board_IO.c"
                     "${variant}/LCD_Driver/Display_ST7796.c")
else()
    # Also used during the initial requirements scan, before Kconfig is loaded.
    set(variant "variants/1_46")
    list(APPEND srcs "${variant}/Board_IO.c"
                     "${variant}/LCD_Driver/Display_SPD2010.c"
                     "${variant}/LCD_Driver/esp_lcd_spd2010/esp_lcd_spd2010.c"
                     "${variant}/Touch_Driver/Touch_SPD2010.c")
    list(APPEND include_dirs "${variant}/LCD_Driver/esp_lcd_spd2010"
                             "${variant}/Touch_Driver")
endif()

list(APPEND srcs "${variant}/camera_preview.c")
list(APPEND include_dirs "${variant}" "${variant}/LCD_Driver")

idf_component_register(
    SRCS ${srcs}
    INCLUDE_DIRS ${include_dirs}
    REQUIRES esp32-camera esp_jpeg esp_lcd_st7796
             esp_driver_gpio esp_driver_i2c esp_driver_ledc esp_driver_spi
             esp_lcd esp_timer
)
