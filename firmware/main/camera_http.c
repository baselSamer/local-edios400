#include <stdio.h>

#include "camera_http.h"
#include "esp_http_server.h"
#include "esp_log.h"
#include "microphone_http.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"

#define MJPEG_BOUNDARY "edios_frame"

static const char *TAG = "camera_http";
static SemaphoreHandle_t camera_lock;

bool camera_frame_is_jpeg(const camera_fb_t *frame)
{
    return frame && frame->format == PIXFORMAT_JPEG && frame->buf && frame->len >= 4 &&
           frame->buf[0] == 0xff && frame->buf[1] == 0xd8 &&
           frame->buf[frame->len - 2] == 0xff && frame->buf[frame->len - 1] == 0xd9;
}

static esp_err_t capture_handler(httpd_req_t *request)
{
    if (xSemaphoreTake(camera_lock, pdMS_TO_TICKS(3000)) != pdTRUE) {
        httpd_resp_set_status(request, "503 Service Unavailable");
        return httpd_resp_sendstr(request, "Camera is busy");
    }

    camera_fb_t *frame = esp_camera_fb_get();
    esp_err_t err;
    if (camera_frame_is_jpeg(frame)) {
        httpd_resp_set_type(request, "image/jpeg");
        httpd_resp_set_hdr(request, "Cache-Control", "no-store");
        err = httpd_resp_send(request, (const char *)frame->buf, frame->len);
    } else {
        err = httpd_resp_send_err(request, HTTPD_500_INTERNAL_SERVER_ERROR, "JPEG capture failed");
    }
    if (frame) {
        esp_camera_fb_return(frame);
    }
    xSemaphoreGive(camera_lock);
    return err;
}

static esp_err_t stream_handler(httpd_req_t *request)
{
    const char *boundary = "--" MJPEG_BOUNDARY "\r\n";
    esp_err_t err = httpd_resp_set_type(request, "multipart/x-mixed-replace; boundary=" MJPEG_BOUNDARY);
    if (err != ESP_OK) {
        return err;
    }
    httpd_resp_set_hdr(request, "Cache-Control", "no-store");

    while (xSemaphoreTake(camera_lock, pdMS_TO_TICKS(5000)) == pdTRUE) {
        camera_fb_t *frame = esp_camera_fb_get();
        if (!camera_frame_is_jpeg(frame)) {
            if (frame) {
                esp_camera_fb_return(frame);
            }
            xSemaphoreGive(camera_lock);
            ESP_LOGW(TAG, "Stopping stream after a failed JPEG capture.");
            break;
        }

        char part_headers[96];
        const int header_length = snprintf(part_headers, sizeof(part_headers),
                                           "Content-Type: image/jpeg\r\nContent-Length: %zu\r\n\r\n",
                                           frame->len);
        err = httpd_resp_send_chunk(request, boundary, HTTPD_RESP_USE_STRLEN);
        if (err == ESP_OK) {
            err = httpd_resp_send_chunk(request, part_headers, header_length);
        }
        if (err == ESP_OK) {
            err = httpd_resp_send_chunk(request, (const char *)frame->buf, frame->len);
        }
        if (err == ESP_OK) {
            err = httpd_resp_send_chunk(request, "\r\n", 2);
        }
        esp_camera_fb_return(frame);
        xSemaphoreGive(camera_lock);

        if (err != ESP_OK) {
            return err;
        }
        vTaskDelay(1);
    }

    return ESP_FAIL;
}

static esp_err_t start_endpoint(httpd_handle_t *server, httpd_config_t *config, const httpd_uri_t *endpoint)
{
    esp_err_t err = httpd_start(server, config);
    if (err == ESP_OK) {
        err = httpd_register_uri_handler(*server, endpoint);
        if (err != ESP_OK) {
            httpd_stop(*server);
        }
    }
    return err;
}

esp_err_t camera_http_start(void)
{
    const httpd_uri_t capture = { .uri = "/capture", .method = HTTP_GET, .handler = capture_handler };
    const httpd_uri_t stream = { .uri = "/stream", .method = HTTP_GET, .handler = stream_handler };
    httpd_config_t config = HTTPD_DEFAULT_CONFIG();
    config.send_wait_timeout = 3;
    config.lru_purge_enable = true;

    camera_lock = xSemaphoreCreateMutex();
    if (!camera_lock) {
        return ESP_ERR_NO_MEM;
    }

    const size_t stream_stack_size = config.stack_size;
    config.stack_size = 6144;
    httpd_handle_t capture_server = NULL;
    httpd_handle_t stream_server = NULL;
    esp_err_t err = start_endpoint(&capture_server, &config, &capture);
    if (err == ESP_OK) {
        err = microphone_http_register(capture_server);
        if (err != ESP_OK) {
            httpd_stop(capture_server);
        }
    }
    if (err == ESP_OK) {
        config.stack_size = stream_stack_size;
        config.server_port = 81;
        config.ctrl_port++;
        err = start_endpoint(&stream_server, &config, &stream);
        if (err != ESP_OK) {
            httpd_stop(capture_server);
        }
    }
    if (err != ESP_OK) {
        vSemaphoreDelete(camera_lock);
    }
    return err;
}
