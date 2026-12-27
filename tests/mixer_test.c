#include <assert.h>
#include <stdio.h>
#include "../src/c/mixer.h"

int main(void) {
  enum { SHOT_LENGTH = 240 * SAMPLES_PER_MS };
  Mixer m = {0};
  int8_t shot[SHOT_LENGTH];
  Clip clip = {shot, SHOT_LENGTH};
  int16_t out[10 * SAMPLES_PER_MS];
  for (int i = 0; i < SHOT_LENGTH; ++i) shot[i] = i % 41 - 20;
  assert(!mixer_render(&m, out, 1));

  // Compare every sample to the sum of five independent shots, including
  // the 40 ms sections where three voices are playing at the same time.
  for (int ms = 0; ms < 640; ms += 10) {
    if (ms <= 400 && ms % 100 == 0) mixer_trigger(&m, clip, 0);
    assert(mixer_render(&m, out, 10 * SAMPLES_PER_MS));
    for (int i = 0; i < 10 * SAMPLES_PER_MS; ++i) {
      int expected = 0;
      for (int start = 0; start <= 400; start += 100) {
        int index = (ms - start) * SAMPLES_PER_MS + i;
        if (index >= 0 && index < SHOT_LENGTH) expected += shot[index];
      }
      assert(out[i] == expected * 256);
    }
  }
  assert(!mixer_render(&m, out, 1));

  // A trigger between writes must start at its own sample offset.
  mixer_trigger(&m, clip, 0);
  mixer_trigger(&m, clip, 4);
  assert(mixer_render(&m, out, 10 * SAMPLES_PER_MS));
  for (int i = 0; i < 10 * SAMPLES_PER_MS; ++i) {
    int second = i < 4 * SAMPLES_PER_MS ? 0 : shot[i - 4 * SAMPLES_PER_MS];
    assert(out[i] == (shot[i] + second) * 256);
  }

  // Switching to a shorter effect preserves the original tail.
  m = (Mixer){0};
  const int8_t pulse[] = {12, 13};
  mixer_trigger(&m, clip, 0);
  assert(mixer_render(&m, out, 100));
  mixer_trigger(&m, (Clip){pulse, 2}, 0);
  assert(mixer_render(&m, out, 3));
  assert(out[0] == (shot[100] + 12) * 256);
  assert(out[1] == (shot[101] + 13) * 256);
  assert(out[2] == shot[102] * 256);

  // The loudest possible overlap must retain polarity without wrapping.
  m = (Mixer){0};
  for (int i = 0; i < MAX_VOICES; ++i) mixer_trigger(&m, clip, 0);
  shot[0] = 127;
  shot[1] = -128;
  assert(mixer_render(&m, out, 2));
  assert(out[0] > 24576 && out[1] < -24576);
  puts("Mixer tests passed");
}
