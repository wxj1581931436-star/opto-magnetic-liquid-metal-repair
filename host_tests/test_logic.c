#include <assert.h>
#include <stdbool.h>
#include <stdint.h>
#include <stdio.h>

#include "light_locator.h"
#include "xy_logic.h"

static int32_t absolute_steps(int32_t value)
{
    return value < 0 ? -value : value;
}

static void test_peak_location_uses_strongest_sensor(void)
{
    const uint16_t readings[] = {
        100, 110, 120, 130,
        105, 115, 125, 135,
        102, 112, 122, 132,
        101, 111, 121, 900,
    };

    const LightLocation location = locate_light_peak(readings, 16, 4, 4, 200);

    assert(location.detected);
    assert(location.peak_channel == 15);
    assert(location.column == 3);
    assert(location.row == 3);
}

static void test_weighted_centroid_ignores_dim_background(void)
{
    const uint16_t readings[] = {
        10,  10,  10,  10,
        10,  10, 100, 100,
        10,  10, 100, 100,
        10,  10,  10,  10,
    };

    const LightLocation location = locate_light_centroid(readings, 16, 4, 4, 50);

    assert(location.detected);
    assert(location.column == 2);
    assert(location.row == 1);
}

static void test_rotating_light_location_180_matches_installed_sensor_board(void)
{
    const LightLocation electrical_location = {
        .detected = true,
        .peak_channel = 15,
        .column = 3,
        .row = 3,
        .centroid_column = 3.0f,
        .centroid_row = 3.0f,
        .peak_value = 4095,
    };

    const LightLocation physical_location =
        light_location_rotate_180(electrical_location, 4, 4);

    assert(physical_location.detected);
    assert(physical_location.peak_channel == 15);
    assert(physical_location.peak_value == 4095);
    assert(physical_location.column == 0);
    assert(physical_location.row == 0);
    assert(physical_location.centroid_column == 0.0f);
    assert(physical_location.centroid_row == 0.0f);
}

static void test_below_threshold_is_not_a_light_target(void)
{
    const uint16_t readings[] = {50, 80, 120, 140};

    const LightLocation location = locate_light_peak(readings, 4, 2, 2, 200);

    assert(!location.detected);
    assert(location.peak_value == 140);
    assert(location.peak_channel == 3);
}

static void test_grid_location_maps_to_stage_steps(void)
{
    const StageCalibration calibration = {
        .columns = 4,
        .rows = 4,
        .sensor_origin_x_mm = 12.5f,
        .sensor_origin_y_mm = 12.5f,
        .sensor_pitch_x_mm = 25.0f,
        .sensor_pitch_y_mm = 25.0f,
        .steps_per_mm_x = 80.0f,
        .steps_per_mm_y = 80.0f,
    };
    const LightLocation location = {
        .detected = true,
        .column = 3,
        .row = 0,
    };

    const StageTarget target = grid_location_to_stage_target(&location, &calibration);

    assert(target.x_steps == 7000);
    assert(target.y_steps == 1000);
}

static void test_c2_c3_home_after_the_verified_180_degree_correction(void)
{
    // C2 and C3 become logical grid=(1,3) and grid=(0,3), respectively.
    // Their midpoint is at x=25.0 mm, y=87.5 mm on the real PCB grid.
    const StageTarget home = stage_mm_to_target(25.0f, 87.5f, 320.0f, 320.0f);

    assert(home.x_steps == 8000);
    assert(home.y_steps == 28000);
}

static void test_target_is_clamped_inside_stage_limits(void)
{
    const StageLimits limits = {
        .min_x_steps = 0,
        .max_x_steps = 4800,
        .min_y_steps = 0,
        .max_y_steps = 4800,
    };
    const StageTarget unclamped = {.x_steps = 6000, .y_steps = -20};

    const StageTarget target = clamp_stage_target(unclamped, &limits);

    assert(target.x_steps == 4800);
    assert(target.y_steps == 0);
}

static void test_small_target_change_stays_inside_deadband(void)
{
    const StageTarget current = {.x_steps = 1000, .y_steps = 2000};
    const StageTarget nearby = {.x_steps = 1020, .y_steps = 1985};
    const StageTarget distant = {.x_steps = 1100, .y_steps = 2000};

    assert(!stage_target_has_changed(current, nearby, 25));
    assert(stage_target_has_changed(current, distant, 25));
}

static void test_synchronous_pulse_schedule_moves_axes_together(void)
{
    uint32_t x_pulses = 0;
    uint32_t y_pulses = 0;

    for (uint32_t slot = 0; slot < 8; ++slot) {
        const bool x_due = stage_axis_pulse_due(8, 8, slot);
        const bool y_due = stage_axis_pulse_due(4, 8, slot);
        assert(x_due);
        assert(y_due == ((slot % 2U) == 1U));
        x_pulses += x_due ? 1U : 0U;
        y_pulses += y_due ? 1U : 0U;
    }

    assert(x_pulses == 8);
    assert(y_pulses == 4);
    assert(!stage_axis_pulse_due(1, 0, 0));
    assert(!stage_axis_pulse_due(1, 1, 1));
}

static void test_transport_path_moves_from_home_in_bounded_segments(void)
{
    const StageTarget home = {.x_steps = 0, .y_steps = 0};
    const StageTarget target = {.x_steps = 4800, .y_steps = 2400};
    const StagePathPlan path = stage_path_plan_make(home, target, 160);

    assert(path.segment_count == 30);
    assert(stage_path_plan_target_at(&path, 0).x_steps == home.x_steps);
    assert(stage_path_plan_target_at(&path, 0).y_steps == home.y_steps);

    StageTarget previous = home;
    for (uint32_t index = 1; index <= path.segment_count; ++index) {
        const StageTarget next = stage_path_plan_target_at(&path, index);
        assert(absolute_steps(next.x_steps - previous.x_steps) <= 160);
        assert(absolute_steps(next.y_steps - previous.y_steps) <= 160);
        previous = next;
    }

    assert(previous.x_steps == target.x_steps);
    assert(previous.y_steps == target.y_steps);
}

int main(void)
{
    test_peak_location_uses_strongest_sensor();
    test_weighted_centroid_ignores_dim_background();
    test_rotating_light_location_180_matches_installed_sensor_board();
    test_below_threshold_is_not_a_light_target();
    test_grid_location_maps_to_stage_steps();
    test_c2_c3_home_after_the_verified_180_degree_correction();
    test_target_is_clamped_inside_stage_limits();
    test_small_target_change_stays_inside_deadband();
    test_synchronous_pulse_schedule_moves_axes_together();
    test_transport_path_moves_from_home_in_bounded_segments();

    puts("All logic tests passed.");
    return 0;
}
