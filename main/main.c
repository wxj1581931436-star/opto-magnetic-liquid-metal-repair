#include <inttypes.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "driver/gpio.h"
#include "esp_check.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_rom_sys.h"

#include "sdkconfig.h"
#include "core/light_locator.h"
#include "core/xy_logic.h"
#include "hardware/mux_ldr.h"
#include "hardware/stepper_axis.h"

#define SENSOR_COUNT (CONFIG_LM_GRID_COLUMNS * CONFIG_LM_GRID_ROWS)
#define HOME_MAXIMUM_STEPS 12000
#define STEP_PULSE_HALF_PERIOD_US 100

// PCB A is 100 x 100 mm. The LDR centres are 12.5 mm from each edge and
// adjacent centres are 25 mm apart. Keep stage limits separate from this
// smaller 75 x 75 mm sensing area.
#define PCB_LDR_FIRST_CENTER_MM 12.5f
#define PCB_LDR_CENTER_PITCH_MM 25.0f

#ifdef CONFIG_LM_ENABLE_MOTOR_OUTPUT
#define LM_MOTOR_OUTPUT_ENABLED 1
#else
#define LM_MOTOR_OUTPUT_ENABLED 0
#endif

#ifdef CONFIG_LM_RUN_MOTOR_SELF_TEST
#define LM_MOTOR_SELF_TEST_ENABLED 1
#else
#define LM_MOTOR_SELF_TEST_ENABLED 0
#endif

#ifdef CONFIG_LM_LDR_DIAGNOSTIC_MODE
#define LM_LDR_DIAGNOSTIC_ENABLED 1
#else
#define LM_LDR_DIAGNOSTIC_ENABLED 0
#endif

#ifdef CONFIG_LM_ENABLE_LIMIT_SWITCHES
#define LM_LIMIT_SWITCHES_ENABLED 1
#else
#define LM_LIMIT_SWITCHES_ENABLED 0
#endif

#ifdef CONFIG_LM_RETURN_TO_HOME_BEFORE_TRANSPORT
#define LM_RETURN_TO_HOME_ENABLED 1
#else
#define LM_RETURN_TO_HOME_ENABLED 0
#endif

#ifdef CONFIG_LM_X_DIRECTION_INVERTED
#define LM_X_DIRECTION_INVERTED 1
#else
#define LM_X_DIRECTION_INVERTED 0
#endif

#ifdef CONFIG_LM_Y_DIRECTION_INVERTED
#define LM_Y_DIRECTION_INVERTED 1
#else
#define LM_Y_DIRECTION_INVERTED 0
#endif

#if SENSOR_COUNT > 16
#error "CD74HC4067 supports no more than 16 LDR channels"
#endif

static const char *TAG = "lm_repair";

#ifndef CONFIG_LM_USE_SIMULATED_LIGHT
static MuxLdr s_ldr_mux;
#endif
static StepperAxis s_x_axis;
static StepperAxis s_y_axis;
static StageCalibration s_calibration;
static StageLimits s_limits;
static StageTarget s_last_target;
static StageTarget s_home_target;
static bool s_has_last_target;

static StageLimits make_stage_limits(void)
{
    const StageLimits limits = {
        .min_x_steps = 0,
        .max_x_steps = CONFIG_LM_STAGE_WIDTH_MM * CONFIG_LM_STEPS_PER_MM_X,
        .min_y_steps = 0,
        .max_y_steps = CONFIG_LM_STAGE_HEIGHT_MM * CONFIG_LM_STEPS_PER_MM_Y,
    };
    return limits;
}

static StageTarget make_home_target(void)
{
    // C2=(2,0) and C3=(3,0) electrically. With the verified 180-degree
    // correction they are logical grid positions (1,3) and (0,3), so the
    // reservoir centre is halfway between them: grid=(0.5,3).
    const float home_x_mm = s_calibration.sensor_origin_x_mm +
                            s_calibration.sensor_pitch_x_mm * 0.5f;
    const float home_y_mm = s_calibration.sensor_origin_y_mm +
                            s_calibration.sensor_pitch_y_mm *
                                (float)(s_calibration.rows - 1U);
    const StageTarget home = stage_mm_to_target(home_x_mm,
                                                home_y_mm,
                                                CONFIG_LM_STEPS_PER_MM_X,
                                                CONFIG_LM_STEPS_PER_MM_Y);
    return clamp_stage_target(home, &s_limits);
}

static esp_err_t move_stage_to(StageTarget target)
{
    return stepper_axes_move_coordinated(&s_x_axis,
                                         target.x_steps - s_x_axis.position_steps,
                                         &s_y_axis,
                                         target.y_steps - s_y_axis.position_steps);
}

static void run_motor_self_test(void)
{
#ifdef CONFIG_LM_RUN_MOTOR_SELF_TEST
    const uint32_t steps = CONFIG_LM_MOTOR_SELF_TEST_STEPS;

    ESP_LOGW(TAG, "MOTOR SELF-TEST starts in 3 seconds; keep both axes clear.");
    vTaskDelay(pdMS_TO_TICKS(3000));

    ESP_LOGI(TAG, "MOTOR TEST XY: +%" PRIu32 " pulses each (diagonal)", steps);
    ESP_ERROR_CHECK(stepper_axes_move_coordinated(&s_x_axis,
                                                   (int32_t)steps,
                                                   &s_y_axis,
                                                   (int32_t)steps));
    vTaskDelay(pdMS_TO_TICKS(1000));

    ESP_LOGI(TAG, "MOTOR TEST XY: -%" PRIu32 " pulses each (return)", steps);
    ESP_ERROR_CHECK(stepper_axes_move_coordinated(&s_x_axis,
                                                   -(int32_t)steps,
                                                   &s_y_axis,
                                                   -(int32_t)steps));
    ESP_LOGI(TAG, "MOTOR SELF-TEST complete; both axes returned to their start positions.");
#else
    return;
#endif
}

static void log_ldr_diagnostic_frame(const uint16_t readings[SENSOR_COUNT])
{
#if LM_LDR_DIAGNOSTIC_ENABLED
    const LightLocation electrical_peak = locate_light_peak(readings,
                                                             SENSOR_COUNT,
                                                             CONFIG_LM_GRID_COLUMNS,
                                                             CONFIG_LM_GRID_ROWS,
                                                             0);
    const LightLocation physical_peak = light_location_rotate_180(electrical_peak,
                                                                    CONFIG_LM_GRID_COLUMNS,
                                                                    CONFIG_LM_GRID_ROWS);
    ESP_LOGI(TAG, "LDR DIAG PEAK: ch=%u physical_grid=(%u,%u) raw=%u",
             physical_peak.peak_channel,
             physical_peak.column,
             physical_peak.row,
             physical_peak.peak_value);
#if CONFIG_LM_GRID_COLUMNS == 4 && CONFIG_LM_GRID_ROWS == 4
    for (uint8_t row = 0; row < 4; ++row) {
        const uint8_t source_row = 3U - row;
        const uint8_t first_channel = source_row * 4;
        ESP_LOGI(TAG, "LDR ROW %u: %4u %4u %4u %4u",
                 row,
                 readings[first_channel + 3],
                 readings[first_channel + 2],
                 readings[first_channel + 1],
                 readings[first_channel]);
    }
#else
    for (uint8_t channel = 0; channel < SENSOR_COUNT; ++channel) {
        ESP_LOGI(TAG, "LDR DIAG: ch=%u logical_grid=(%u,%u) raw=%u",
                 channel,
                 channel % CONFIG_LM_GRID_COLUMNS,
                 channel / CONFIG_LM_GRID_COLUMNS,
                 readings[channel]);
    }
#endif
#else
    (void)readings;
#endif
}

static esp_err_t transport_liquid_metal(StageTarget home, StageTarget target)
{
    StageTarget start = {
        .x_steps = s_x_axis.position_steps,
        .y_steps = s_y_axis.position_steps,
    };

#if LM_RETURN_TO_HOME_ENABLED
    ESP_LOGI(TAG, "Return to reservoir HOME=(%" PRId32 ",%" PRId32 ")", home.x_steps,
             home.y_steps);
    if (LM_MOTOR_OUTPUT_ENABLED) {
        ESP_RETURN_ON_ERROR(move_stage_to(home), TAG, "return magnet to HOME");
        vTaskDelay(pdMS_TO_TICKS(CONFIG_LM_CAPTURE_DELAY_MS));
    }
    start = home;
#else
    (void)home;
#endif

    const StagePathPlan path = stage_path_plan_make(start,
                                                     target,
                                                     CONFIG_LM_TRANSPORT_SEGMENT_STEPS);
    if ((start.x_steps != target.x_steps || start.y_steps != target.y_steps) &&
        path.segment_count == 0) {
        return ESP_ERR_INVALID_ARG;
    }

    ESP_LOGI(TAG, "Direct transport: start=(%" PRId32 ",%" PRId32 ") target=(%" PRId32
             ",%" PRId32 ")",
             start.x_steps, start.y_steps, target.x_steps, target.y_steps);

    for (uint32_t segment = 1; segment <= path.segment_count; ++segment) {
        const StageTarget waypoint = stage_path_plan_target_at(&path, segment);
        ESP_LOGI(TAG, "Transport %" PRIu32 "/%" PRIu32 ": (%" PRId32 ",%" PRId32 ")",
                 segment, path.segment_count, waypoint.x_steps, waypoint.y_steps);
        if (LM_MOTOR_OUTPUT_ENABLED) {
            ESP_RETURN_ON_ERROR(move_stage_to(waypoint), TAG, "move transport segment");
            vTaskDelay(pdMS_TO_TICKS(CONFIG_LM_TRANSPORT_SEGMENT_DELAY_MS));
        }
    }

    return ESP_OK;
}

static esp_err_t read_sensor_frame(uint16_t readings[SENSOR_COUNT])
{
#ifdef CONFIG_LM_USE_SIMULATED_LIGHT
    const uint16_t background = CONFIG_LM_DETECTION_THRESHOLD > 100
                                    ? CONFIG_LM_DETECTION_THRESHOLD - 100
                                    : 0;
    for (size_t channel = 0; channel < SENSOR_COUNT; ++channel) {
        readings[channel] = background;
    }
    readings[CONFIG_LM_SIMULATED_LIGHT_CHANNEL] =
        CONFIG_LM_DETECTION_THRESHOLD > 3595 ? 4095 : CONFIG_LM_DETECTION_THRESHOLD + 500;
    return ESP_OK;
#else
    return mux_ldr_read_all(&s_ldr_mux, readings, SENSOR_COUNT);
#endif
}

static void initialise_motion(void)
{
    const StepperAxisConfig x_config = {
        .step_pin = CONFIG_LM_X_STEP_GPIO,
        .direction_pin = CONFIG_LM_X_DIR_GPIO,
        .enable_pin = CONFIG_LM_SHARED_ENABLE_GPIO,
        .limit_pin = CONFIG_LM_X_LIMIT_GPIO,
        .direction_inverted = LM_X_DIRECTION_INVERTED,
        .has_limit_switch = LM_LIMIT_SWITCHES_ENABLED,
        .pulse_half_period_us = STEP_PULSE_HALF_PERIOD_US,
    };
    const StepperAxisConfig y_config = {
        .step_pin = CONFIG_LM_Y_STEP_GPIO,
        .direction_pin = CONFIG_LM_Y_DIR_GPIO,
        .enable_pin = CONFIG_LM_SHARED_ENABLE_GPIO,
        .limit_pin = CONFIG_LM_Y_LIMIT_GPIO,
        .direction_inverted = LM_Y_DIRECTION_INVERTED,
        .has_limit_switch = LM_LIMIT_SWITCHES_ENABLED,
        .pulse_half_period_us = STEP_PULSE_HALF_PERIOD_US,
    };

    ESP_ERROR_CHECK(stepper_axis_init(&s_x_axis, &x_config));
    ESP_ERROR_CHECK(stepper_axis_init(&s_y_axis, &y_config));

    if (!LM_MOTOR_OUTPUT_ENABLED && !LM_MOTOR_SELF_TEST_ENABLED) {
        ESP_LOGW(TAG, "Motor output is disabled in menuconfig; scanning only.");
        return;
    }

    ESP_ERROR_CHECK(stepper_axis_set_enabled(&s_x_axis, true));
    ESP_ERROR_CHECK(stepper_axis_set_enabled(&s_y_axis, true));

    if (LM_LIMIT_SWITCHES_ENABLED) {
        ESP_ERROR_CHECK(stepper_axis_home(&s_x_axis, true, HOME_MAXIMUM_STEPS));
        ESP_ERROR_CHECK(stepper_axis_home(&s_y_axis, true, HOME_MAXIMUM_STEPS));
    } else {
        s_x_axis.position_steps = s_home_target.x_steps;
        s_y_axis.position_steps = s_home_target.y_steps;
        ESP_LOGW(TAG,
                 "No limit switches: place magnet at manual HOME before power-on; "
                 "software position=(%" PRId32 ",%" PRId32 ").",
                 s_home_target.x_steps,
                 s_home_target.y_steps);
    }
}

void app_main(void)
{
#ifndef CONFIG_LM_USE_SIMULATED_LIGHT
    const MuxLdrConfig ldr_config = {
        .address_pins = {
            CONFIG_LM_MUX_S0_GPIO,
            CONFIG_LM_MUX_S1_GPIO,
            CONFIG_LM_MUX_S2_GPIO,
            CONFIG_LM_MUX_S3_GPIO,
        },
        .adc_channel = ADC_CHANNEL_0,
        .settle_us = CONFIG_LM_MUX_SETTLE_US,
        .samples_per_channel = CONFIG_LM_ADC_SAMPLES_PER_CHANNEL,
    };
#endif

    s_calibration = (StageCalibration){
        .columns = CONFIG_LM_GRID_COLUMNS,
        .rows = CONFIG_LM_GRID_ROWS,
        .sensor_origin_x_mm = PCB_LDR_FIRST_CENTER_MM,
        .sensor_origin_y_mm = PCB_LDR_FIRST_CENTER_MM,
        .sensor_pitch_x_mm = PCB_LDR_CENTER_PITCH_MM,
        .sensor_pitch_y_mm = PCB_LDR_CENTER_PITCH_MM,
        .steps_per_mm_x = CONFIG_LM_STEPS_PER_MM_X,
        .steps_per_mm_y = CONFIG_LM_STEPS_PER_MM_Y,
    };
    s_limits = make_stage_limits();
    s_last_target = (StageTarget){0, 0};
    s_home_target = make_home_target();
    s_has_last_target = false;

#ifndef CONFIG_LM_USE_SIMULATED_LIGHT
    ESP_ERROR_CHECK(mux_ldr_init(&s_ldr_mux, &ldr_config));
#else
    ESP_LOGW(TAG, "Simulated light mode: channel %d is the fixed target.",
             CONFIG_LM_SIMULATED_LIGHT_CHANNEL);
#endif
    initialise_motion();
    run_motor_self_test();

    ESP_LOGI(TAG, "Ready: %dx%d LDR grid, threshold=%d", CONFIG_LM_GRID_COLUMNS,
             CONFIG_LM_GRID_ROWS, CONFIG_LM_DETECTION_THRESHOLD);

    while (true) {
        uint16_t readings[SENSOR_COUNT] = {0};
        ESP_ERROR_CHECK(read_sensor_frame(readings));

        if (LM_LDR_DIAGNOSTIC_ENABLED) {
            log_ldr_diagnostic_frame(readings);
            vTaskDelay(pdMS_TO_TICKS(CONFIG_LM_SCAN_PERIOD_MS));
            continue;
        }

#if CONFIG_LM_USE_WEIGHTED_CENTROID
        LightLocation location = locate_light_centroid(readings,
                                                        SENSOR_COUNT,
                                                        CONFIG_LM_GRID_COLUMNS,
                                                        CONFIG_LM_GRID_ROWS,
                                                        CONFIG_LM_DETECTION_THRESHOLD);
#else
        LightLocation location = locate_light_peak(readings,
                                                    SENSOR_COUNT,
                                                    CONFIG_LM_GRID_COLUMNS,
                                                    CONFIG_LM_GRID_ROWS,
                                                    CONFIG_LM_DETECTION_THRESHOLD);
#endif

        location = light_location_rotate_180(location,
                                              CONFIG_LM_GRID_COLUMNS,
                                              CONFIG_LM_GRID_ROWS);

        if (!location.detected) {
            s_has_last_target = false;
            ESP_LOGI(TAG, "No target: peak=%u, threshold=%d", location.peak_value,
                     CONFIG_LM_DETECTION_THRESHOLD);
            vTaskDelay(pdMS_TO_TICKS(CONFIG_LM_SCAN_PERIOD_MS));
            continue;
        }

        StageTarget target = grid_location_to_stage_target(&location, &s_calibration);
        target = clamp_stage_target(target, &s_limits);
        if (!s_has_last_target ||
            stage_target_has_changed(s_last_target, target, CONFIG_LM_DEADBAND_STEPS)) {
            ESP_LOGI(TAG, "LDR=%u channel=%u grid=(%u,%u) target=(%" PRId32 ",%" PRId32 ")",
                     location.peak_value, location.peak_channel, location.column, location.row,
                     target.x_steps, target.y_steps);
            ESP_ERROR_CHECK(transport_liquid_metal(s_home_target, target));
            s_last_target = target;
            s_has_last_target = true;
        }

        vTaskDelay(pdMS_TO_TICKS(CONFIG_LM_SCAN_PERIOD_MS));
    }
}
