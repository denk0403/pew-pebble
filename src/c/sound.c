#include <pebble.h>
#include "sound.h"
#include "mixer.h"

// Cache the five effects at 8 bits per sample. Only the active voices
// are mixed and expanded to 16 bits while the speaker is running.
enum { SHOT_LENGTH = 240 * SAMPLES_PER_MS };
static int8_t s_photon[SHOT_LENGTH], s_plasma[330 * SAMPLES_PER_MS],
              s_ion[160 * SAMPLES_PER_MS], s_tesla[210 * SAMPLES_PER_MS],
              s_void[360 * SAMPLES_PER_MS];

static const Clip s_clips[GUN_COUNT] = {
  [GUN_PHOTON] = {s_photon, ARRAY_LENGTH(s_photon)},
  [GUN_PLASMA] = {s_plasma, ARRAY_LENGTH(s_plasma)},
  [GUN_ION] = {s_ion, ARRAY_LENGTH(s_ion)},
  [GUN_TESLA] = {s_tesla, ARRAY_LENGTH(s_tesla)},
  [GUN_VOID] = {s_void, ARRAY_LENGTH(s_void)},
};

static int tone(uint16_t phase, int level) {
  return sin_lookup(phase) * level / TRIG_MAX_RATIO;
}

static void synthesize(GunId gun, int8_t *samples, int length) {
  uint16_t phase = 0, mod = 0;
  uint32_t noise = 73;
  for (int i = 0; i < length; ++i) {
    int env = (length - i) * 1024 / length;
    int sweep = env * env / 1024;
    int wave;
    switch (gun) {
      case GUN_PLASMA:
        // A heavy falling note with progressively slower bubbles.
        mod += (14 + sweep / 32) * TRIG_MAX_ANGLE / 16000;
        phase += (285 + sweep + tone(mod, 160)) * TRIG_MAX_ANGLE / 16000;
        wave = tone(phase, 65) + tone(2 * phase, 31) + tone(3 * phase, 15);
        break;
      case GUN_ION:
        // A narrow, high whistle with a second, slightly detuned rail.
        phase += (1120 + 3 * sweep) * TRIG_MAX_ANGLE / 16000;
        mod += 11 * TRIG_MAX_ANGLE / 16000;
        wave = tone(phase, 79) + tone(phase + mod, 23);
        break;
      case GUN_TESLA: {
        // Short bursts of noise over a tearing, stepped buzz.
        noise = noise * 1664525u + 1013904223u;
        int spark = (int)(noise >> 24) - 128;
        int hz = 550 + 2 * sweep + 3 * spark;
        phase += hz * TRIG_MAX_ANGLE / 16000;
        int gap = i % (17 * SAMPLES_PER_MS);
        wave = tone(phase, 43) + (phase < 32768 ? 22 : -22);
        wave += gap < 5 * SAMPLES_PER_MS ? spark / 2 : spark / 6;
        break;
      }
      case GUN_VOID: {
        // Phase distortion and a ringing, inharmonic echo.
        phase += (205 + sweep / 2) * TRIG_MAX_ANGLE / 16000;
        mod += (510 + sweep / 4) * TRIG_MAX_ANGLE / 16000;
        wave = tone(phase + tone(mod, 20 * env), 80) + tone(3 * phase, 20);
        int echo = 57 * SAMPLES_PER_MS;
        if (i >= echo) wave += samples[i - echo] / 3;
        break;
      }
      default: return;
    }
    if (i < 2 * SAMPLES_PER_MS) env = env * i / (2 * SAMPLES_PER_MS);
    int value = wave * env / 1024;
    samples[i] = value > 127 ? 127 : value < -127 ? -127 : value;
  }
}

void sound_init(void) {
  // A short upward chirp, a curved pitch dive and a quiet trailing echo.
  // Synthesize once on launch, so each shot only has to start playback.
  uint16_t phase = 0;
  const int attack = 7 * SAMPLES_PER_MS;
  const int echo = 43 * SAMPLES_PER_MS;
  for (int i = 0; i < SHOT_LENGTH; ++i) {
    int remaining = SHOT_LENGTH - i;
    int envelope = remaining * 1024 / SHOT_LENGTH;
    int hz = 390 + 1830 * envelope * envelope / (1024 * 1024);
    if (i < attack) {
      hz -= 950 * (attack - i) / attack;
      envelope = envelope * i / attack;
    }
    phase += hz * TRIG_MAX_ANGLE / 16000;
    int wave = (sin_lookup(phase) * 85 + sin_lookup((uint16_t)(2 * phase)) * 17)
               / TRIG_MAX_RATIO;
    int sample = wave * envelope / 1024;
    if (i >= echo) sample += s_photon[i - echo] * remaining / (6 * SHOT_LENGTH);
    s_photon[i] = sample;
  }
  synthesize(GUN_PLASMA, s_plasma, ARRAY_LENGTH(s_plasma));
  synthesize(GUN_ION, s_ion, ARRAY_LENGTH(s_ion));
  synthesize(GUN_TESLA, s_tesla, ARRAY_LENGTH(s_tesla));
  synthesize(GUN_VOID, s_void, ARRAY_LENGTH(s_void));
}

// Let the speaker start before submitting a batch. Sending tiny packets
// during startup makes the firmware insert silence between them.
enum { STARTUP_MS = 80, BLOCK_MS = 10, RETRY_MS = 8, TIMEOUT_MS = 240 };

static Mixer s_mixer;
static AppTimer *s_pump;
static bool s_open;
static int16_t s_block[BLOCK_MS * SAMPLES_PER_MS];
static uint32_t s_pending;
static int s_due_ms, s_last_ms;

static void advance_clock(void) {
  // Only measure short intervals. A wall-clock correction must not skip
  // or repeat a whole second of samples in the middle of a burst.
  int now = time_ms(NULL, NULL);
  s_due_ms += (now + 1000 - s_last_ms) % 1000;
  s_last_ms = now;
}

void sound_stop(void) {
  if (s_pump) app_timer_cancel(s_pump);
  speaker_stop();
  s_open = false;
  s_pump = NULL;
  s_pending = 0;
  s_mixer = (Mixer){0};
}

static void pump(void *context) {
  s_pump = NULL;
  advance_clock();
  if (s_due_ms > TIMEOUT_MS || speaker_is_muted()) {
    if (s_due_ms > TIMEOUT_MS) APP_LOG(APP_LOG_LEVEL_WARNING, "Audio stream stalled");
    sound_stop();
    return;
  }

  int next_ms = RETRY_MS;
  if (!s_open) {
    // Retry asynchronously if the previous burst is still draining.
    s_open = speaker_stream_open(SpeakerPcmFormat_16kHz_16bit, 85);
    if (s_open) next_ms = STARTUP_MS;
  } else {
    while (s_due_ms >= BLOCK_MS) {
      if (!s_pending) {
        if (!mixer_render(&s_mixer, s_block, ARRAY_LENGTH(s_block))) {
          speaker_stream_close();
          s_open = false;
          return;
        }
        s_pending = sizeof(s_block);
      }
      const uint8_t *next = (const uint8_t *)s_block + sizeof(s_block) - s_pending;
      s_pending -= speaker_stream_write(next, s_pending);
      if (s_pending) break;  // Resume this block when the buffer has room.
      s_due_ms -= BLOCK_MS;
    }
  }

  s_pump = app_timer_register(next_ms, pump, NULL);
  if (!s_pump) sound_stop();
}

void sound_play(GunId gun) {
  if (speaker_is_muted()) return;
  if (s_pump) {
    // Place the attack at the event time, even between audio callbacks.
    advance_clock();
    int delay = s_due_ms - (s_pending ? BLOCK_MS : 0);
    mixer_trigger(&s_mixer, s_clips[gun], delay > 0 ? delay : 0);
  } else {
    s_last_ms = time_ms(NULL, NULL);
    s_due_ms = 0;
    mixer_trigger(&s_mixer, s_clips[gun], 0);
    pump(NULL);
  }
}
