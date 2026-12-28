#include "display.h"
#include "driver/gpio.h"
#include "driver/i2c_master.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
namespace cinema {
static i2c_master_dev_handle_t s_dev;
static volatile bool s_down;
static volatile float s_x, s_y;
static void task(void *) { // polled on its own so I2C never stalls a frame
  for (;;) {
    uint8_t r = 0x02, b[5];
    if (i2c_master_transmit_receive(s_dev, &r, 1, b, 5, 20) == ESP_OK) {
      int n = b[0] & 15;
      if (n >= 1 && n <= 2) {
        int px = (b[1] & 15) << 8 | b[2], py = (b[3] & 15) << 8 | b[4];
        s_x = py;
        s_y = 239 - px;
        s_down = true;
      } else s_down = false;
    }
    vTaskDelay(pdMS_TO_TICKS(12));
  }
}
bool touch_init(const Board &b0) {
  if (b0.touchSda < 0) return false;
  gpio_config_t g = {};
  g.pin_bit_mask = 1ull << b0.touchRst;
  g.mode = GPIO_MODE_OUTPUT;
  gpio_config(&g);
  gpio_set_level((gpio_num_t)b0.touchRst, 0);
  vTaskDelay(pdMS_TO_TICKS(10));
  gpio_set_level((gpio_num_t)b0.touchRst, 1);
  vTaskDelay(pdMS_TO_TICKS(300));
  i2c_master_bus_config_t c = {};
  c.i2c_port = I2C_NUM_0;
  c.sda_io_num = (gpio_num_t)b0.touchSda;
  c.scl_io_num = (gpio_num_t)b0.touchScl;
  c.clk_source = I2C_CLK_SRC_DEFAULT;
  c.glitch_ignore_cnt = 7;
  c.flags.enable_internal_pullup = true;
  i2c_master_bus_handle_t b;
  if (i2c_new_master_bus(&c, &b) != ESP_OK) return false;
  i2c_device_config_t d = {};
  d.dev_addr_length = I2C_ADDR_BIT_LEN_7;
  d.device_address = 0x38;
  d.scl_speed_hz = 400000;
  if (i2c_master_bus_add_device(b, &d, &s_dev) != ESP_OK) return false;
  uint8_t r = 0xA3, id = 0;
  esp_err_t e = i2c_master_transmit_receive(s_dev, &r, 1, &id, 1, 50);
  ESP_LOGI("touch", "FT6336U chip id 0x%02x (%s)", id, esp_err_to_name(e));
  if (e != ESP_OK) return false;
  xTaskCreatePinnedToCore(task, "touch", 3072, nullptr, 5, nullptr, 0);
  return true;
}
bool touch_read(float &x, float &y) {
  x = s_x;
  y = s_y;
  return s_down;
}
} // namespace cinema
