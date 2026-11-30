idf_component_register(
    SRCS "camera_main.c" "camera_http.c" "camera_wifi.c" "inmp441.c" "microphone_http.c"
    EMBED_TXTFILES "microphone.html"
    INCLUDE_DIRS "."
    PRIV_REQUIRES bootloader_support esp_driver_gpio esp_driver_i2s esp_event esp_http_server esp_netif esp_psram esp_wifi nvs_flash
)
