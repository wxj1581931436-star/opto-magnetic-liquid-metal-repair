#include "stepper_axis.h"

#include <string.h>

#include "core/xy_logic.h"
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#define MOTION_YIELD_INTERVAL_STEPS 256U

static void allow_idle_task_to_run(uint32_t completed_steps)
{
    if (completed_steps % MOTION_YIELD_INTERVAL_STEPS == 0U) {
        // Long software-generated pulse trains otherwise starve IDLE0 and
        // trigger the ESP task watchdog before the carriage reaches target.
        vTaskDelay(1);
    }
}

static esp_err_t send_step_pulse(const StepperAxis *axis)
{
    /* PUL+ is tied to 3V3 and PUL- is driven by the ESP32, so a low pulse
     * matches the electrical pulse pattern that already moved this stage. */
    esp_err_t result = gpio_set_level(axis->config.step_pin, 0);
    if (result != ESP_OK) {
        return result;
    }
    esp_rom_delay_us(axis->config.pulse_half_period_us);
    result = gpio_set_level(axis->config.step_pin, 1);
    if (result != ESP_OK) {
        return result;
    }
    esp_rom_delay_us(axis->config.pulse_half_period_us);
    return ESP_OK;
}

static esp_err_t set_direction(const StepperAxis *axis, bool positive)
{
    if (axis->config.direction_inverted) {
        positive = !positive;
    }
    return gpio_set_level(axis->config.direction_pin, positive ? 1 : 0);
}

static bool minimum_limit_is_pressed(const StepperAxis *axis)
{
    return axis->config.has_limit_switch && gpio_get_level(axis->config.limit_pin) == 0;
}

static uint32_t absolute_step_count(int32_t signed_steps)
{
    return signed_steps < 0 ? (uint32_t)(-(int64_t)signed_steps) : (uint32_t)signed_steps;
}

static esp_err_t send_coordinated_pulse(const StepperAxis *first,
                                        bool first_due,
                                        const StepperAxis *second,
                                        bool second_due)
{
    esp_err_t result = ESP_OK;
    if (first_due) {
        result = gpio_set_level(first->config.step_pin, 0);
        if (result != ESP_OK) {
            return result;
        }
    }
    if (second_due) {
        result = gpio_set_level(second->config.step_pin, 0);
        if (result != ESP_OK) {
            return result;
        }
    }

    const uint32_t low_time_us = first->config.pulse_half_period_us >
                                         second->config.pulse_half_period_us
                                     ? first->config.pulse_half_period_us
                                     : second->config.pulse_half_period_us;
    esp_rom_delay_us(low_time_us);

    if (first_due) {
        result = gpio_set_level(first->config.step_pin, 1);
        if (result != ESP_OK) {
            return result;
        }
    }
    if (second_due) {
        result = gpio_set_level(second->config.step_pin, 1);
        if (result != ESP_OK) {
            return result;
        }
    }
    esp_rom_delay_us(low_time_us);
    return ESP_OK;
}

esp_err_t stepper_axis_init(StepperAxis *axis, const StepperAxisConfig *config)
{
    if (axis == NULL || config == NULL || config->pulse_half_period_us < 2) {
        return ESP_ERR_INVALID_ARG;
    }

    memset(axis, 0, sizeof(*axis));
    axis->config = *config;

    const gpio_config_t output_config = {
        .pin_bit_mask = (1ULL << config->step_pin) |
                        (1ULL << config->direction_pin) |
                        (1ULL << config->enable_pin),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE,
    };
    esp_err_t result = gpio_config(&output_config);
    if (result != ESP_OK) {
        return result;
    }

    if (config->has_limit_switch) {
        const gpio_config_t limit_config = {
            .pin_bit_mask = 1ULL << config->limit_pin,
            .mode = GPIO_MODE_INPUT,
            .pull_up_en = GPIO_PULLUP_ENABLE,
            .pull_down_en = GPIO_PULLDOWN_DISABLE,
            .intr_type = GPIO_INTR_DISABLE,
        };
        result = gpio_config(&limit_config);
        if (result != ESP_OK) {
            return result;
        }
    }

    gpio_set_level(config->step_pin, 1);
    gpio_set_level(config->direction_pin, 0);
    return stepper_axis_set_enabled(axis, false);
}

esp_err_t stepper_axis_set_enabled(StepperAxis *axis, bool enabled)
{
    if (axis == NULL) {
        return ESP_ERR_INVALID_ARG;
    }

    const esp_err_t result = gpio_set_level(axis->config.enable_pin, enabled ? 0 : 1);
    if (result == ESP_OK) {
        axis->enabled = enabled;
    }
    return result;
}

esp_err_t stepper_axis_move_relative(StepperAxis *axis, int32_t signed_steps)
{
    if (axis == NULL || !axis->enabled) {
        return ESP_ERR_INVALID_STATE;
    }
    if (signed_steps == 0) {
        return ESP_OK;
    }

    const bool positive = signed_steps > 0;
    const uint32_t step_count = absolute_step_count(signed_steps);
    const esp_err_t direction_result = set_direction(axis, positive);
    if (direction_result != ESP_OK) {
        return direction_result;
    }

    for (uint32_t step = 0; step < step_count; ++step) {
        if (!positive && minimum_limit_is_pressed(axis)) {
            axis->position_steps = 0;
            return ESP_ERR_INVALID_STATE;
        }
        const esp_err_t pulse_result = send_step_pulse(axis);
        if (pulse_result != ESP_OK) {
            return pulse_result;
        }
        allow_idle_task_to_run(step + 1U);
    }
    axis->position_steps += signed_steps;
    return ESP_OK;
}

esp_err_t stepper_axes_move_coordinated(StepperAxis *first,
                                        int32_t first_steps,
                                        StepperAxis *second,
                                        int32_t second_steps)
{
    if (first == NULL || second == NULL || first == second || !first->enabled || !second->enabled) {
        return ESP_ERR_INVALID_STATE;
    }

    const uint32_t first_count = absolute_step_count(first_steps);
    const uint32_t second_count = absolute_step_count(second_steps);
    const uint32_t total_slots = first_count > second_count ? first_count : second_count;
    if (total_slots == 0) {
        return ESP_OK;
    }

    if (first_count > 0) {
        const esp_err_t result = set_direction(first, first_steps > 0);
        if (result != ESP_OK) {
            return result;
        }
    }
    if (second_count > 0) {
        const esp_err_t result = set_direction(second, second_steps > 0);
        if (result != ESP_OK) {
            return result;
        }
    }

    for (uint32_t slot = 0; slot < total_slots; ++slot) {
        const bool first_due = stage_axis_pulse_due(first_count, total_slots, slot);
        const bool second_due = stage_axis_pulse_due(second_count, total_slots, slot);
        if ((first_due && first_steps < 0 && minimum_limit_is_pressed(first)) ||
            (second_due && second_steps < 0 && minimum_limit_is_pressed(second))) {
            return ESP_ERR_INVALID_STATE;
        }
        const esp_err_t result = send_coordinated_pulse(first, first_due, second, second_due);
        if (result != ESP_OK) {
            return result;
        }
        allow_idle_task_to_run(slot + 1U);
    }

    first->position_steps += first_steps;
    second->position_steps += second_steps;
    return ESP_OK;
}

esp_err_t stepper_axis_home(StepperAxis *axis, bool toward_minimum, uint32_t maximum_steps)
{
    if (axis == NULL || !axis->config.has_limit_switch) {
        return ESP_ERR_NOT_SUPPORTED;
    }
    if (!axis->enabled) {
        return ESP_ERR_INVALID_STATE;
    }

    const esp_err_t direction_result = set_direction(axis, !toward_minimum);
    if (direction_result != ESP_OK) {
        return direction_result;
    }

    for (uint32_t step = 0; step < maximum_steps; ++step) {
        if (minimum_limit_is_pressed(axis)) {
            axis->position_steps = 0;
            return ESP_OK;
        }
        const esp_err_t pulse_result = send_step_pulse(axis);
        if (pulse_result != ESP_OK) {
            return pulse_result;
        }
        allow_idle_task_to_run(step + 1U);
    }
    return ESP_ERR_TIMEOUT;
}
