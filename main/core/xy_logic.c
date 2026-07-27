#include "xy_logic.h"

static int32_t clamp_int32(int32_t value, int32_t minimum, int32_t maximum)
{
    if (value < minimum) {
        return minimum;
    }
    if (value > maximum) {
        return maximum;
    }
    return value;
}

static int32_t rounded_positive_steps(float distance_mm, float steps_per_mm)
{
    return (int32_t)(distance_mm * steps_per_mm + 0.5f);
}

StageTarget grid_location_to_stage_target(const LightLocation *location,
                                          const StageCalibration *calibration)
{
    StageTarget target = {0, 0};
    if (location == NULL || calibration == NULL || !location->detected ||
        calibration->columns < 2 || calibration->rows < 2) {
        return target;
    }

    const float x_mm = calibration->sensor_origin_x_mm +
                       (float)location->column * calibration->sensor_pitch_x_mm;
    const float y_mm = calibration->sensor_origin_y_mm +
                       (float)location->row * calibration->sensor_pitch_y_mm;

    target.x_steps = rounded_positive_steps(x_mm,
                                            calibration->steps_per_mm_x);
    target.y_steps = rounded_positive_steps(y_mm,
                                            calibration->steps_per_mm_y);
    return target;
}

StageTarget stage_mm_to_target(float x_mm,
                               float y_mm,
                               float steps_per_mm_x,
                               float steps_per_mm_y)
{
    return (StageTarget){
        .x_steps = rounded_positive_steps(x_mm, steps_per_mm_x),
        .y_steps = rounded_positive_steps(y_mm, steps_per_mm_y),
    };
}

StageTarget clamp_stage_target(StageTarget target, const StageLimits *limits)
{
    if (limits == NULL) {
        return target;
    }

    target.x_steps = clamp_int32(target.x_steps, limits->min_x_steps, limits->max_x_steps);
    target.y_steps = clamp_int32(target.y_steps, limits->min_y_steps, limits->max_y_steps);
    return target;
}

bool stage_target_has_changed(StageTarget current, StageTarget next, int32_t deadband_steps)
{
    const int32_t dx = current.x_steps - next.x_steps;
    const int32_t dy = current.y_steps - next.y_steps;
    const int32_t threshold = deadband_steps < 0 ? 0 : deadband_steps;
    const int32_t abs_dx = dx < 0 ? -dx : dx;
    const int32_t abs_dy = dy < 0 ? -dy : dy;
    return abs_dx > threshold || abs_dy > threshold;
}

bool stage_axis_pulse_due(uint32_t axis_steps, uint32_t total_slots, uint32_t slot_index)
{
    if (axis_steps == 0 || total_slots == 0 || slot_index >= total_slots ||
        axis_steps > total_slots) {
        return false;
    }

    const uint64_t completed_before = ((uint64_t)axis_steps * slot_index) / total_slots;
    const uint64_t completed_after = ((uint64_t)axis_steps * (slot_index + 1U)) / total_slots;
    return completed_after > completed_before;
}

static uint32_t absolute_step_delta(int32_t first, int32_t second)
{
    const int64_t delta = (int64_t)second - first;
    return (uint32_t)(delta < 0 ? -delta : delta);
}

static int32_t interpolate_step(int32_t start,
                                int32_t target,
                                uint32_t segment_index,
                                uint32_t segment_count)
{
    const int64_t delta = (int64_t)target - start;
    int64_t numerator = delta * segment_index;
    const int64_t half_segment = segment_count / 2U;

    numerator += numerator >= 0 ? half_segment : -half_segment;
    return (int32_t)((int64_t)start + numerator / segment_count);
}

StagePathPlan stage_path_plan_make(StageTarget start,
                                   StageTarget target,
                                   uint32_t maximum_segment_steps)
{
    StagePathPlan plan = {
        .start = start,
        .target = target,
        .segment_count = 0,
    };
    if (maximum_segment_steps == 0) {
        return plan;
    }

    const uint32_t x_delta = absolute_step_delta(start.x_steps, target.x_steps);
    const uint32_t y_delta = absolute_step_delta(start.y_steps, target.y_steps);
    const uint32_t largest_delta = x_delta > y_delta ? x_delta : y_delta;
    plan.segment_count = (largest_delta + maximum_segment_steps - 1U) /
                         maximum_segment_steps;
    return plan;
}

StageTarget stage_path_plan_target_at(const StagePathPlan *plan, uint32_t segment_index)
{
    if (plan == NULL || plan->segment_count == 0) {
        return plan == NULL ? (StageTarget){0, 0} : plan->start;
    }

    if (segment_index >= plan->segment_count) {
        return plan->target;
    }

    return (StageTarget){
        .x_steps = interpolate_step(plan->start.x_steps,
                                    plan->target.x_steps,
                                    segment_index,
                                    plan->segment_count),
        .y_steps = interpolate_step(plan->start.y_steps,
                                    plan->target.y_steps,
                                    segment_index,
                                    plan->segment_count),
    };
}
