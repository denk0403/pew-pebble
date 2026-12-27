#include <assert.h>
#include <stdio.h>
#include "../src/c/motion.h"

static const Vector rest = {0, 0, -1000};

static void settle(Motion *m, unsigned count) {
  for (unsigned i = 0; i < count; ++i) assert(!motion_update(m, rest, false));
}

int main(void) {
  Motion m = {0};
  settle(&m, 4);
  // A slow tilt and sensor noise should be silent.
  for (int i = 0; i < 50; ++i) {
    assert(!motion_update(&m, (Vector){20 * i, (i % 2) * 28, 20 * i - 1000}, false));
  }
  for (int i = 49; i >= 0; --i) {
    assert(!motion_update(&m, (Vector){20 * i, 0, 20 * i - 1000}, false));
  }

  // One shot per flick, even if the wrist rebounds several times.
  assert(motion_update(&m, (Vector){260, 0, -1000}, false));
  assert(!motion_update(&m, (Vector){-400, 0, -1000}, false));
  settle(&m, 10);
  assert(!motion_update(&m, (Vector){0, 0, -1300}, false));
  settle(&m, 5);
  assert(motion_update(&m, (Vector){0, 0, -1300}, false));
  for (int i = 0; i < 50; ++i) {
    assert(!motion_update(&m, (Vector){0, (i % 2) * 500, -1000}, false));
  }
  settle(&m, 5);
  assert(motion_update(&m, (Vector){0, -300, -1000}, false));
  settle(&m, 16);

  // Even a large vibration and its return to baseline should be ignored.
  assert(!motion_update(&m, (Vector){1400, 1100, 800}, true));
  settle(&m, 6);
  // A softer, diagonal flick can cross the threshold over two samples.
  assert(!motion_update(&m, (Vector){130, 130, -1000}, false));
  assert(motion_update(&m, (Vector){260, 260, -1000}, false));
  puts("Motion tests passed");
}
