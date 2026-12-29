// Firmware runner: tasks, memory, the frame loop and the serial console that tools/cinema.py talks to.
#include "cinema/core.h"
#include "display.h"
#include "driver/usb_serial_jtag.h"
#include "driver/usb_serial_jtag_vfs.h"
#include "esp_heap_caps.h"
#include "esp_log.h"
#include "esp_partition.h"
#include "esp_random.h"
#include "esp_timer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include <atomic>
#include <stdio.h>
#include <stdlib.h>

namespace cinema {
static const char *TAG = "cinema";
static uint32_t s_short; // bytes of internal RAM that had to move to PSRAM: anything but 0 costs speed

void *plat_big(size_t n) {
  void *p = heap_caps_aligned_calloc(64, 1, n, MALLOC_CAP_SPIRAM);
  if (!p) {
    ESP_LOGE(TAG, "out of PSRAM (%u)", (unsigned)n);
    abort();
  }
  return p;
}
void *plat_fast(size_t n) {
  void *p = heap_caps_aligned_calloc(16, 1, n, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT);
  if (!p) {
    ESP_LOGE(TAG, "internal RAM short by %u, using PSRAM", (unsigned)n);
    s_short += n;
    p = plat_big(n);
  }
  return p;
}
uint32_t plat_us() { return (uint32_t)esp_timer_get_time(); }

static std::atomic<int> s_next;
static int s_n;
static void (*s_fn)(int, int);
static TaskHandle_t s_worker, s_main;
static void jobs(int core) {
  for (int j; (j = s_next.fetch_add(1)) < s_n;) s_fn(j, core);
}
static void worker(void *) {
  for (;;) {
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
    jobs(1);
    xTaskNotifyGive(s_main);
  }
}
void plat_parallel(int n, void (*fn)(int, int)) {
  s_n = n;
  s_fn = fn;
  s_next = 0;
  xTaskNotifyGive(s_worker);
  jobs(0);
  ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
}

// ---------------------------------------------------------------- console: one command per line
//   S  send the framebuffer      V  compare the panel's memory with the framebuffer      G<n>  go to show n
//   T x0 y0 x1 y1 seconds  scripted touch      C<n>  LCD clock in MHz      H<0|1>  stay with the show
struct Gesture {
  bool on;
  float x0, y0, x1, y1, t, dur;
};
static Gesture s_touch;
static void send(const void *p, size_t n) {
  const uint8_t *b = (const uint8_t *)p;
  int idle = 0;
  while (n) {
    const int k = usb_serial_jtag_write_bytes(b, n > 1024 ? 1024 : n, pdMS_TO_TICKS(200));
    if (k <= 0) {
      if (++idle > 15) return;
      continue;
    }
    idle = 0;
    b += k;
    n -= k;
  }
}
static void verify(const uint16_t *fb) {
  static uint8_t *b;
  if (!b) b = (uint8_t *)plat_big(8 * 720);
  int bad = 0;
  for (int x = 0; x < SW; x += 8) {
    lcd_read(x, 8, b);
    for (int i = 0; i < 8 * SH; i++) {
      const uint16_t c = (b[3 * i] >> 3) << 11 | (b[3 * i + 1] >> 2) << 5 | b[3 * i + 2] >> 3;
      bad += (uint16_t)(c >> 8 | c << 8) != fb[x * SH + i];
    }
  }
  printf("@{\"type\":\"verify\",\"pixels\":%d,\"wrong\":%d}\n", SW * SH, bad);
  fflush(stdout);
}
static void console(const uint16_t *fb, int shows) {
  uint8_t c;
  static char line[64];
  static int n;
  while (usb_serial_jtag_read_bytes(&c, 1, 0) == 1) {
    if (c != '\n') {
      if (n < 63) line[n++] = c;
      continue;
    }
    line[n] = 0;
    n = 0;
    Gesture g = {};
    switch (line[0]) {
    case 'S':
      lcd_wait();
      send("\nFRAME1\n", 8);
      send(fb, SW * SH * 2);
      break;
    case 'V': verify(fb); break;
    case 'G': engine_goto((unsigned)atoi(line + 1) % shows); break;
    case 'H': engine_hold(line[1] == '1'); break;
    case 'C': lcd_clock(atoi(line + 1)); break;
    case 'T':
      if (sscanf(line + 1, "%f %f %f %f %f", &g.x0, &g.y0, &g.x1, &g.y1, &g.dur) == 5) {
        g.on = true;
        s_touch = g;
      }
      break;
    }
  }
}
static void scripted(Input &in, float dt) {
  Gesture &g = s_touch;
  if (!g.on) return;
  const float k = g.t / g.dur;
  if (k > 1) {
    g.on = false;
    return;
  }
  in = {true, mixf(g.x0, g.x1, k), mixf(g.y0, g.y1, k)};
  g.t += dt;
}
static void report(int show, int frames, uint32_t us, uint32_t render, uint32_t worst) { // stages: Mcycles per frame, both cores summed
  static const char *N[NPROF - 1] = {"terrain", "sky", "mirror", "water", "msaa", "splats", "resolve", "tris", "g_scene", "g_plants", "g_meshes"};
  const Stats &s = g_stats;
  printf("@{\"type\":\"perf\",\"show\":%d,\"fps\":%.1f,\"render_ms\":%.1f,\"worst_ms\":%.1f,\"geom_ms\":%.1f,\"strips_ms\":%.1f,\"flush_ms\":%.1f,"
         "\"splats\":%d,\"tris\":%d,\"heap\":%u,\"moved\":%u,\"mcyc\":{",
         show, frames * 1e6f / us, render / 1000.f / frames, worst / 1000.f, s.us_geom / 1000.f, s.us_strips / 1000.f, g_lcd.flush_us / 1000.f,
         s.splats, s.tris, (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)s_short);
  for (int k = 0; k < NPROF - 1; k++) printf("%s\"%s\":%.2f", k ? "," : "", N[k], (g_prof[0][k] + g_prof[1][k]) / 1e6f / frames);
  printf("}}\n");
  fflush(stdout);
  memset(g_prof, 0, sizeof g_prof);
}

void run(const Board &board, ShowList shows) {
  s_main = xTaskGetCurrentTaskHandle();
  vTaskPrioritySet(nullptr, 10);
  xTaskCreatePinnedToCore(worker, "render1", 8192, nullptr, 10, &s_worker, 1);
  usb_serial_jtag_driver_config_t uc = {.tx_buffer_size = 4096, .rx_buffer_size = 256};
  usb_serial_jtag_driver_install(&uc);
  usb_serial_jtag_vfs_use_driver();
  const esp_partition_t *pt = esp_partition_find_first(ESP_PARTITION_TYPE_DATA, (esp_partition_subtype_t)0x40, "assets");
  if (!pt) {
    ESP_LOGE(TAG, "no partition called assets");
    return;
  }
  const void *as;
  esp_partition_mmap_handle_t h;
  ESP_ERROR_CHECK(esp_partition_mmap(pt, 0, pt->size, ESP_PARTITION_MMAP_DATA, &as, &h));
  lcd_init(board);
  g_rng.s = esp_random() | 1;
  engine_interlace(true);
  if (!engine_init((const uint8_t *)as, shows)) {
    ESP_LOGE(TAG, "the assets do not match this firmware: run 'cinema.py bake' and 'cinema.py flash'");
    return;
  }
  uint16_t *fb[2];
  for (auto &f : fb) f = (uint16_t *)plat_big(SW * SH * 2);
  const bool tp = touch_init(board);
  printf("@{\"type\":\"boot\",\"touch\":%d,\"internal_free\":%u,\"psram_free\":%u,\"moved\":%u}\n", tp,
         (unsigned)heap_caps_get_free_size(MALLOC_CAP_INTERNAL), (unsigned)heap_caps_get_free_size(MALLOC_CAP_SPIRAM), (unsigned)s_short);
  int cur = 0, frames = 0, show = g_stats.show;
  float light = 0, dt = 1 / 30.f;
  uint32_t worst = 0, sum = 0;
  int64_t last = esp_timer_get_time(), since = last;
  for (;;) {
    Input in{};
    if (tp) in.down = touch_read(in.x, in.y);
    scripted(in, dt);
    const int64_t t0 = esp_timer_get_time();
    engine_frame(dt, fb[cur], fb[cur ^ 1], in);
    const uint32_t us = esp_timer_get_time() - t0;
    sum += us;
    if (us > worst) worst = us;
    lcd_present(fb[cur]);
    console(fb[cur], engine_shows().n);
    cur ^= 1;
    if (light < 1) lcd_backlight(light = fminf(1, light + .04f));
    const int64_t now = esp_timer_get_time();
    dt = mixf(dt, clampf((now - last) * 1e-6f, .01f, .1f), .15f);
    last = now;
    frames++;                                            // smoothed: a hiccup must not jerk the camera
    if (now - since > 4000000 || g_stats.show != show) { // never mix two shows in one line
      if (frames > 8) report(show, frames, now - since, sum, worst);
      since = now;
      frames = 0;
      worst = sum = 0;
      show = g_stats.show;
    }
  }
}
} // namespace cinema
