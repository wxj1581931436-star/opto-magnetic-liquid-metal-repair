#pragma once

#include <stddef.h>
#include <stdint.h>

#include "driver/gpio.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_err.h"

typedef struct {
    gpio_num_t address_pins[4];
    adc_channel_t adc_channel;
    uint32_t settle_us;
    uint8_t samples_per_channel;
} MuxLdrConfig;

typedef struct {
    gpio_num_t address_pins[4];
    adc_oneshot_unit_handle_t adc_handle;
    adc_channel_t adc_channel;
    uint32_t settle_us;
    uint8_t samples_per_channel;
} MuxLdr;

esp_err_t mux_ldr_init(MuxLdr *mux, const MuxLdrConfig *config);
esp_err_t mux_ldr_read_all(const MuxLdr *mux, uint16_t *readings, size_t count);
