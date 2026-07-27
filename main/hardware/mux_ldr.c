#include "mux_ldr.h"

#include "esp_check.h"
#include "esp_rom_sys.h"

static const char *TAG = "mux_ldr";

esp_err_t mux_ldr_init(MuxLdr *mux, const MuxLdrConfig *config)
{
    if (mux == NULL || config == NULL || config->samples_per_channel == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    const uint64_t address_mask = (1ULL << config->address_pins[0]) |
                                  (1ULL << config->address_pins[1]) |
                                  (1ULL << config->address_pins[2]) |
                                  (1ULL << config->address_pins[3]);
    const gpio_config_t address_config = {
        .pin_bit_mask = address_mask,
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    ESP_RETURN_ON_ERROR(gpio_config(&address_config), TAG, "configure MUX address pins");

    const adc_oneshot_unit_init_cfg_t unit_config = {
        .unit_id = ADC_UNIT_1,
        .ulp_mode = ADC_ULP_MODE_DISABLE,
    };
    ESP_RETURN_ON_ERROR(adc_oneshot_new_unit(&unit_config, &mux->adc_handle),
                        TAG,
                        "create ADC unit");

    const adc_oneshot_chan_cfg_t channel_config = {
        .atten = ADC_ATTEN_DB_12,
        .bitwidth = ADC_BITWIDTH_DEFAULT,
    };
    ESP_RETURN_ON_ERROR(adc_oneshot_config_channel(mux->adc_handle,
                                                    config->adc_channel,
                                                    &channel_config),
                        TAG,
                        "configure ADC channel");

    for (size_t bit = 0; bit < 4; ++bit) {
        ESP_RETURN_ON_ERROR(gpio_set_level(config->address_pins[bit], 0),
                            TAG,
                            "reset MUX address pin");
        mux->address_pins[bit] = config->address_pins[bit];
    }
    mux->adc_channel = config->adc_channel;
    mux->settle_us = config->settle_us;
    mux->samples_per_channel = config->samples_per_channel;
    return ESP_OK;
}

static esp_err_t mux_ldr_select_channel(const MuxLdr *mux, uint8_t channel)
{
    if (channel > 15) {
        return ESP_ERR_INVALID_ARG;
    }

    for (size_t bit = 0; bit < 4; ++bit) {
        const uint32_t level = (channel >> bit) & 0x01U;
        const esp_err_t result = gpio_set_level(mux->address_pins[bit], level);
        if (result != ESP_OK) {
            return result;
        }
    }
    esp_rom_delay_us(mux->settle_us);
    return ESP_OK;
}

esp_err_t mux_ldr_read_all(const MuxLdr *mux, uint16_t *readings, size_t count)
{
    if (mux == NULL || readings == NULL || count == 0 || count > 16) {
        return ESP_ERR_INVALID_ARG;
    }

    for (size_t channel = 0; channel < count; ++channel) {
        ESP_RETURN_ON_ERROR(mux_ldr_select_channel(mux, (uint8_t)channel),
                            TAG,
                            "select MUX channel");

        int discarded_reading = 0;
        ESP_RETURN_ON_ERROR(adc_oneshot_read(mux->adc_handle,
                                             mux->adc_channel,
                                             &discarded_reading),
                            TAG,
                            "discard first LDR ADC reading");

        uint32_t total_reading = 0;
        for (uint8_t sample = 0; sample < mux->samples_per_channel; ++sample) {
            int raw_reading = 0;
            ESP_RETURN_ON_ERROR(adc_oneshot_read(mux->adc_handle,
                                                 mux->adc_channel,
                                                 &raw_reading),
                                TAG,
                                "read LDR ADC");
            total_reading += (uint32_t)raw_reading;
        }
        readings[channel] = (uint16_t)(total_reading / mux->samples_per_channel);
    }
    return ESP_OK;
}
