#pragma once
#include <stdbool.h>
#include <stdint.h>

// Even at the fastest cadence (80 ms), five voices cover a 360 ms tail.
enum { SAMPLES_PER_MS = 16, MAX_VOICES = 5 };

typedef struct {
  const int8_t *samples;
  int length;
} Clip;

typedef struct {
  Clip clip;
  int position; // Negative while waiting for the attack.
} Voice;

typedef struct {
  Voice voices[MAX_VOICES];
} Mixer;

void mixer_trigger(Mixer *m, Clip clip, unsigned delay_ms);
bool mixer_render(Mixer *m, int16_t *out, unsigned count);
