#include "motion.h"

enum {
  FAST_MG = 250,     // 20 ms
  SLOW_MG = 360,     // 40 ms
  RELEASE_MG = 120,
};

static int64_t square(int32_t v) {
  return (int64_t)v * v;
}

// In a thumb-up grip the strap (Y) is vertical. The sign can flip with
// the wrist or watch orientation. Reject thrusts (X) and sideways swings (Z).
static bool along_strap(Vector a, Vector b, int threshold) {
  int64_t y2 = square(a.y - b.y);
  return y2 >= square(threshold) &&
         y2 >= 2 * (square(a.x - b.x) + square(a.z - b.z));
}

bool motion_update(Motion *m, Vector sample, bool vibrating) {
  if (m->cooldown) --m->cooldown;
  if (vibrating) {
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
  m->gravity.y += (sample.y - g.y) / 16;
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
  if (square(g.y) < square(650) || square(g.y) < square(g.x) + square(g.z)) return false;
  // The longer window must still be moving in the same direction. Otherwise
  // it could replay an old impulse once the short window has already settled.
  bool building = (dy >= RELEASE_MG && sample.y > older.y) ||
                  (dy <= -RELEASE_MG && sample.y < older.y);
  if (!along_strap(sample, recent, FAST_MG) &&
      !(building && along_strap(sample, older, SLOW_MG))) return false;
  m->active = true;
  if (m->cooldown) return false;
  m->cooldown = m->interval_samples;
  return true;
}
