#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct {
  int16_t x, y, z;
} Vector;

typedef struct {
  Vector gravity;
  Vector history[4];
  Vector stroke_origin;
  int32_t min_onset, min_travel, speed, travel;
  int8_t direction;
  uint8_t stroke_age;
  uint8_t index, count, cooldown, interval_samples;
  bool active;
} Motion;

// Configure before the first sample. Changing the slider cancels a partial flick.
void motion_set_sensitivity(Motion *motion, int sensitivity);

// Set interval_samples to the gun cooldown in 10 ms samples.
// Feed one sample per 10 ms. Acceleration is measured in milli-g.
bool motion_update(Motion *motion, Vector sample, bool vibrating);
