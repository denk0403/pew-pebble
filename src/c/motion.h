#pragma once
#include <stdbool.h>
#include <stdint.h>

typedef struct {
  int16_t x, y, z;
} Vector;

typedef struct {
  Vector gravity;
  Vector history[4];
  uint8_t index, count, cooldown, interval_samples;
  bool active;
} Motion;

// Set interval_samples to the gun cooldown in 10 ms samples.
// Feed one sample per 10 ms. Acceleration is measured in milli-g.
bool motion_update(Motion *motion, Vector sample, bool vibrating);
