#include "mixer.h"

void mixer_trigger(Mixer *m, Clip clip, unsigned delay_ms) {
  // Prefer a free voice, then replace the tail closest to completion.
  Voice *slot = m->voices;
  for (int i = 1; i < MAX_VOICES; ++i) {
    Voice *v = &m->voices[i];
    if (v->clip.length - v->position < slot->clip.length - slot->position) slot = v;
  }
  *slot = (Voice){clip, -(int)delay_ms * SAMPLES_PER_MS};
}

bool mixer_render(Mixer *m, int16_t *out, unsigned count) {
  bool active = false;
  for (int i = 0; i < MAX_VOICES; ++i) {
    if (m->voices[i].position < m->voices[i].clip.length) active = true;
  }
  if (!active) return false;
  for (unsigned i = 0; i < count; ++i) {
    int sum = 0;
    for (int j = 0; j < MAX_VOICES; ++j) {
      Voice *v = &m->voices[j];
      if (v->position >= v->clip.length) continue;
      if (v->position >= 0) sum += v->clip.samples[v->position];
      ++v->position;
    }
    // Soft-limit only the loud peaks. Keep the original gain on quiet tails
    // instead of dropping their level each time a new shot starts.
    int magnitude = sum < 0 ? -sum : sum;
    if (magnitude > 96) {
      int excess = magnitude - 96;
      magnitude = 96 + 32 * excess / (32 + excess);
    }
    out[i] = (sum < 0 ? -magnitude : magnitude) * 256;
  }
  return true;
}
