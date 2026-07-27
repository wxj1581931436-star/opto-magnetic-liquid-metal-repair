#pragma once

#include <stdbool.h>
#include <stdint.h>

#include "light_locator.h"

typedef struct {
    uint8_t columns;
    uint8_t rows;
    // Centre of grid cell (0,0), measured from the mechanical stage origin.
    float sensor_origin_x_mm;
    float sensor_origin_y_mm;
    // Centre-to-centre spacing of adjacent LDRs.
    float sensor_pitch_x_mm;
    float sensor_pitch_y_mm;
    float steps_per_mm_x;
    float steps_per_mm_y;
} StageCalibration;

typedef struct {
    int32_t x_steps;
    int32_t y_steps;
} StageTarget;

typedef struct {
    int32_t min_x_steps;
    int32_t max_x_steps;
    int32_t min_y_steps;
    int32_t max_y_steps;
} StageLimits;

typedef struct {
    StageTarget start;
    StageTarget target;
    uint32_t segment_count;
} StagePathPlan;

StageTarget grid_location_to_stage_target(const LightLocation *location,
                                          const StageCalibration *calibration);
StageTarget stage_mm_to_target(float x_mm,
                               float y_mm,
                               float steps_per_mm_x,
                               float steps_per_mm_y);
StageTarget clamp_stage_target(StageTarget target, const StageLimits *limits);
bool stage_target_has_changed(StageTarget current, StageTarget next, int32_t deadband_steps);
bool stage_axis_pulse_due(uint32_t axis_steps,
                          uint32_t total_slots,
                          uint32_t slot_index);
StagePathPlan stage_path_plan_make(StageTarget start,
                                   StageTarget target,
                                   uint32_t maximum_segment_steps);
StageTarget stage_path_plan_target_at(const StagePathPlan *plan, uint32_t segment_index);
