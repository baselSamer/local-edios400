#include <stdint.h>

#include "board_pins.h"
#include "camera_http.h"
#include "driver/gpio.h"
#include "esp_camera.h"
#include "esp_log.h"
#include "esp_psram.h"
#include "camera_wifi.h"

static const char *TAG = "edios_camera";

static const camera_config_t camera_config = {
    .pin_pwdn = CAMERA_GPIO_PWDN,
    .pin_reset = CAMERA_GPIO_RESET,
    .pin_xclk = CAMERA_GPIO_XCLK,
    .pin_sccb_sda = CAMERA_GPIO_SCCB_SDA,
    .pin_sccb_scl = CAMERA_GPIO_SCCB_SCL,
    .pin_d0 = CAMERA_GPIO_D0,
    .pin_d1 = CAMERA_GPIO_D1,
    .pin_d2 = CAMERA_GPIO_D2,
    .pin_d3 = CAMERA_GPIO_D3,
    .pin_d4 = CAMERA_GPIO_D4,
    .pin_d5 = CAMERA_GPIO_D5,
    .pin_d6 = CAMERA_GPIO_D6,
    .pin_d7 = CAMERA_GPIO_D7,
    .pin_vsync = CAMERA_GPIO_VSYNC,
    .pin_href = CAMERA_GPIO_HREF,
    .pin_pclk = CAMERA_GPIO_PCLK,
    .xclk_freq_hz = CAMERA_XCLK_HZ,
    .ledc_timer = LEDC_TIMER_0,
    .ledc_channel = LEDC_CHANNEL_0,
    .pixel_format = PIXFORMAT_JPEG,
    .frame_size = FRAMESIZE_QVGA,
    .jpeg_quality = 12,
    .fb_count = 1,
    .fb_location = CAMERA_FB_IN_PSRAM,
    .grab_mode = CAMERA_GRAB_WHEN_EMPTY,
};

static bool board_pins_are_valid(void)
{
    const int pins[] = {
        camera_config.pin_pwdn, camera_config.pin_reset, camera_config.pin_xclk,
        camera_config.pin_sccb_sda, camera_config.pin_sccb_scl,
        camera_config.pin_d0, camera_config.pin_d1, camera_config.pin_d2,
        camera_config.pin_d3, camera_config.pin_d4, camera_config.pin_d5,
        camera_config.pin_d6, camera_config.pin_d7, camera_config.pin_vsync,
        camera_config.pin_href, camera_config.pin_pclk,
    };
    uint64_t assigned = 0;

    for (size_t index = 0; index < sizeof(pins) / sizeof(pins[0]); index++) {
        const int pin = pins[index];
        if (index < 2 && pin == -1) {
            continue;
        }
        if (!GPIO_IS_VALID_GPIO(pin) || (index < 5 && !GPIO_IS_VALID_OUTPUT_GPIO(pin))) {
            return false;
        }
        const uint64_t mask = UINT64_C(1) << pin;
        if (assigned & mask) {
            return false;
        }
        assigned |= mask;
    }
    const int microphone_pins[] = { MICROPHONE_GPIO_SCK, MICROPHONE_GPIO_WS, MICROPHONE_GPIO_SD };
    for (size_t index = 0; index < sizeof(microphone_pins) / sizeof(microphone_pins[0]); index++) {
        const int pin = microphone_pins[index];
        if (!GPIO_IS_VALID_GPIO(pin) || (index < 2 && !GPIO_IS_VALID_OUTPUT_GPIO(pin))) {
            return false;
        }
        const uint64_t mask = UINT64_C(1) << pin;
        if (assigned & mask) {
            ESP_LOGE(TAG, "INMP441 GPIO %d is assigned to another signal.", pin);
            return false;
        }
        assigned |= mask;
    }
    return camera_config.xclk_freq_hz > 0;
}

void app_main(void)
{
    if (!board_pins_are_valid()) {
        ESP_LOGW(TAG, "Check the camera and microphone pin assignments in board_pins.h.");
        return;
    }

    if (!esp_psram_is_initialized()) {
        ESP_LOGE(TAG, "PSRAM is unavailable. Check the board's PSRAM configuration.");
        return;
    }
    ESP_LOGI(TAG, "PSRAM: %zu bytes", esp_psram_get_size());

    esp_err_t err = esp_camera_init(&camera_config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Camera initialization failed: %s", esp_err_to_name(err));
        return;
    }

    camera_fb_t *frame = esp_camera_fb_get();
    const bool first_jpeg_ok = camera_frame_is_jpeg(frame);
    if (first_jpeg_ok) {
        ESP_LOGI(TAG, "First JPEG: %zu x %zu, %zu bytes", frame->width, frame->height, frame->len);
    }
    if (frame) {
        esp_camera_fb_return(frame);
    }
    if (!first_jpeg_ok) {
        ESP_LOGE(TAG, "First capture failed or returned an invalid JPEG.");
        esp_camera_deinit();
        return;
    }

    err = camera_wifi_start();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Wi-Fi startup failed: %s", esp_err_to_name(err));
        esp_camera_deinit();
        return;
    }

    err = camera_http_start();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Camera HTTP startup failed: %s", esp_err_to_name(err));
        esp_camera_deinit();
    }
}
