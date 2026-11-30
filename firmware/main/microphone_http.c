#include "microphone_http.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "board_pins.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "inmp441.h"

enum {
    CAPTURE_SECONDS = 3,
    SAMPLE_COUNT = INMP441_SAMPLE_RATE_HZ * CAPTURE_SECONDS,
    PCM_BYTES = SAMPLE_COUNT * sizeof(int16_t),
    WAV_HEADER_BYTES = 44,
};

static const char *TAG = "microphone_http";
static const inmp441_pins_t pins = {
    .sck = MICROPHONE_GPIO_SCK,
    .ws = MICROPHONE_GPIO_WS,
    .sd = MICROPHONE_GPIO_SD,
};

extern const char microphone_html[] asm("_binary_microphone_html_start");

static void write_u16(uint8_t *output, uint16_t value)
{
    output[0] = value & 0xff;
    output[1] = value >> 8;
}

static void write_u32(uint8_t *output, uint32_t value)
{
    write_u16(output, value & 0xffff);
    write_u16(output + 2, value >> 16);
}

static void write_wav_header(uint8_t *wav)
{
    memcpy(wav, "RIFF", 4);
    write_u32(wav + 4, PCM_BYTES + WAV_HEADER_BYTES - 8);
    memcpy(wav + 8, "WAVEfmt ", 8);
    write_u32(wav + 16, 16);
    write_u16(wav + 20, 1);  // PCM
    write_u16(wav + 22, 1);  // Mono
    write_u32(wav + 24, INMP441_SAMPLE_RATE_HZ);
    write_u32(wav + 28, INMP441_SAMPLE_RATE_HZ * sizeof(int16_t));
    write_u16(wav + 32, sizeof(int16_t));
    write_u16(wav + 34, 16);
    memcpy(wav + 36, "data", 4);
    write_u32(wav + 40, PCM_BYTES);
}

static esp_err_t page_handler(httpd_req_t *request)
{
    httpd_resp_set_type(request, "text/html; charset=utf-8");
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    return httpd_resp_sendstr(request, microphone_html);
}

static esp_err_t settings_handler(httpd_req_t *request)
{
    char json[144];
    const int length = snprintf(json, sizeof(json),
                                "{\"sck\":%d,\"ws\":%d,\"sd\":%d,\"seconds\":%d,\"sampleRate\":%d}",
                                pins.sck, pins.ws, pins.sd, CAPTURE_SECONDS, INMP441_SAMPLE_RATE_HZ);
    httpd_resp_set_type(request, "application/json");
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");
    return httpd_resp_send(request, json, length);
}

static esp_err_t record_handler(httpd_req_t *request)
{
    char action[sizeof("record")];
    if (request->content_len != 0 ||
        httpd_req_get_hdr_value_str(request, "X-EDIOS-Mic-Test", action, sizeof(action)) != ESP_OK ||
        strcmp(action, "record") != 0) {
        return httpd_resp_send_err(request, HTTPD_400_BAD_REQUEST, "Start recording from the microphone test page.");
    }

    /* Capture before sending a response, so a failed read never produces a partial WAV. */
    uint8_t *wav = heap_caps_malloc(WAV_HEADER_BYTES + PCM_BYTES, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
    if (!wav) {
        return httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR, "Microphone capture buffer unavailable.");
    }

    write_wav_header(wav);
    /* This ESP32-S3 target is little-endian. The WAV payload is aligned to a 16-bit boundary. */
    esp_err_t err = inmp441_capture(&pins, (int16_t *)(wav + WAV_HEADER_BYTES), SAMPLE_COUNT);
    if (err == ESP_OK) {
        httpd_resp_set_type(request, "audio/wav");
        httpd_resp_set_hdr(request, "Cache-Control", "no-store");
        err = httpd_resp_send(request, (const char *)wav, WAV_HEADER_BYTES + PCM_BYTES);
    } else {
        ESP_LOGW(TAG, "Microphone capture failed: %s", esp_err_to_name(err));
        httpd_resp_set_status(request, "503 Service Unavailable");
        httpd_resp_set_type(request, "text/plain; charset=utf-8");
        err = httpd_resp_sendstr(request, esp_err_to_name(err));
    }
    free(wav);
    return err;
}

esp_err_t microphone_http_register(httpd_handle_t server)
{
    const httpd_uri_t endpoints[] = {
        { .uri = "/microphone", .method = HTTP_GET, .handler = page_handler },
        { .uri = "/api/microphone", .method = HTTP_GET, .handler = settings_handler },
        { .uri = "/api/microphone", .method = HTTP_POST, .handler = record_handler },
    };
    for (size_t index = 0; index < sizeof(endpoints) / sizeof(endpoints[0]); index++) {
        const esp_err_t err = httpd_register_uri_handler(server, &endpoints[index]);
        if (err != ESP_OK) {
            return err;
        }
    }
    return ESP_OK;
}
