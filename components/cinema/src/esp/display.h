#pragma once
#include "cinema/board.h"

namespace cinema {
void lcd_init(const Board &board);
void lcd_backlight(float v);
void lcd_present(const uint16_t *fb); // asynchronous, tear-free; blocks only while the previous frame is in flight
void lcd_wait();
void lcd_read(uint16_t x, uint16_t n, uint8_t *rgb); // read panel memory back (n landscape columns), for verification
void lcd_clock(int mhz);
struct LcdStats {
  uint32_t flush_us, sync_us, line;
};
extern LcdStats g_lcd;
bool touch_init(const Board &board);
bool touch_read(float &x, float &y);
} // namespace cinema
