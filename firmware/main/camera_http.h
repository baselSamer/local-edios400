#pragma once

#include "esp_camera.h"
#include "esp_err.h"

bool camera_frame_is_jpeg(const camera_fb_t *frame);
esp_err_t camera_http_start(void);
