#include "inmp441.h"

#include "driver/i2s_std.h"
#include "esp_log.h"

enum {
    FRAMES_PER_READ = 128,
    WORDS_PER_FRAME = 2,
    READ_TIMEOUT_MS = 250,
    /* 2^18 BCLK edges after power-up, at 64 edges per stereo frame. */
    STARTUP_FRAMES = (1 << 18) / 64,
};

static esp_err_t read_frames(i2s_chan_handle_t channel, int16_t *samples, size_t frame_count)
{
    int32_t slots[FRAMES_PER_READ * WORDS_PER_FRAME];

    while (frame_count > 0) {
        const size_t frames = frame_count < FRAMES_PER_READ ? frame_count : FRAMES_PER_READ;
        const size_t bytes_requested = frames * WORDS_PER_FRAME * sizeof(slots[0]);
        size_t bytes_read = 0;
        esp_err_t err = i2s_channel_read(channel, slots, bytes_requested, &bytes_read,
                                        READ_TIMEOUT_MS);
        if (err != ESP_OK) {
            return err;
        }
        if (bytes_read != bytes_requested) {
            return ESP_ERR_INVALID_SIZE;
        }

        if (samples) {
            for (size_t index = 0; index < frames; index++) {
                /* Philips I2S places the signed 24-bit sample at the top of the 32-bit slot. */
                samples[index] = (int16_t)(slots[index * WORDS_PER_FRAME] >> 16);
            }
            samples += frames;
        }
        frame_count -= frames;
    }

    return ESP_OK;
}

esp_err_t inmp441_capture(const inmp441_pins_t *pins, int16_t *samples, size_t sample_count)
{
    if (!pins || !samples || sample_count == 0 ||
        !GPIO_IS_VALID_OUTPUT_GPIO(pins->sck) || !GPIO_IS_VALID_OUTPUT_GPIO(pins->ws) ||
        !GPIO_IS_VALID_GPIO(pins->sd) || pins->sck == pins->ws ||
        pins->sck == pins->sd || pins->ws == pins->sd) {
        return ESP_ERR_INVALID_ARG;
    }

    const i2s_chan_config_t channel_config = I2S_CHANNEL_DEFAULT_CONFIG(I2S_NUM_AUTO,
                                                                         I2S_ROLE_MASTER);
    i2s_std_config_t config = {
        .clk_cfg = I2S_STD_CLK_DEFAULT_CONFIG(INMP441_SAMPLE_RATE_HZ),
        .slot_cfg = I2S_STD_PHILIPS_SLOT_DEFAULT_CONFIG(I2S_DATA_BIT_WIDTH_32BIT,
                                                        I2S_SLOT_MODE_STEREO),
        .gpio_cfg = {
            .mclk = I2S_GPIO_UNUSED,
            .bclk = pins->sck,
            .ws = pins->ws,
            .dout = I2S_GPIO_UNUSED,
            .din = pins->sd,
        },
    };
    config.slot_cfg.slot_mask = I2S_STD_SLOT_BOTH;

    i2s_chan_handle_t rx = NULL;
    esp_err_t err = i2s_new_channel(&channel_config, NULL, &rx);
    if (err != ESP_OK) {
        return err;
    }

    err = i2s_channel_init_std_mode(rx, &config);
    if (err == ESP_OK) {
        err = i2s_channel_enable(rx);
        if (err == ESP_OK) {
            err = read_frames(rx, NULL, STARTUP_FRAMES);
            if (err == ESP_OK) {
                err = read_frames(rx, samples, sample_count);
            }

            const esp_err_t disable_err = i2s_channel_disable(rx);
            if (err == ESP_OK) {
                err = disable_err;
            }
        }
    }

    const esp_err_t release_err = i2s_del_channel(rx);
    if (release_err != ESP_OK) {
        ESP_LOGE("inmp441", "I2S channel release failed: %s", esp_err_to_name(release_err));
    }
    return err == ESP_OK ? release_err : err;
}
