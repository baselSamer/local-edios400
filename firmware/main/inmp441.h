#pragma once

#include <stddef.h>
#include <stdint.h>

#include "driver/gpio.h"
#include "esp_err.h"

#define INMP441_SAMPLE_RATE_HZ 16000

typedef struct {
    gpio_num_t sck;
    gpio_num_t ws;
    gpio_num_t sd;
} inmp441_pins_t;

/* Captures signed PCM16 from the left slot. The breakout's L/R pin must be low. */
esp_err_t inmp441_capture(const inmp441_pins_t *pins, int16_t *samples, size_t sample_count);
