#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "driver/gpio.h"
#include "esp_err.h"

typedef struct {
    gpio_num_t step_pin;
    gpio_num_t direction_pin;
    gpio_num_t enable_pin;
    gpio_num_t limit_pin;
    bool direction_inverted;
    bool has_limit_switch;
    uint32_t pulse_half_period_us;
} StepperAxisConfig;

typedef struct {
    StepperAxisConfig config;
    int32_t position_steps;
    bool enabled;
} StepperAxis;

esp_err_t stepper_axis_init(StepperAxis *axis, const StepperAxisConfig *config);
esp_err_t stepper_axis_set_enabled(StepperAxis *axis, bool enabled);
esp_err_t stepper_axis_move_relative(StepperAxis *axis, int32_t signed_steps);
esp_err_t stepper_axes_move_coordinated(StepperAxis *first,
                                        int32_t first_steps,
                                        StepperAxis *second,
                                        int32_t second_steps);
esp_err_t stepper_axis_home(StepperAxis *axis, bool toward_minimum, uint32_t maximum_steps);
