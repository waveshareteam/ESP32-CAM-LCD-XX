idf_component_register(
    SRCS "main.c" "CH32V003/ch32v003.c"
    PRIV_INCLUDE_DIRS "CH32V003"
    PRIV_REQUIRES esp_driver_i2c
)
