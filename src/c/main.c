#include <pebble.h>
#include "motion.h"
#include "sound.h"

static Window *s_window;
static Layer *s_canvas;
static GBitmap *s_hud, *s_blaster;
static Motion s_motion;
static AppTimer *s_timer;
static int s_frame;
static char s_clock[6];
static const char *s_period;

enum { FRAMES = 5, FRAME_MS = 50 };

static void draw_power(GContext *ctx, int bottom, int right) {
  // Slanted capacitor bars empty on a shot and refill during recoil.
  for (int i = 0; i < 10; ++i) {
    GColor color = i < 10 - s_frame * 2 ? GColorCyan : GColorMidnightGreen;
    graphics_context_set_fill_color(ctx, color);
    for (int j = 0; j < 4; ++j) {
      graphics_fill_rect(ctx, GRect(34 + 9 * i - j, bottom - 27 + 4 * j, 7, 4),
                         0, GCornerNone);
    }
  }
  graphics_context_set_text_color(ctx, s_frame ? GColorChromeYellow : GColorWhite);
  graphics_draw_text(ctx, s_frame ? "FIRE" : "READY", fonts_get_system_font(FONT_KEY_GOTHIC_24_BOLD),
                     GRect(right - 68, bottom - 35, 68, 32),
                     GTextOverflowModeTrailingEllipsis, GTextAlignmentRight, NULL);
}

static void draw_flash(GContext *ctx, GPoint tip) {
  GPoint end = GPoint(189, 46);
  graphics_context_set_stroke_color(ctx, GColorOrange);
  graphics_context_set_stroke_width(ctx, 7);
  graphics_draw_line(ctx, tip, end);
  graphics_context_set_stroke_color(ctx, GColorYellow);
  graphics_context_set_stroke_width(ctx, 3);
  graphics_draw_line(ctx, tip, end);
  int radius = (s_frame - 2) * 5;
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

  int kick = s_frame > 1 ? s_frame - 1 : 0;
  if (s_blaster) {
    GRect sprite = gbitmap_get_bounds(s_blaster);
    sprite.origin = GPoint(12 - 2 * kick, 41 + kick);
    graphics_draw_bitmap_in_rect(ctx, s_blaster, sprite);
  }
  if (s_frame >= 3) draw_flash(ctx, GPoint(155 - 2 * kick, 63 + kick));
  draw_power(ctx, bounds.size.h, right);
}

static void next_frame(void *context);

static void set_frame(int frame) {
  s_frame = frame;
  if (frame) {
    s_timer = app_timer_register(FRAME_MS, next_frame, NULL);
    if (!s_timer) s_frame = 0;
  }
  layer_mark_dirty(s_canvas);
}

static void next_frame(void *context) {
  s_timer = NULL;
  set_frame(s_frame - 1);
}

static void on_accel(AccelData *data, uint32_t count) {
  for (uint32_t i = 0; i < count; ++i) {
    Vector sample = {data[i].x, data[i].y, data[i].z};
    if (motion_update(&s_motion, sample, data[i].did_vibrate)) {
      sound_play();
      if (s_timer) app_timer_cancel(s_timer);
      set_frame(FRAMES);
    }
  }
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
  s_motion = (Motion){0};
  accel_data_service_subscribe(2, on_accel);
  accel_service_set_sampling_rate(ACCEL_SAMPLING_50HZ);
}

static void disappear(Window *window) {
  accel_data_service_unsubscribe();
  tick_timer_service_unsubscribe();
  if (s_timer) app_timer_cancel(s_timer);
  s_timer = NULL;
  s_frame = 0;
  speaker_stop();
}

static void load(Window *window) {
  Layer *root = window_get_root_layer(window);
  s_canvas = layer_create(layer_get_bounds(root));
  if (!s_canvas) return;
  s_hud = gbitmap_create_with_resource(RESOURCE_ID_HUD);
  s_blaster = gbitmap_create_with_resource(RESOURCE_ID_BLASTER);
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
  sound_init();
  window_set_background_color(s_window, GColorBlack);
  window_set_window_handlers(s_window, (WindowHandlers) {
    .load = load, .appear = appear, .disappear = disappear, .unload = unload,
  });
  window_stack_push(s_window, true);
}

static void deinit(void) {
  if (s_window) window_destroy(s_window);
}

int main(void) {
  init();
  if (s_window) app_event_loop();
  deinit();
}
