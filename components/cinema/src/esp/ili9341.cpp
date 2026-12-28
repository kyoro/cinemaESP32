// ILI9341 over SPI. The framebuffer is column-major, i.e. already in the panel's native scan order, and every
// transfer starts right after the panel's own scan (read back with "Get Scanline") so the two never cross: no tearing.
#include "display.h"
#include <string.h>
#include <stdio.h>
#include "driver/gpio.h"
#include "driver/ledc.h"
#include "driver/spi_master.h"
#include "esp_heap_caps.h"
#include "esp_timer.h"
#include "esp_rom_sys.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "freertos/task.h"
namespace cinema {
static Board B;
static spi_device_handle_t s_wr, s_rd;
static SemaphoreHandle_t s_go, s_idle;
static const uint16_t *s_src;
LcdStats g_lcd;
constexpr int CHUNK = 3840, NBUF = 3;
static uint8_t *s_buf[NBUF];
static spi_transaction_t s_tr[NBUF];
static inline void cs(int v) { gpio_set_level((gpio_num_t)B.cs, v); }
static inline void dc(int v) { gpio_set_level((gpio_num_t)B.dc, v); }
static void tx(spi_device_handle_t d, const uint8_t *p, int n) {
  spi_transaction_t t = {};
  t.length = n * 8;
  if (n <= 4) {
    t.flags = SPI_TRANS_USE_TXDATA;
    memcpy(t.tx_data, p, n);
  } else t.tx_buffer = p;
  ESP_ERROR_CHECK(spi_device_polling_transmit(d, &t));
}
static void cmd(uint8_t c, const uint8_t *d = nullptr, int n = 0, bool hold = false) {
  cs(0);
  dc(0);
  tx(s_wr, &c, 1);
  dc(1);
  while (n > 0) {
    int k = n > 4 ? 4 : n;
    tx(s_wr, d, k);
    d += k;
    n -= k;
  }
  if (!hold) cs(1);
}
static void rd(uint8_t c, uint8_t *out, int n) {
  cs(0);
  dc(0);
  tx(s_rd, &c, 1);
  dc(1);
  spi_transaction_t t = {};
  t.length = 0;
  t.rxlength = n * 8;
  if (n <= 4) {
    t.flags = SPI_TRANS_USE_RXDATA;
    ESP_ERROR_CHECK(spi_device_polling_transmit(s_rd, &t));
    memcpy(out, t.rx_data, n);
  } else {
    t.rx_buffer = out;
    ESP_ERROR_CHECK(spi_device_polling_transmit(s_rd, &t));
  }
  cs(1);
}
static int scanline() {
  uint8_t b[4];
  rd(0x45, b, 4);
  return ((b[0] & 3) << 8) | b[1];
}
static void window(int x0, int x1) {
  uint8_t a[4] = {0, 0, 0, 239}, b[4] = {(uint8_t)(x0 >> 8), (uint8_t)x0, (uint8_t)(x1 >> 8), (uint8_t)x1};
  cmd(0x2A, a, 4);
  cmd(0x2B, b, 4);
}

static void flush_task(void *) {
  for (;;) {
    xSemaphoreTake(s_go, portMAX_DELAY);
    int64_t t0 = esp_timer_get_time();
    spi_device_acquire_bus(s_rd, portMAX_DELAY);
    int prev = scanline(), l = prev; // wait for the scan to wrap to the top of the panel
    while (esp_timer_get_time() - t0 < 20000) {
      l = scanline();
      if (l < prev - 40 || (l >= 4 && l < 24)) break;
      prev = l;
      if (l < 250) vTaskDelay(1);
    }
    spi_device_release_bus(s_rd);
    g_lcd.line = l;
    int64_t t1 = esp_timer_get_time();
    g_lcd.sync_us = t1 - t0;
    spi_device_acquire_bus(s_wr, portMAX_DELAY);
    window(0, 319);
    cmd(0x2C, nullptr, 0, true);
    const uint8_t *p = (const uint8_t *)s_src;
    int left = 153600, q = 0, i = 0;
    while (left || q) {
      while (left && q < NBUF) {
        memcpy(s_buf[i], p, CHUNK);
        s_tr[i] = {};
        s_tr[i].length = CHUNK * 8;
        s_tr[i].tx_buffer = s_buf[i];
        ESP_ERROR_CHECK(spi_device_queue_trans(s_wr, &s_tr[i], portMAX_DELAY));
        p += CHUNK;
        left -= CHUNK;
        q++;
        i = (i + 1) % NBUF;
      }
      spi_transaction_t *r;
      ESP_ERROR_CHECK(spi_device_get_trans_result(s_wr, &r, portMAX_DELAY));
      q--;
    }
    cs(1);
    spi_device_release_bus(s_wr);
    g_lcd.flush_us = esp_timer_get_time() - t1;
    xSemaphoreGive(s_idle);
  }
}
void lcd_backlight(float v) {
  ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, (uint32_t)(v * 1023));
  ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
}
void lcd_present(const uint16_t *fb) {
  xSemaphoreTake(s_idle, portMAX_DELAY);
  s_src = fb;
  xSemaphoreGive(s_go);
}
void lcd_wait() {
  xSemaphoreTake(s_idle, portMAX_DELAY);
  xSemaphoreGive(s_idle);
}
void lcd_read(uint16_t x, uint16_t n, uint8_t *rgb) {
  xSemaphoreTake(s_idle, portMAX_DELAY);
  uint8_t *b = s_buf[0];
  for (; n; n--, x++, rgb += 720) {
    window(x, x);
    rd(0x2E, b, 724);
    memcpy(rgb, b + 1, 720);
  }
  xSemaphoreGive(s_idle);
} // s_buf is free while the flush task idles
static spi_device_interface_config_t s_cfg;
void lcd_clock(int mhz) {
  xSemaphoreTake(s_idle, portMAX_DELAY);
  spi_bus_remove_device(s_wr);
  s_cfg.clock_speed_hz = mhz * 1000000;
  ESP_ERROR_CHECK(spi_bus_add_device(SPI2_HOST, &s_cfg, &s_wr));
  int k = 0;
  spi_device_get_actual_freq(s_wr, &k);
  printf("lcd clock %d kHz\n", k);
  xSemaphoreGive(s_idle);
}
void lcd_init(const Board &board) {
  B = board;
  gpio_config_t g = {};
  g.pin_bit_mask = 1ull << B.cs | 1ull << B.dc;
  g.mode = GPIO_MODE_OUTPUT;
  gpio_config(&g);
  cs(1);
  ledc_timer_config_t lt = {};
  lt.speed_mode = LEDC_LOW_SPEED_MODE;
  lt.duty_resolution = LEDC_TIMER_10_BIT;
  lt.timer_num = LEDC_TIMER_0;
  lt.freq_hz = 20000;
  lt.clk_cfg = LEDC_AUTO_CLK;
  ledc_timer_config(&lt);
  ledc_channel_config_t lc = {};
  lc.gpio_num = B.backlight;
  lc.speed_mode = LEDC_LOW_SPEED_MODE;
  lc.channel = LEDC_CHANNEL_0;
  lc.timer_sel = LEDC_TIMER_0;
  ledc_channel_config(&lc);
  spi_bus_config_t b = {};
  b.mosi_io_num = B.mosi;
  b.miso_io_num = B.miso;
  b.sclk_io_num = B.sclk;
  b.quadwp_io_num = b.quadhd_io_num = -1;
  b.max_transfer_sz = 8192;
  ESP_ERROR_CHECK(spi_bus_initialize(SPI2_HOST, &b, SPI_DMA_CH_AUTO));
  spi_device_interface_config_t d = {};
  d.clock_speed_hz = B.lcdMHz * 1000000;
  d.spics_io_num = -1;
  d.queue_size = NBUF;
  d.flags = SPI_DEVICE_HALFDUPLEX;
  s_cfg = d;
  ESP_ERROR_CHECK(spi_bus_add_device(SPI2_HOST, &d, &s_wr));
  d.clock_speed_hz = 8000000;
  ESP_ERROR_CHECK(spi_bus_add_device(SPI2_HOST, &d, &s_rd));
  for (auto &p : s_buf) p = (uint8_t *)heap_caps_aligned_alloc(64, CHUNK, MALLOC_CAP_DMA | MALLOC_CAP_INTERNAL);
  cmd(0x01);
  vTaskDelay(pdMS_TO_TICKS(130));
  static const uint8_t I[] = {0xCF,
                              3,
                              0,
                              0xC1,
                              0x30,
                              0xED,
                              4,
                              0x64,
                              3,
                              0x12,
                              0x81,
                              0xE8,
                              3,
                              0x85,
                              0,
                              0x78,
                              0xCB,
                              5,
                              0x39,
                              0x2C,
                              0,
                              0x34,
                              2,
                              0xF7,
                              1,
                              0x20,
                              0xEA,
                              2,
                              0,
                              0,
                              0xC0,
                              1,
                              0x10,
                              0xC1,
                              1,
                              0,
                              0xC5,
                              2,
                              0x30,
                              0x30,
                              0xC7,
                              1,
                              0xB7,
                              0x3A,
                              1,
                              0x55,
                              0x36,
                              1,
                              0x08,
                              0xB1,
                              2,
                              0,
                              0x1F /* 61 Hz: a transfer takes just under two refreshes, so the scan never overtakes it */,
                              0xB6,
                              3,
                              0x08,
                              0x82,
                              0x27,
                              0xF2,
                              1,
                              0,
                              0x26,
                              1,
                              1,
                              0xE0,
                              15,
                              0x0F,
                              0x2A,
                              0x28,
                              0x08,
                              0x0E,
                              0x08,
                              0x54,
                              0xA9,
                              0x43,
                              0x0A,
                              0x0F,
                              0,
                              0,
                              0,
                              0,
                              0xE1,
                              15,
                              0,
                              0x15,
                              0x17,
                              7,
                              0x11,
                              6,
                              0x2B,
                              0x56,
                              0x3C,
                              5,
                              0x10,
                              0x0F,
                              0x3F,
                              0x3F,
                              0x0F,
                              0};
  for (const uint8_t *p = I; *p; p += 2 + p[1]) cmd(p[0], p + 2, p[1]);
  cmd(0x11);
  vTaskDelay(pdMS_TO_TICKS(130));
  cmd(0x21);
  cmd(0x29);
  s_go = xSemaphoreCreateBinary();
  s_idle = xSemaphoreCreateBinary();
  xSemaphoreGive(s_idle);
  xTaskCreatePinnedToCore(flush_task, "flush", 4096, nullptr, 20, nullptr, 0);
}
} // namespace cinema
