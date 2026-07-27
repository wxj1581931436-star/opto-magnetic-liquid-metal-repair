#pragma once

#include <stdbool.h>
#include <stddef.h>
#include <stdint.h>

typedef struct {
    bool detected;
    uint8_t peak_channel;
    uint8_t column;
    uint8_t row;
    float centroid_column;
    float centroid_row;
    uint16_t peak_value;
} LightLocation;

/**
 * Finds the strongest LDR value. Channels are ordered row by row:
 * 0..columns-1 are the first row, then the next row, and so on.
 */
LightLocation locate_light_peak(const uint16_t *readings,
                                size_t reading_count,
                                uint8_t columns,
                                uint8_t rows,
                                uint16_t detection_threshold);

/**
 * Calculates a thresholded, weighted centre point. Values below the threshold
 * are treated as background so room light does not pull the target away.
 */
LightLocation locate_light_centroid(const uint16_t *readings,
                                    size_t reading_count,
                                    uint8_t columns,
                                    uint8_t rows,
                                    uint16_t detection_threshold);

LightLocation light_location_rotate_180(LightLocation location,
                                        uint8_t columns,
                                        uint8_t rows);
