// Time, date and weather in the black bands of the screen (y 0-23 and 216-239), around Doom.
//
// Wi-Fi doesn't fit in RAM together with Doom, so the clock alternates between two modes:
//  - internet mode (at power-on, and every 30 min): joins the saved network, gets the time from
//    the Date header and the weather measured at the nearest airport (METAR, through the Iowa Environmental
//    Mesonet; Open-Meteo's forecast model is the fallback and gives the day's high and low), stores it all
//    in RTC memory (survives a reset) and reboots;
//  - Doom mode: no Wi-Fi, keeps time with the internal clock starting from what was left in RTC.
// While the PC controller is in use, the 30 min refresh waits until the game is idle.
// Internet mode is also when the Wi-Fi updater (ota.cpp) looks for tools/ota.py on the network.
//
// With -DCLOCK_FACE ([env:face] in platformio.ini) Doom never starts: the screen shows only time, temperature and
// weather, in Doom's own fonts on black. Wi-Fi stays on, so the updater is reachable at any moment.
#include <Arduino.h>
#include <ESP8266WiFi.h>
extern "C" {
#include <user_interface.h>
void glue_lcd_window(int x0, int y0, int x1, int y1);
void glue_lcd_write(const uint8_t *buf, int n);
void glue_lcd_push(const uint32_t *w, int bytes);
void glue_lcd_sync(void);
void glue_lcd_rect(int x0, int y0, int x1, int y1, uint16_t c);
}
#include "font10x18.h"
#include "metar.h"
#ifdef FACE_CYBER
#include "cyber.h"
#elif defined(CLOCK_FACE)
#include "face_font.h"
#endif

#define TZ_OFFSET   (-3 * 3600)          // Londrina: UTC-3, no DST
#define LAT "-23.30"
#define LON "-51.17"
#define METAR_STATION "SBLO"             // nearest airport (ICAO code); "" = use only Open-Meteo
#define METAR_NETWORK "BR__ASOS"         // its network at mesonet.agron.iastate.edu
#define METAR_MAX_AGE 100                // minutes; airports report every hour, and at once when the weather turns
#define REFRESH_MS  (30UL * 60 * 1000)   // refresh weather every 30 min
#define CTRL_IDLE_S 120                  // only reboot if the controller has been idle for 2 min

struct RtcInfo {
  uint32_t magic, want_doom, have_time, have_weather;
  uint32_t epoch;                        // local time (seconds since 1970) when it was saved
  int32_t temp10, tmin10, tmax10, code;
  uint32_t fatal;                        // engine crashes in a row without going through internet mode
  uint32_t crc;
};
static RtcInfo rtc;
static const uint32_t RTC_MAGIC = 0xD0D0C10Cu, RTC_SLOT = 64;   // block 64 = byte 256 of user memory
static uint32_t boot_epoch = 0, boot_ms = 0;

static uint32_t rtc_crc(const RtcInfo &r) {
  const uint32_t *w = (const uint32_t *)&r; uint32_t c = 0x1234567u;
  for (unsigned i = 0; i < sizeof(r) / 4 - 1; i++) c = (c ^ w[i]) * 16777619u;
  return c;
}
static void rtc_save() { rtc.magic = RTC_MAGIC; rtc.crc = rtc_crc(rtc); ESP.rtcUserMemoryWrite(RTC_SLOT, (uint32_t *)&rtc, sizeof rtc); }
static bool rtc_load() {
  ESP.rtcUserMemoryRead(RTC_SLOT, (uint32_t *)&rtc, sizeof rtc);
  return rtc.magic == RTC_MAGIC && rtc.crc == rtc_crc(rtc);
}
static uint32_t now_epoch() { return boot_epoch + (millis() - boot_ms) / 1000; }

// ---------- on-screen text ----------
extern "C" uint16_t glue_font_row(int ch, int row) {
  if (ch < 32 || ch > 127) ch = '?';
  return pgm_read_word(&font10x18[(ch - 32) * FONT_H + row]);
}
static uint16_t swap565(uint16_t c) { return (c >> 8) | (c << 8); }
#define RGB(r, g, b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))

// draws text (black background) with its top-left corner at x,y
static void draw_text(int x, int y, const char *s, uint16_t color) {
  int n = strlen(s); if (n == 0) return;
  if (x + n * FONT_W > 240) n = (240 - x) / FONT_W;
  uint16_t fg = swap565(color);
  uint16_t buf[2 * FONT_W];                // 2 characters per transfer
  glue_lcd_window(x, y, x + n * FONT_W - 1, y + FONT_H - 1);
  for (int row = 0; row < FONT_H; row++) {
    for (int i = 0; i < n; i += 2) {
      int k = 0;
      for (int j = i; j < i + 2 && j < n; j++) {
        int ch = (uint8_t)s[j]; if (ch < 32 || ch > 127) ch = '?';
        uint16_t bits = pgm_read_word(&font10x18[(ch - 32) * FONT_H + row]);
        for (int b = 0; b < FONT_W; b++) buf[k++] = (bits >> b & 1) ? fg : 0;
      }
      glue_lcd_write((const uint8_t *)buf, k * 2);
    }
  }
}
static void draw_text_right(int xr, int y, const char *s, uint16_t c) { draw_text(xr - strlen(s) * FONT_W, y, s, c); }
static void draw_center(int y, const char *s, uint16_t c) { draw_text((240 - (int)strlen(s) * FONT_W) / 2, y, s, c); }

// two centered lines in the middle of the screen (strings in flash), used by the updater
extern "C" void info_message_P(PGM_P line1, PGM_P line2) {
  char a[24], b[24];
  strncpy_P(a, line1, sizeof a - 1); a[sizeof a - 1] = 0; strncpy_P(b, line2, sizeof b - 1); b[sizeof b - 1] = 0;
  #ifdef CLOCK_FACE
  glue_lcd_rect(0, 0, 239, 239, 0);
#else
  glue_lcd_rect(0, 90, 239, 165, 0);
#endif
  draw_center(96, a, RGB(255, 255, 255)); draw_center(120, b, RGB(200, 200, 200));
}
extern "C" void info_progress(int percent) {
  char t[8]; sprintf(t, "%d%%", percent);
  glue_lcd_rect(0, 144, 239, 165, 0); draw_center(146, t, RGB(255, 190, 60));
}

static const char *weather_text(int c) {
  if (c == 0) return "Clear sky";
  if (c == 1) return "Mainly clear";
#ifdef CLOCK_FACE
  if (c == 2) return "Partly cloudy";
#else
  if (c == 2) return "Ptly cloudy";
#endif
  if (c == 3) return "Cloudy";
  if (c == 45 || c == 48) return "Fog";
  if (c >= 51 && c <= 57) return "Drizzle";
  if (c >= 61 && c <= 67) return "Rain";
  if (c >= 71 && c <= 77) return "Snow";
  if (c >= 80 && c <= 82) return "Showers";
  if (c >= 85 && c <= 86) return "Snow";
  if (c >= 95) return "Thunderstorm";
  return "";
}
static void fmt_temp(char *o, int t10) {      // round to whole degrees
  int t = t10 >= 0 ? (t10 + 5) / 10 : -((-t10 + 5) / 10);
  sprintf(o, "%d", t);
}

extern "C" bool ota_boot_check();
extern "C" void ota_listen(uint32_t window_ms, bool busy);

static bool hidden = false;
static int shown_min = -1;

static void draw_bands() {
  glue_lcd_rect(0, 0, 239, 23, 0); glue_lcd_rect(0, 216, 239, 239, 0);
  if (hidden) return;
  char a[32], b[32];
  if (rtc.have_time) {
    uint32_t e = now_epoch(); uint32_t days = e / 86400, sod = e % 86400;
    sprintf(a, "%02u:%02u", (unsigned)(sod / 3600), (unsigned)(sod / 60 % 60));
    // day/month from days since 1970 (civil_from_days algorithm)
    int32_t z = days + 719468, era = z / 146097; uint32_t doe = z - era * 146097;
    uint32_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365, doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    uint32_t mp = (5 * doy + 2) / 153, d = doy - (153 * mp + 2) / 5 + 1, m = mp < 10 ? mp + 3 : mp - 9;
    static const char *const dow[] = { "THU", "FRI", "SAT", "SUN", "MON", "TUE", "WED" };   // 1/1/1970 was a Thursday
    sprintf(b, "%s %02u/%02u", dow[days % 7], (unsigned)d, (unsigned)m);
  } else { strcpy(a, "--:--"); strcpy(b, "no time"); }
  draw_text(5, 3, a, RGB(255, 255, 255));
  draw_text_right(235, 3, b, RGB(200, 200, 200));
  if (rtc.have_weather) {
    char t[8], lo[8], hi[8];
    fmt_temp(t, rtc.temp10); strcat(t, "\x7f"); fmt_temp(lo, rtc.tmin10); fmt_temp(hi, rtc.tmax10);
    draw_text(5, 219, t, RGB(255, 190, 60));
    draw_text(5 + (strlen(t) + 1) * FONT_W, 219, weather_text(rtc.code), RGB(200, 200, 200));
    sprintf(b, "%s/%s", lo, hi);
    draw_text_right(235, 219, b, RGB(140, 170, 255));
  } else draw_center(219, "no weather", RGB(140, 140, 140));
}

// called by the engine at the end of each frame. ctrl_age_s: seconds since the last controller packet (-1 = never)
extern "C" void info_tick(int hide, int ctrl_age_s) {
  bool h = hide != 0;
  int minute = rtc.have_time ? (int)(now_epoch() / 60) : 0;
  if (h != hidden || minute != shown_min) { hidden = h; shown_min = minute; draw_bands(); }
  static uint32_t last_save = 0;
  if (rtc.have_time && millis() - last_save > 60000) { last_save = millis(); rtc.epoch = now_epoch(); rtc_save(); }
  bool idle = ctrl_age_s < 0 || ctrl_age_s > CTRL_IDLE_S;
  if (millis() - boot_ms > REFRESH_MS && idle) {
    rtc.epoch = now_epoch(); rtc.want_doom = 0; rtc_save();
    Serial.printf("\n[info] rebooting to refresh time and weather\n");
    ESP.restart();
  }
}

// fatal engine error: reboot straight into Doom (skipping internet mode), keeping the time
// (after 3 crashes in a row it goes through internet mode, so the Wi-Fi updater still gets a chance)
extern "C" void glue_restart_to_doom(void) {
  if (rtc.have_time) rtc.epoch = now_epoch() + 1;
  rtc.fatal++;
  rtc.want_doom = rtc.fatal < 3; rtc_save();
  ESP.restart();
}

// ---------- internet mode ----------
static long parse_num10(const char *p) {     // "24.4" -> 244 ; "-1.5" -> -15
  bool neg = *p == '-'; if (neg) p++;
  long v = 0; while (*p >= '0' && *p <= '9') v = v * 10 + (*p++ - '0');
  v *= 10; if (*p == '.' && p[1] >= '0' && p[1] <= '9') v += p[1] - '0';
  return neg ? -v : v;
}
static bool parse_date(const char *p, uint32_t *out) {   // "Mon, 14 Dec 2026 18:17:11 GMT"
  static const char mon[] = "JanFebMarAprMayJunJulAugSepOctNovDec";
  int d, y, hh, mm, ss; char ms[4];
  if (sscanf(p, "%*3s, %d %3s %d %d:%d:%d", &d, ms, &y, &hh, &mm, &ss) != 6) return false;
  const char *f = strstr(mon, ms); if (!f) return false;
  int m = (f - mon) / 3 + 1;
  y -= m <= 2; int era = y / 400, yoe = y - era * 400, doy = (153 * (m + (m > 2 ? -3 : 9)) + 2) / 5 + d - 1;
  int doe = yoe * 365 + yoe / 4 - yoe / 100 + doy;
  long days = era * 146097L + doe - 719468;
  *out = days * 86400UL + hh * 3600UL + mm * 60UL + ss;
  return true;
}

static void (*idle)() = nullptr;             // called while waiting for the server (keeps the animation going)

// Asks a server for a page over plain HTTP; the answer (headers included) must be freed. The Date header sets the clock.
static char *http_get(const char *host, const __FlashStringHelper *path, bool *got_time) {
  WiFiClient c;
  if (!c.connect(host, 80)) { Serial.printf("[info] could not connect to %s\n", host); return nullptr; }
  c.print(F("GET ")); c.print(path); c.print(F(" HTTP/1.0\r\nHost: ")); c.print(host); c.print(F("\r\nConnection: close\r\n\r\n"));
  const int MAX = 2560; char *buf = (char *)malloc(MAX + 1); if (!buf) return nullptr;
  int n = 0; uint32_t t0 = millis();
  while ((c.connected() || c.available()) && millis() - t0 < 8000 && n < MAX) {
    int k = c.read((uint8_t *)buf + n, MAX - n); if (k > 0) n += k; else if (idle) idle(); else delay(10);
  }
  buf[n] = 0; c.stop();
  uint32_t utc; const char *p = strstr(buf, "Date: ");
  if (p && parse_date(p + 6, &utc)) { rtc.epoch = utc + TZ_OFFSET + 1; rtc.have_time = 1; *got_time = true; }   // +1 s: reboot time
  Serial.printf("[info] %s: %d bytes\n", host, n);
  return buf;
}
static int utc_day_of_month(uint32_t utc) {          // civil_from_days
  uint32_t z = utc / 86400 + 719468, doe = z % 146097, yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365;
  uint32_t doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
  return doy - (153 * mp + 2) / 5 + 1;
}
static char weather_from = '-';                      // shown by the status command: M = measured (METAR), F = forecast model

static bool fetch_weather() {
  bool ok = false, model = false;
  char *buf = http_get("api.open-meteo.com", F("/v1/forecast?latitude=" LAT "&longitude=" LON
            "&current=temperature_2m,weather_code&daily=temperature_2m_max,temperature_2m_min"
            "&timezone=America%2FSao_Paulo&forecast_days=1"), &ok);
  const char *cur = buf ? strstr(buf, "\"current\":{") : nullptr;
  if (cur) {
    const char *t = strstr(cur, "\"temperature_2m\":"), *w = strstr(cur, "\"weather_code\":");
    const char *hi = strstr(buf, "\"temperature_2m_max\":["), *lo = strstr(buf, "\"temperature_2m_min\":[");
    if (t && w && hi && lo) {
      rtc.temp10 = parse_num10(t + 17); rtc.code = atoi(w + 15);
      rtc.tmax10 = parse_num10(hi + 22); rtc.tmin10 = parse_num10(lo + 22);
      rtc.have_weather = 1; model = true; weather_from = 'F';
    }
  }
  free(buf);
  // the model often invents rain (or misses it), so what the airport really sees wins
  if (METAR_STATION[0] && (buf = http_get("mesonet.agron.iastate.edu", F("/json/current.py?station=" METAR_STATION "&network=" METAR_NETWORK), &ok))) {
    const char *raw = strstr(buf, "\"raw\": \""); Metar m;
    if (raw && rtc.have_time && metar_parse(raw + 8, &m)) {
      uint32_t utc = rtc.epoch - TZ_OFFSET; int age = metar_age(&m, utc_day_of_month(utc), utc / 60 % 1440);
      if (age >= 0 && age <= METAR_MAX_AGE && m.has_temp && m.has_code) {
        rtc.temp10 = m.temp * 10; rtc.code = m.code; weather_from = 'M';
        if (!model && !rtc.have_weather) rtc.tmax10 = rtc.tmin10 = rtc.temp10;
        if (rtc.temp10 > rtc.tmax10) rtc.tmax10 = rtc.temp10;
        if (rtc.temp10 < rtc.tmin10) rtc.tmin10 = rtc.temp10;
        rtc.have_weather = 1;
      }
      Serial.printf("[info] airport report: %d min old, code %d, %d C\n", age, m.code, m.temp);
    }
    free(buf);
  }
  return ok;
}

// Picks the mode at boot. Returns whether to run Doom; in internet mode it doesn't return (reboots).

#ifdef CLOCK_FACE
#define FACE_REFRESH (15UL * 60 * 1000)              // no reboot needed here, so refresh more often than Doom mode
#define FACE_STALE   (3UL * 3600 * 1000)             // don't show weather older than this
extern "C" void ota_poll(void (*status)(char *, int), void (*line)(int, uint16_t *));
static uint32_t last_try, last_ok;
static int stat_fps10, stat_max_ms;

static void face_begin() {
  last_try = millis(); last_ok = rtc.have_time ? millis() : 0;
  boot_epoch = rtc.epoch; boot_ms = millis();
  glue_lcd_rect(0, 0, 239, 239, 0);
  Serial.printf_P(PSTR("[face] start, built " __DATE__ " " __TIME__ ", free heap %u\n"), ESP.getFreeHeap());
}
static bool face_weather_ok() { return rtc.have_weather && last_ok && millis() - last_ok < FACE_STALE; }
#ifdef FACE_SHOW
static int stat_scene = 0, stat_last = -1, stat_by[3], stat_worst[3];
#endif
static void face_status(char *o, int n) {
#ifdef FACE_SHOW
  snprintf_P(o, n, PSTR("scene=%d fps*10=%d/%d/%d ms=%d/%d/%d heap=%u block=%u up=%lus reset=%d wx=%c%d,%d"), stat_scene, stat_by[0], stat_by[1], stat_by[2], stat_worst[0], stat_worst[1], stat_worst[2],
             ESP.getFreeHeap(), ESP.getMaxFreeBlockSize(), millis() / 1000, (int)ESP.getResetInfoPtr()->reason, weather_from, (int)rtc.code, (int)rtc.temp10); return;
#endif
  uint32_t e = now_epoch() % 86400;
  snprintf_P(o, n, PSTR("fps=%d.%d max_ms=%d heap=%u block=%u up=%lus time=%02u:%02u:%02u reset=%d built " __DATE__ " " __TIME__), stat_fps10 / 10, stat_fps10 % 10,
             stat_max_ms, ESP.getFreeHeap(), ESP.getMaxFreeBlockSize(), millis() / 1000, (unsigned)(e / 3600), (unsigned)(e / 60 % 60), (unsigned)(e % 60), (int)ESP.getResetInfoPtr()->reason);
}
// updater, and time + weather every 15 min (once a minute until it works). The SDK reconnects Wi-Fi by itself
static void face_net(void (*line)(int, uint16_t *)) {
  if (WiFi.status() != WL_CONNECTED) return;
  ota_poll(face_status, line);
  bool due = !last_ok || millis() - last_ok > FACE_REFRESH;
  if (due && millis() - last_try > 60000) {
    last_try = millis();
    if (fetch_weather()) { boot_epoch = rtc.epoch - 1; boot_ms = last_ok = millis(); }   // -1: no reboot here
  }
}
#endif

#ifdef FACE_CYBER
extern "C" { extern int face_demo[6]; extern uint32_t face_demo_until; }                         // see ota_poll
static void cyber_draw() {                           // one frame
  static uint32_t t_stat = 0, n = 0, worst = 0;
  uint32_t t0 = millis(), ms = t0 - boot_ms, e = boot_epoch + ms / 1000, days = e / 86400;
  int32_t z = days + 719468, era = z / 146097; uint32_t doe = z - era * 146097;          // civil_from_days
  uint32_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365, doy = doe - (365 * yoe + yoe / 4 - yoe / 100), mp = (5 * doy + 2) / 153;
  int t10 = rtc.temp10;
  CyberInfo in = { rtc.have_time != 0, face_weather_ok(), (int)(e / 3600 % 24), (int)(e / 60 % 60), (int)(days % 7),
                   (int)(doy - (153 * mp + 2) / 5 + 1), (int)(mp < 10 ? mp + 3 : mp - 9), e % 60 * 1000 + ms % 1000,
                   t10 >= 0 ? (t10 + 5) / 10 : -((-t10 + 5) / 10), (int)rtc.code, weather_text(rtc.code) };
  if (face_demo_until && (int32_t)(t0 - face_demo_until) > 0) face_demo_until = 0;
  const bool demo = face_demo_until != 0;            // made-up weather and hour, asked by tools/weatherdemo.py
  if (demo) { in.have_time = in.have_weather = true; in.hour = face_demo[0]; in.minute = face_demo[1]; in.code = face_demo[2]; in.temp = face_demo[3]; in.sky = weather_text(in.code); }
#ifdef FACE_SHOW
  static int scene = 0; static uint32_t since = 0;   // the scenes take turns, 10 s each
  if (!since) since = t0;
  if (t0 - since >= 10000) { since += 10000; if (t0 - since >= 10000) since = t0; scene = (scene + 1) % 3; }
  if (demo) { if (scene != face_demo[4]) { scene = face_demo[4]; since = t0; } else if (t0 - since > 5000) since = t0 - 5000; }
  int open = (t0 - since) / 25;                      // blinds: each strip of 16 lines opens in 400 ms
  show_scene(scene, t0); cyber_frame(in, t0); show_update(t0);
  stat_scene = scene; if (scene != stat_last) { stat_last = scene; t_stat = millis(); n = worst = 0; }
#else
  cyber_frame(in, t0);
#endif
  glue_lcd_window(0, 0, 239, 239);
  uint32_t px[16];                                   // 32 pixels = one SPI FIFO
  for (int y = 0; y < 240; y++) {
    cyber_compose(y);
    for (int x = 0; x < 240; x += 32) { int k = x + 32 > 240 ? 240 - x : 32; cyber_pixels(x, k, (uint16_t *)px);
#ifdef FACE_SHOW
      if ((y & 15) >= open) memset(px, 0, sizeof px);
#endif
      glue_lcd_push(px, k * 2); }
    if ((y & 63) == 63) yield();
  }
  glue_lcd_sync();
  uint32_t dt = millis() - t0; if (dt > worst) worst = dt;
  n++;
#ifdef FACE_SHOW
  if (millis() - t_stat > 4000) { stat_by[scene] = n * 10000 / (millis() - t_stat); stat_worst[scene] = worst; }
#endif
  if (millis() - t_stat > 5000) { stat_fps10 = n * 10000 / (millis() - t_stat); stat_max_ms = worst; n = worst = 0; t_stat = millis(); }
}
static void face_loop() {                            // never returns
  face_begin();
#ifdef FACE_SHOW
  bool ready = cyber_begin(ESP.random()) && show_start();
#else
  bool ready = cyber_begin(ESP.random());
#endif
  if (!ready) { draw_center(108, "out of memory", RGB(255, 120, 120)); for (;;) { ota_listen(200, false); delay(1); } }
  idle = cyber_draw;
  for (;;) { cyber_draw(); face_net(cyber_line); delay(1); }
}
#elif defined(CLOCK_FACE)
// ---------- clock face: HH:MM in status bar digits at 4x (4 cells of 56 px + 16 px for the colon = 240),
// temperature in the same digits at 2x, weather in the message letters at 2x ----------
#define FACE_CELL    56
#define FACE_COLON   16
#define FACE_TIME_Y  44
#define FACE_TEMP_Y  136
#define FACE_TEXT_Y  188
#define FACE_RED     RGB(191, 0, 0)

// draws glyph g (0-9, 10 = minus, 11.. = A-Z) at 2x or 4x, centered in a black cell; cell 0 = as wide as the glyph
static int face_glyph_at(int x, int y, int g, int scale, int cell) {
  const face_glyph_t &f = face_glyph[g];
  int w = f.w * scale, stride = ((f.w + 1) & ~1) * 2; if (!cell) cell = w;
  int left = (cell - w) / 2; uint32_t src[8]; uint16_t line[FACE_CELL];
  glue_lcd_window(x, y, x + cell - 1, y + f.h * scale - 1);
  memset(line, 0, sizeof line);
  for (int row = 0; row < f.h; row++) {
    ESP.flashRead(f.addr + row * stride, src, stride);
    const uint16_t *px = (const uint16_t *)src;      // already in SPI byte order
    for (int i = 0; i < w; i++) line[left + i] = px[i / scale];
    for (int k = 0; k < scale; k++) glue_lcd_write((const uint8_t *)line, cell * 2);
  }
  return cell;
}

static void face_weather(bool show) {
  glue_lcd_rect(0, FACE_TEMP_Y, 239, 239, 0);
  if (!show) return;
  char t[8]; fmt_temp(t, rtc.temp10);
  int w = 12; for (char *p = t; *p; p++) w += face_glyph[*p == '-' ? 10 : *p - '0'].w * 2 + 2;
  int x = (240 - w) / 2;
  for (char *p = t; *p; p++) { int g = *p == '-' ? 10 : *p - '0'; x += face_glyph_at(x, FACE_TEMP_Y + 16 - face_glyph[g].h, g, 2, 0) + 2; }
  glue_lcd_rect(x + 2, FACE_TEMP_Y, x + 11, FACE_TEMP_Y + 9, FACE_RED); glue_lcd_rect(x + 5, FACE_TEMP_Y + 3, x + 8, FACE_TEMP_Y + 6, 0);   // degree sign
  const char *s = weather_text(rtc.code);
  w = 0; for (const char *p = s; *p; p++) w += *p == ' ' ? 10 : face_glyph[11 + (*p & 31) - 1].w * 2;
  x = (240 - w) / 2;
  for (const char *p = s; *p; p++) x += *p == ' ' ? 10 : face_glyph_at(x, FACE_TEXT_Y, 11 + (*p & 31) - 1, 2, 0);
}

static void face_loop() {                            // never returns
  int shown[4] = { -1, -1, -1, -1 }, colon = -1, shown_weather = -1;
  face_begin();
  for (;;) {
    uint32_t e = now_epoch(), mins = e % 86400 / 60;
    int d[4] = { (int)(mins / 600), (int)(mins / 60 % 10), (int)(mins % 60 / 10), (int)(mins % 10) };
    for (int i = 0; i < 4; i++) {
      if (!rtc.have_time) d[i] = 10;
      if (d[i] != shown[i]) { shown[i] = d[i]; glue_lcd_rect(i * FACE_CELL + (i > 1 ? FACE_COLON : 0), FACE_TIME_Y, i * FACE_CELL + (i > 1 ? FACE_COLON : 0) + FACE_CELL - 1, FACE_TIME_Y + 63, 0);
        face_glyph_at(i * FACE_CELL + (i > 1 ? FACE_COLON : 0), FACE_TIME_Y + (d[i] == 10 ? 20 : 0), d[i], 4, FACE_CELL); }
    }
    int on = !(e & 1);
    if (on != colon) {
      colon = on; int x = 2 * FACE_CELL + 4; uint16_t c = on ? FACE_RED : 0;
      glue_lcd_rect(x, FACE_TIME_Y + 12, x + 7, FACE_TIME_Y + 19, c); glue_lcd_rect(x, FACE_TIME_Y + 44, x + 7, FACE_TIME_Y + 51, c);
    }
    bool show = face_weather_ok();
    int key = show ? (rtc.temp10 + 1000) * 100 + rtc.code : 0;
    if (key != shown_weather) { shown_weather = key; face_weather(show); }
    face_net(nullptr);
    delay(50);
  }
}
#endif

extern "C" bool info_boot() {
  bool update_pending = ota_boot_check();      // an interrupted Wi-Fi update: stay online until the PC finishes it
  bool valid = rtc_load();
  int reason = ESP.getResetInfoPtr()->reason;
#ifndef CLOCK_FACE
  if (valid && rtc.want_doom && reason == REASON_SOFT_RESTART && !update_pending) {
    rtc.want_doom = 0; rtc_save();             // if Doom hangs, the next boot goes through internet mode
    boot_epoch = rtc.epoch; boot_ms = millis();
    return true;
  }
#endif
  if (!valid) memset(&rtc, 0, sizeof rtc);
  rtc.fatal = 0;
  uint32_t t_start = millis();
  if (update_pending) info_message_P(PSTR("Update incomplete"), PSTR("run tools/ota.py"));
  else info_message_P(PSTR("Updating"), PSTR("time & weather..."));
  WiFi.persistent(false);                      // never rewrite the network config in flash
  WiFi.mode(WIFI_STA);
  WiFi.begin();                                // network saved by the original firmware
  while (WiFi.status() != WL_CONNECTED && millis() - t_start < 20000) delay(100);
  bool ok = false;
  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("[info] Wi-Fi connected in %lu ms\n", millis() - t_start);
    ota_listen(update_pending ? 0 : 400, update_pending);   // is tools/ota.py running? (0 = wait for it forever)
    ok = fetch_weather();
  }
  else Serial.println("[info] Wi-Fi did not connect (no saved network or out of range)");
  if (update_pending) { delay(10000); ESP.restart(); }       // no Wi-Fi: keep retrying, never start Doom on half a WAD
  if (!ok && rtc.have_time) rtc.epoch += (millis() - t_start) / 1000 + 1;   // keep counting from the old time
  if (!ok) { glue_lcd_rect(0, 90, 239, 145, 0); draw_center(108, "No internet", RGB(255, 120, 120)); delay(1500); }
#ifdef CLOCK_FACE
  face_loop();
#endif
  rtc.want_doom = 1; rtc_save();
  ESP.restart();
  return false;
}
