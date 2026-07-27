#include "light_locator.h"

#include <string.h>

static LightLocation empty_location(void)
{
    LightLocation location;
    memset(&location, 0, sizeof(location));
    return location;
}

static bool has_expected_grid_size(size_t reading_count, uint8_t columns, uint8_t rows)
{
    return columns > 0 && rows > 0 && reading_count == (size_t)columns * rows;
}

LightLocation locate_light_peak(const uint16_t *readings,
                                size_t reading_count,
                                uint8_t columns,
                                uint8_t rows,
                                uint16_t detection_threshold)
{
    LightLocation location = empty_location();
    if (readings == NULL || !has_expected_grid_size(reading_count, columns, rows)) {
        return location;
    }

    for (size_t channel = 0; channel < reading_count; ++channel) {
        if (readings[channel] > location.peak_value) {
            location.peak_value = readings[channel];
            location.peak_channel = (uint8_t)channel;
        }
    }

    if (location.peak_value < detection_threshold) {
        return location;
    }

    location.detected = true;
    location.column = location.peak_channel % columns;
    location.row = location.peak_channel / columns;
    location.centroid_column = (float)location.column;
    location.centroid_row = (float)location.row;
    return location;
}

LightLocation locate_light_centroid(const uint16_t *readings,
                                    size_t reading_count,
                                    uint8_t columns,
                                    uint8_t rows,
                                    uint16_t detection_threshold)
{
    LightLocation location = locate_light_peak(readings,
                                                reading_count,
                                                columns,
                                                rows,
                                                detection_threshold);
    if (!location.detected) {
        return location;
    }

    uint32_t total_weight = 0;
    uint32_t weighted_columns = 0;
    uint32_t weighted_rows = 0;

    for (size_t channel = 0; channel < reading_count; ++channel) {
        const uint16_t reading = readings[channel];
        if (reading < detection_threshold) {
            continue;
        }

        const uint8_t column = channel % columns;
        const uint8_t row = channel / columns;
        total_weight += reading;
        weighted_columns += reading * column;
        weighted_rows += reading * row;
    }

    if (total_weight == 0) {
        return empty_location();
    }

    location.centroid_column = (float)weighted_columns / total_weight;
    location.centroid_row = (float)weighted_rows / total_weight;
    location.column = (uint8_t)location.centroid_column;
    location.row = (uint8_t)location.centroid_row;
    return location;
}

LightLocation light_location_rotate_180(LightLocation location,
                                        uint8_t columns,
                                        uint8_t rows)
{
    if (!location.detected || columns == 0 || rows == 0 || location.column >= columns ||
        location.row >= rows) {
        return location;
    }

    location.column = (uint8_t)(columns - 1U - location.column);
    location.row = (uint8_t)(rows - 1U - location.row);
    location.centroid_column = (float)(columns - 1U) - location.centroid_column;
    location.centroid_row = (float)(rows - 1U) - location.centroid_row;
    return location;
}
