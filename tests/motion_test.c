#include <assert.h>
#include <stdio.h>
#include "../src/c/motion.h"

static void settle(Motion *m, Vector rest, int count) {
  for (int i = 0; i < count; ++i) assert(!motion_update(m, rest, false));
}

static void test_grip(int sign) {
  Motion m = {.interval_samples = 10};
  Vector rest = {0, sign * 1000, 0};
  settle(&m, rest, 10);
  // Forward thrusts, lateral movement and mixed-axis knocks.
  assert(!motion_update(&m, (Vector){650, rest.y, 0}, false));
  settle(&m, rest, 6);
  assert(!motion_update(&m, (Vector){0, rest.y, -800}, false));
  settle(&m, rest, 6);
  assert(!motion_update(&m, (Vector){70, rest.y + 320, -300}, false));
  settle(&m, rest, 6);
  // A slow swing in the target axis and simulated vibration.
  for (int i = -15; i <= 15; ++i) {
    int offset = (15 - (i < 0 ? -i : i)) * 34;
    assert(!motion_update(&m, (Vector){0, rest.y + offset, 0}, false));
  }
  assert(!motion_update(&m, (Vector){0, rest.y + 900, 0}, true));
  settle(&m, rest, 8);

  // Alternate up and down at exactly 100 ms intervals, including rebounds.
  for (int i = 0; i < 15; ++i) {
    int dir = i % 2 ? -1 : 1;
    assert(motion_update(&m, (Vector){60, rest.y + dir * 295, 90}, false));
    assert(!motion_update(&m, (Vector){0, rest.y - dir * 420, 0}, false));
    settle(&m, rest, 8);
  }

  // An early flick at 90 ms is discarded, including its release.
  assert(motion_update(&m, (Vector){0, rest.y + 330, 0}, false));
  settle(&m, rest, 8);
  assert(!motion_update(&m, (Vector){0, rest.y - 310, 0}, false));
  settle(&m, rest, 50);

  // A smaller flick spread over four samples.
  for (int i = 1; i <= 4; ++i) {
    assert(motion_update(&m, (Vector){0, rest.y - i * 95, 0}, false) == (i == 4));
  }

  // Continuous up/down motion, with no rest samples between strokes.
  settle(&m, rest, 14);
  const int swing[] = {0, 247, 470, 647, 761, 800, 761, 647, 470, 247};
  int shots = 0;
  for (int i = 0; i < 100; ++i) {
    int y = rest.y + (i / 10 % 2 ? -1 : 1) * swing[i % 10];
    if (motion_update(&m, (Vector){0, y, 0}, false)) ++shots;
  }
  assert(shots == 10);
}

static void test_cooldown(int interval_samples, int pulse_ms) {
  Vector rest = {0, 1000, 0}, kick = {0, 1400, 0};
  Motion m = {.interval_samples = interval_samples};
  settle(&m, rest, 10);
  assert(motion_update(&m, kick, false));
  settle(&m, rest, interval_samples - 1);
  assert(motion_update(&m, kick, false));
  settle(&m, rest, interval_samples - 2);
  assert(!motion_update(&m, kick, false));
  settle(&m, rest, 10);

  // Samples arrive 10, 20, ... ms after the trigger. For Photon the first
  // clean sample can be the next shot itself.
  assert(pulse_ms < interval_samples * 10);
  int noisy_samples = pulse_ms / 10;
  for (int shot = 0; shot < 5; ++shot) {
    assert(motion_update(&m, kick, false));
    for (int i = 0; i < noisy_samples; ++i) {
      Vector rumble = {0, i % 2 ? 1800 : 200, 0};
      assert(!motion_update(&m, rumble, true));
    }
    settle(&m, rest, interval_samples - 1 - noisy_samples);
  }
  settle(&m, rest, 15);
}

int main(void) {
  test_cooldown(10, 92);
  test_cooldown(15, 133);
  test_cooldown(8, 50);
  test_cooldown(12, 75);
  test_cooldown(14, 108);
  test_grip(1);
  test_grip(-1);
  Motion m = {.interval_samples = 10};
  Vector flat = {0, 0, -1000};
  settle(&m, flat, 10);
  assert(!motion_update(&m, (Vector){0, 670, -1000}, false));
  settle(&m, flat, 10);
  assert(!motion_update(&m, (Vector){0, 0, -1480}, false));
  puts("Motion tests passed");
}
