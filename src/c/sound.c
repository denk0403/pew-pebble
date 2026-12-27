#include <pebble.h>
#include "sound.h"

enum { DURATION_MS = 240, SAMPLES_PER_MS = 16, LENGTH = DURATION_MS * SAMPLES_PER_MS };
static int8_t s_pcm[LENGTH];

void sound_init(void) {
  // A short upward chirp, a curved pitch dive and a quiet trailing echo.
  // Synthesize once on launch, so each shot only has to start playback.
  uint16_t phase = 0;
  const int attack = 7 * SAMPLES_PER_MS;
  const int echo = 43 * SAMPLES_PER_MS;
  for (int i = 0; i < LENGTH; ++i) {
    int remaining = LENGTH - i;
    int envelope = remaining * 1024 / LENGTH;
    int hz = 390 + 1830 * envelope * envelope / (1024 * 1024);
    if (i < attack) {
      hz -= 950 * (attack - i) / attack;
      envelope = envelope * i / attack;
    }
    phase += hz * TRIG_MAX_ANGLE / 16000;
    int wave = (sin_lookup(phase) * 85 + sin_lookup((uint16_t)(2 * phase)) * 17)
               / TRIG_MAX_RATIO;
    int sample = wave * envelope / 1024;
    if (i >= echo) sample += s_pcm[i - echo] * remaining / (6 * LENGTH);
    s_pcm[i] = sample;
  }
}

void sound_play(void) {
  if (speaker_is_muted()) return;
  // Match the root note to play the PCM at its original speed.
  const SpeakerSample sample = {
    .data = s_pcm, .num_bytes = sizeof(s_pcm),
    .format = SpeakerPcmFormat_16kHz_8bit, .base_midi_note = 60,
  };
  const SpeakerNote note = { .midi_note = 60, .duration_ms = DURATION_MS };
  const SpeakerTrack track = { .notes = &note, .num_notes = 1, .sample = &sample };
  if (!speaker_play_tracks(&track, 1, 85)) {
    APP_LOG(APP_LOG_LEVEL_WARNING, "Speaker unavailable");
  }
}
