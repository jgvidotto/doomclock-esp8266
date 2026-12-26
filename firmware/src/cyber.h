// Cyberpunk clock face: a procedural neon city drawn line by line (no frame buffer). Portable C++: also built on
// the PC by tools/cyber_preview.cpp.
#pragma once
#include <stdint.h>
struct CyberInfo {
  bool have_time, have_weather;
  int hour, minute, dow, day, month;      // dow: 0 = Thursday (1/1/1970)
  uint32_t ms_of_minute;
  int temp, code;                         // whole degrees C, WMO weather code
  const char *sky;                        // weather in words
};
bool cyber_begin(uint32_t seed);          // allocates ~17 KB
void cyber_frame(const CyberInfo &info, uint32_t ms);
// RGB565 in SPI byte order. Lines go from top to bottom; x0 and n are multiples of 4.
void cyber_compose(int y);                                  // prepares a line...
void cyber_pixels(int x0, int n, uint16_t *out);            // ...and hands out pieces of it
void cyber_line(int y, uint16_t *out);                      // the whole line, 240 pixels
// With FACE_SHOW two more scenes exist (scenes.h). Call show_start after cyber_begin, and each frame: show_scene,
// cyber_frame, show_update. Scenes: 0 = cyberpunk, 1 = convoy, 2 = ranger.
bool show_start();
void show_scene(int scene, uint32_t ms);
void show_update(uint32_t ms);
