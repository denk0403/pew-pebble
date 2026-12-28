#include <pebble.h>
#include "motion.h"
#include "sound.h"

static Window *s_window;
static Layer *s_canvas;
static GBitmap *s_hud, *s_blaster;
static Motion s_motion;
static AppTimer *s_timer, *s_repeat;
static GunId s_gun;
static GColor s_palette[16];
static int s_frame;
static char s_clock[6];
static const char *s_period;

enum { FRAMES = 5, HOLD_MS = 150 };

enum { PERSIST_SOUND = 1, PERSIST_VIBRATION = 2, PERSIST_SENSITIVITY = 3 };
static bool s_sound_enabled, s_vibration_enabled;
static int s_sensitivity = 50;

static bool read_enabled(uint32_t key) {
  return !persist_exists(key) || persist_read_bool(key);
}

static void update_enabled(Tuple *value, uint32_t key, bool *enabled) {
  if (!value || (value->type != TUPLE_INT && value->type != TUPLE_UINT)) return;
  bool next = value->value->uint8 != 0;
  if (*enabled == next) return;
  *enabled = next;
  if (persist_write_bool(key, next) < 0) {
    APP_LOG(APP_LOG_LEVEL_WARNING, "Could not save setting %d", (int)key);
  }
}

static void receive_settings(DictionaryIterator *inbox, void *context) {
  update_enabled(dict_find(inbox, MESSAGE_KEY_SoundEnabled), PERSIST_SOUND, &s_sound_enabled);
  update_enabled(dict_find(inbox, MESSAGE_KEY_VibrationEnabled), PERSIST_VIBRATION,
                 &s_vibration_enabled);
  Tuple *slider = dict_find(inbox, MESSAGE_KEY_Sensitivity);
  if (slider && (slider->type == TUPLE_INT || slider->type == TUPLE_UINT)) {
    uint32_t value = slider->length == 1 ? slider->value->uint8 :
                     slider->length == 2 ? slider->value->uint16 : slider->value->uint32;
    if (value <= 100 && (int)value != s_sensitivity) {
      s_sensitivity = (int)value;
      motion_set_sensitivity(&s_motion, s_sensitivity);
      if (persist_write_int(PERSIST_SENSITIVITY, s_sensitivity) < 0) {
        APP_LOG(APP_LOG_LEVEL_WARNING, "Could not save sensitivity");
      }
    }
  }
  if (!s_sound_enabled) sound_stop();
  if (!s_vibration_enabled) vibes_cancel();
}

typedef struct {
  const char *name;
  uint32_t sprite;
  int cooldown_ms, recoil;
  uint32_t pulse_ms;
  GColor bright, mid, dim;
} Gun;

// The watch sets motor strength. Keep each pulse shorter than its cooldown.
static const Gun s_guns[GUN_COUNT] = {
  [GUN_PHOTON] = {"PHOTON", RESOURCE_ID_BLASTER, 100, 8, 92,
                  GColorCyan, GColorTiffanyBlue, GColorMidnightGreen},
  [GUN_PLASMA] = {"PLASMA", RESOURCE_ID_PLASMA, 150, 11, 133,
                  GColorRichBrilliantLavender, GColorLavenderIndigo, GColorIndigo},
  [GUN_ION] = {"ION", RESOURCE_ID_ION, 80, 4, 50,
               GColorElectricBlue, GColorPictonBlue, GColorOxfordBlue},
  [GUN_TESLA] = {"TESLA", RESOURCE_ID_TESLA, 120, 7, 75,
                 GColorYellow, GColorChromeYellow, GColorWindsorTan},
  [GUN_VOID] = {"VOID", RESOURCE_ID_VOID, 140, 9, 108,
                GColorMagenta, GColorJazzberryJam, GColorImperialPurple},
};

static void tint_hud(const Gun *gun) {
  if (!s_hud || gbitmap_get_format(s_hud) != GBitmapFormat4BitPalette) return;
  GColor *palette = gbitmap_get_palette(s_hud);
  for (unsigned i = 0; i < ARRAY_LENGTH(s_palette); ++i) {
    switch (s_palette[i].argb) {
      case GColorCyanARGB8: palette[i] = gun->bright; break;
      case GColorTiffanyBlueARGB8: palette[i] = gun->mid; break;
      case GColorMidnightGreenARGB8: palette[i] = gun->dim; break;
    }
  }
}

static void draw_power(GContext *ctx, int bottom, int right) {
  // Slanted capacitor bars empty on a shot and refill during recoil.
  for (int i = 0; i < 10; ++i) {
    GColor color = i < 10 - s_frame * 2 ? s_guns[s_gun].bright : s_guns[s_gun].dim;
    graphics_context_set_fill_color(ctx, color);
    for (int j = 0; j < 4; ++j) {
      graphics_fill_rect(ctx, GRect(34 + 8 * i - j, bottom - 27 + 4 * j, 6, 4),
                         0, GCornerNone);
    }
  }
  graphics_context_set_text_color(ctx, s_frame ? s_guns[s_gun].bright : GColorWhite);
  graphics_draw_text(ctx, s_guns[s_gun].name, fonts_get_system_font(FONT_KEY_GOTHIC_24_BOLD),
                     GRect(right - 81, bottom - 35, 81, 32),
                     GTextOverflowModeTrailingEllipsis, GTextAlignmentRight, NULL);
}

static void draw_flash(GContext *ctx, GPoint tip) {
  GPoint end = GPoint(189, 46);
  int radius = (s_frame - 2) * 5;
  GColor bright = s_guns[s_gun].bright;
  graphics_context_set_stroke_color(ctx, bright);
  graphics_context_set_fill_color(ctx, bright);
  graphics_context_set_stroke_width(ctx, 3);
  if (s_gun == GUN_PLASMA) {
    GPoint orb = GPoint(end.x - radius, end.y + radius / 2);
    graphics_draw_line(ctx, tip, orb);
    graphics_fill_circle(ctx, orb, radius / 2 + 4);
    graphics_fill_circle(ctx, GPoint(tip.x + 3, tip.y - 10), 3);
    graphics_fill_circle(ctx, GPoint(tip.x + 14, tip.y + 3), 2);
    graphics_context_set_fill_color(ctx, GColorWhite);
    graphics_fill_circle(ctx, orb, radius / 3 + 1);
    return;
  }
  if (s_gun == GUN_ION) {
    for (int y = -3; y <= 3; y += 6) {
      graphics_draw_line(ctx, GPoint(tip.x, tip.y + y), GPoint(end.x, end.y + y));
    }
    graphics_context_set_stroke_color(ctx, GColorWhite);
    graphics_context_set_stroke_width(ctx, 1);
    graphics_draw_line(ctx, tip, end);
    return;
  }
  if (s_gun == GUN_TESLA) {
    int bend = s_frame % 2 ? 6 : -6;
    GPoint a = GPoint(tip.x + 16, tip.y - 7 - bend);
    GPoint b = GPoint(tip.x + 18, tip.y - 10 + bend);
    graphics_draw_line(ctx, tip, a);
    graphics_draw_line(ctx, a, b);
    graphics_draw_line(ctx, b, end);
    graphics_context_set_stroke_width(ctx, 1);
    graphics_context_set_stroke_color(ctx, GColorWhite);
    graphics_draw_line(ctx, a, GPoint(a.x + 8, a.y - 7));
    graphics_draw_line(ctx, b, GPoint(b.x + 13, b.y + 3));
    return;
  }
  if (s_gun == GUN_VOID) {
    GPoint core = GPoint(184 - radius, 49 + radius / 2);
    graphics_draw_line(ctx, tip, core);
    graphics_draw_circle(ctx, core, 15 - radius / 2);
    graphics_context_set_fill_color(ctx, GColorBlack);
    graphics_fill_circle(ctx, core, 12 - radius / 2);
    graphics_context_set_stroke_width(ctx, 1);
    graphics_context_set_stroke_color(ctx, GColorWhite);
    graphics_draw_circle(ctx, core, 11 - radius / 2);
    return;
  }
  graphics_context_set_stroke_color(ctx, GColorOrange);
  graphics_context_set_stroke_width(ctx, 7);
  graphics_draw_line(ctx, tip, end);
  graphics_context_set_stroke_color(ctx, GColorYellow);
  graphics_context_set_stroke_width(ctx, 3);
  graphics_draw_line(ctx, tip, end);
  graphics_context_set_fill_color(ctx, GColorChromeYellow);
  graphics_fill_circle(ctx, tip, radius / 2 + 1);
  graphics_context_set_stroke_color(ctx, GColorWhite);
  graphics_context_set_stroke_width(ctx, 1);
  graphics_draw_line(ctx, tip, end);
  for (int angle = 0; angle < 360; angle += 45) {
    int a = DEG_TO_TRIGANGLE(angle);
    graphics_draw_line(ctx, tip, GPoint(tip.x + radius * cos_lookup(a) / TRIG_MAX_RATIO,
                                       tip.y + radius * sin_lookup(a) / TRIG_MAX_RATIO));
  }
  graphics_context_set_fill_color(ctx, GColorWhite);
  graphics_fill_circle(ctx, tip, radius / 3);
}

static void draw(Layer *layer, GContext *ctx) {
  GRect bounds = layer_get_bounds(layer);
  int right = bounds.size.w - 9;
  graphics_context_set_compositing_mode(ctx, GCompOpSet);
  if (s_hud) graphics_draw_bitmap_in_rect(ctx, s_hud, bounds);
  graphics_context_set_text_color(ctx, GColorCeleste);
  int clock_right = right;
  if (s_period) {
    graphics_draw_text(ctx, s_period, fonts_get_system_font(FONT_KEY_GOTHIC_14_BOLD),
                       GRect(right - 20, 12, 20, 17), GTextOverflowModeTrailingEllipsis,
                       GTextAlignmentRight, NULL);
    clock_right -= 21;
  }
  graphics_draw_text(ctx, s_clock, fonts_get_system_font(FONT_KEY_LECO_20_BOLD_NUMBERS),
                     GRect(clock_right - 65, 5, 65, 29), GTextOverflowModeTrailingEllipsis,
                     GTextAlignmentRight, NULL);

  int kick = s_frame > 1 ? (s_frame - 1) * s_guns[s_gun].recoil / (FRAMES - 1) : 0;
  if (s_blaster) {
    GRect sprite = gbitmap_get_bounds(s_blaster);
    sprite.origin = GPoint(12 - kick, 41 + kick / 2);
    graphics_draw_bitmap_in_rect(ctx, s_blaster, sprite);
  }
  if (s_frame >= 3) draw_flash(ctx, GPoint(155 - kick, 63 + kick / 2));
  draw_power(ctx, bounds.size.h, right);
}

static void next_frame(void *context);

static void set_frame(int frame) {
  s_frame = frame;
  if (frame) {
    s_timer = app_timer_register(s_guns[s_gun].cooldown_ms / FRAMES, next_frame, NULL);
    if (!s_timer) s_frame = 0;
  }
  layer_mark_dirty(s_canvas);
}

static void next_frame(void *context) {
  s_timer = NULL;
  set_frame(s_frame - 1);
}

static void fire(void) {
  if (s_sound_enabled) sound_play(s_gun);
  if (s_vibration_enabled && !quiet_time_is_active()) {
    vibes_enqueue_custom_pattern((VibePattern){
      .durations = &s_guns[s_gun].pulse_ms, .num_segments = 1,
    });
  }
  s_motion.cooldown = s_motion.interval_samples;
  if (s_timer) app_timer_cancel(s_timer);
  set_frame(FRAMES);
}

static void on_accel(AccelData *data, uint32_t count) {
  for (uint32_t i = 0; i < count; ++i) {
    Vector sample = {data[i].x, data[i].y, data[i].z};
    if (motion_update(&s_motion, sample, data[i].did_vibrate) && !s_repeat) fire();
  }
}

static void repeat_fire(void *context) {
  fire();
  s_repeat = app_timer_register(s_guns[s_gun].cooldown_ms, repeat_fire, NULL);
}

static void select_down(ClickRecognizerRef recognizer, void *context) {
  if (!s_canvas || s_repeat) return;
  if (!s_motion.cooldown) fire();
  s_repeat = app_timer_register(HOLD_MS, repeat_fire, NULL);
}

static void stop_repeat(void) {
  if (s_repeat) app_timer_cancel(s_repeat);
  s_repeat = NULL;
}

static void select_up(ClickRecognizerRef recognizer, void *context) {
  stop_repeat();
}

static void cycle(ClickRecognizerRef recognizer, void *context) {
  if (!s_canvas) return;
  int step = click_recognizer_get_button_id(recognizer) == BUTTON_ID_UP ? 1 : GUN_COUNT - 1;
  GunId next = (s_gun + step) % GUN_COUNT;
  const Gun *gun = &s_guns[next];
  GBitmap *sprite = gbitmap_create_with_resource(gun->sprite);
  if (!sprite) return;
  if (s_blaster) gbitmap_destroy(s_blaster);
  s_blaster = sprite;
  s_gun = next;
  s_motion.interval_samples = gun->cooldown_ms / 10;
  tint_hud(gun);
  if (s_timer) app_timer_cancel(s_timer);
  s_timer = NULL;
  set_frame(0);
}

static void configure_clicks(void *context) {
  window_single_click_subscribe(BUTTON_ID_UP, cycle);
  window_single_click_subscribe(BUTTON_ID_DOWN, cycle);
  window_raw_click_subscribe(BUTTON_ID_SELECT, select_down, select_up, NULL);
}

static void update_clock(struct tm *now, TimeUnits changed) {
  bool is_24h = clock_is_24h_style();
  strftime(s_clock, sizeof(s_clock), is_24h ? "%H:%M" : "%I:%M", now);
  s_period = is_24h ? NULL : (now->tm_hour < 12 ? "AM" : "PM");
  layer_mark_dirty(s_canvas);
}

static void appear(Window *window) {
  if (!s_canvas) return;
  time_t now = time(NULL);
  update_clock(localtime(&now), MINUTE_UNIT);
  tick_timer_service_subscribe(MINUTE_UNIT, update_clock);
  s_motion = (Motion){.interval_samples = s_guns[s_gun].cooldown_ms / 10};
  motion_set_sensitivity(&s_motion, s_sensitivity);
  accel_data_service_subscribe(2, on_accel);
  accel_service_set_sampling_rate(ACCEL_SAMPLING_100HZ);
}

static void disappear(Window *window) {
  stop_repeat();
  vibes_cancel();
  accel_data_service_unsubscribe();
  tick_timer_service_unsubscribe();
  if (s_timer) app_timer_cancel(s_timer);
  s_timer = NULL;
  s_frame = 0;
  sound_stop();
}

static void load(Window *window) {
  Layer *root = window_get_root_layer(window);
  s_canvas = layer_create(layer_get_bounds(root));
  if (!s_canvas) return;
  s_hud = gbitmap_create_with_resource(RESOURCE_ID_HUD);
  if (s_hud && gbitmap_get_format(s_hud) == GBitmapFormat4BitPalette) {
    memcpy(s_palette, gbitmap_get_palette(s_hud), sizeof(s_palette));
    tint_hud(&s_guns[s_gun]);
  }
  s_blaster = gbitmap_create_with_resource(s_guns[s_gun].sprite);
  layer_set_update_proc(s_canvas, draw);
  layer_add_child(root, s_canvas);
}

static void unload(Window *window) {
  if (s_canvas) layer_destroy(s_canvas);
  if (s_blaster) gbitmap_destroy(s_blaster);
  if (s_hud) gbitmap_destroy(s_hud);
  s_canvas = NULL;
  s_blaster = s_hud = NULL;
}

static void init(void) {
  s_window = window_create();
  if (!s_window) return;
  s_sound_enabled = read_enabled(PERSIST_SOUND);
  s_vibration_enabled = read_enabled(PERSIST_VIBRATION);
  if (persist_exists(PERSIST_SENSITIVITY)) {
    int saved = persist_read_int(PERSIST_SENSITIVITY);
    if (saved >= 0 && saved <= 100) s_sensitivity = saved;
  }
  app_message_register_inbox_received(receive_settings);
  AppMessageResult result = app_message_open(APP_MESSAGE_INBOX_SIZE_MINIMUM,
                                              APP_MESSAGE_OUTBOX_SIZE_MINIMUM);
  if (result != APP_MSG_OK) {
    APP_LOG(APP_LOG_LEVEL_ERROR, "Cannot receive settings: %d", (int)result);
  }
  sound_init();
  window_set_click_config_provider(s_window, configure_clicks);
  window_set_background_color(s_window, GColorBlack);
  window_set_window_handlers(s_window, (WindowHandlers) {
    .load = load, .appear = appear, .disappear = disappear, .unload = unload,
  });
  window_stack_push(s_window, true);
}

static void deinit(void) {
  app_message_deregister_callbacks();
  if (s_window) window_destroy(s_window);
}

int main(void) {
  init();
  if (s_window) app_event_loop();
  deinit();
}
