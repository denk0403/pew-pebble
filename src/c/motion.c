#include "motion.h"

enum {
  ONSET_MG = 225,
  MAX_STROKE_SAMPLES = 16,
  MAX_ACCEL_MG = 2000,
  RELEASE_MG = 120,
};

void motion_set_sensitivity(Motion *m, int sensitivity) {
  // A small linear term keeps fine control at the light end. The cubic
  // term spreads the rest of the range over progressively larger strokes.
  int d = 100 - sensitivity;
  m->min_onset = ONSET_MG + 2 * d;
  m->min_travel = ONSET_MG + 4 * d + (d * d * d + 12) / 25;
  m->stroke_age = 0;
}

static int64_t square(int32_t v) {
  return (int64_t)v * v;
}

// In a thumb-up grip the strap (Y) is vertical. The sign can flip with
// the wrist or watch orientation. Reject thrusts (X) and sideways swings (Z).
static bool along_strap(Vector a, Vector b) {
  int64_t y2 = square(a.y - b.y);
  return y2 >= 2 * (square(a.x - b.x) + square(a.z - b.z));
}

// Integrate one acceleration lobe against its starting pose. At 100 Hz
// one mg * sample^2 is about one micrometre. Bound both time and amplitude
// so a single knock or slow gravity drift cannot simulate a broad stroke.
static bool advance_stroke(Motion *m, Vector sample) {
  int accel = (sample.y - m->stroke_origin.y) * m->direction;
  if (accel < RELEASE_MG || !along_strap(sample, m->stroke_origin) ||
      m->stroke_age >= MAX_STROKE_SAMPLES) {
    m->stroke_age = 0;
    return false;
  }
  ++m->stroke_age;
  m->speed += accel > MAX_ACCEL_MG ? MAX_ACCEL_MG : accel;
  m->travel += m->speed;
  return m->travel >= m->min_travel;
}

bool motion_update(Motion *m, Vector sample, bool vibrating) {
  if (m->cooldown) --m->cooldown;
  if (vibrating) {
    m->stroke_age = 0;
    // Recoil can end less than one sample before the next shot. Hold the
    // pre-pulse pose in both detection windows and discard all motor data.
    if (m->cooldown && m->count == 4) {
      for (int i = 0; i < 4; ++i) m->history[i] = m->gravity;
    } else {
      m->count = 0;
    }
    m->active = false;
    return false;
  }

  if (!m->count) m->gravity = sample;
  // Estimate the pose over ~160 ms, before incorporating the new impulse.
  Vector g = m->gravity;
  m->gravity.x += (sample.x - g.x) / 16;
  // Limit how far a flick can pull the vertical reference off center.
  int delta = sample.y - g.y;
  m->gravity.y += (delta > 150 ? 150 : delta < -150 ? -150 : delta) / 16;
  m->gravity.z += (sample.z - g.z) / 16;

  Vector older = m->history[m->index];
  Vector recent = m->history[(m->index + 2) % 4];
  Vector last = m->history[(m->index + 3) % 4];
  m->history[m->index] = sample;
  m->index = (m->index + 1) % 4;
  if (m->count < 4) {
    ++m->count;
    return false;
  }

  // Re-arm during the cooldown so successive flicks need no extra pause.
  // A sustained movement or a rebound starting too early cannot queue a shot.
  int dy = sample.y - recent.y;
  if (m->active) {
    if (square(sample.y - last.y) < square(RELEASE_MG) && square(dy) < square(RELEASE_MG)) {
      m->active = false;
    }
    return false;
  }
  if (m->stroke_age && !m->cooldown) {
    if (!advance_stroke(m, sample)) return false;
  } else {
    m->stroke_age = 0;
    if (square(g.y) < square(650) || square(g.y) < square(g.x) + square(g.z)) return false;
    int direction = dy < 0 ? -1 : 1;
    int fast = dy * direction;
    if (fast < RELEASE_MG) return false;
    // Normalize the 40 ms change to the 20 ms scale. Only a change in the
    // current direction can contribute, so a previous jolt cannot replay.
    int slow = (sample.y - older.y) * direction * 25 / 36;
    int onset = along_strap(sample, recent) ? fast : 0;
    if (slow > onset && along_strap(sample, older)) onset = slow;
    if (onset < m->min_onset) return false;
    if (m->cooldown) {
      m->active = true;
      return false;
    }
    int initial = onset > MAX_ACCEL_MG ? MAX_ACCEL_MG : onset;
    if (initial < m->min_travel) {
      if ((sample.y - g.y) * direction < RELEASE_MG) return false;
      m->stroke_origin = g;
      m->direction = direction;
      m->stroke_age = 1;
      m->speed = m->travel = initial;
      return false;
    }
  }
  m->stroke_age = 0;
  m->active = true;
  m->cooldown = m->interval_samples;
  return true;
}
