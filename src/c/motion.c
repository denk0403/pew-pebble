#include "motion.h"

enum {
  JOLT_MG = 250,
  TWO_SAMPLE_JOLT_MG = 360,
  QUIET_MG = 100,
  QUIET_SAMPLES = 3,
  COOLDOWN_SAMPLES = 14,
};

static int64_t distance_squared(Vector a, Vector b) {
  int64_t x = a.x - b.x, y = a.y - b.y, z = a.z - b.z;
  return x * x + y * y + z * z;
}

bool motion_update(Motion *m, Vector sample, bool vibrating) {
  if (m->cooldown) --m->cooldown;
  if (vibrating || !m->initialized) {
    m->initialized = !vibrating;
    m->armed = false;
    m->quiet = 0;
    m->last = m->previous = sample;
    return false;
  }

  // Compare successive vectors instead of absolute force so orientation and
  // gravity don't matter. The second interval catches slightly softer flicks.
  int64_t fast = distance_squared(sample, m->last);
  int64_t slow = distance_squared(sample, m->previous);
  m->previous = m->last;
  m->last = sample;

  if (!m->armed) {
    m->quiet = fast < QUIET_MG * QUIET_MG ? m->quiet + 1 : 0;
    m->armed = m->quiet >= QUIET_SAMPLES && !m->cooldown;
    return false;
  }
  if (fast < JOLT_MG * JOLT_MG && slow < TWO_SAMPLE_JOLT_MG * TWO_SAMPLE_JOLT_MG) {
    return false;
  }
  m->armed = false;
  m->quiet = 0;
  m->cooldown = COOLDOWN_SAMPLES;
  return true;
}
