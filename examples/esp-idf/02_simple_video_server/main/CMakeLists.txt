

set(srcs "main.c"
)
set(INCLUDE_DIRS 
    "."
)

set(html_files "../frontend/gzipped/index.html.gz"
               "../frontend/gzipped/loading.jpg.gz"
               "../frontend/gzipped/favicon.ico.gz"
               "../frontend/gzipped/assets/index.js.gz"
               "../frontend/gzipped/assets/index.css.gz")

idf_component_register(SRCS "${srcs}"
                       INCLUDE_DIRS ${INCLUDE_DIRS}
                       PRIV_REQUIRES esp_driver_i2c esp_driver_ledc esp_wifi esp_psram
                                     esp_event esp_http_server esp_netif esp_timer lwip nvs_flash
                       EMBED_FILES ${html_files})
