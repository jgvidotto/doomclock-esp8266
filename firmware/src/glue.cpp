// Bridge between the engine (C) and Arduino: serial, ST7789 display, watchdog. Wi-Fi only in internet mode (info.cpp).
#include <Arduino.h>
#include <SPI.h>
extern "C" {
#include <user_interface.h>
}
#define PIN_DC  0
#define PIN_RST 2
#define PIN_BL  5
// write the GPIO registers directly: digitalWrite would pull in the PWM generator (~580 B of RAM)
static inline void pin_set(int pin, int v) { if (v) GPOS = 1u << pin; else GPOC = 1u << pin; }
#define digitalWrite pin_set
static inline void cmd(uint8_t c) { digitalWrite(PIN_DC, LOW); SPI.write(c); digitalWrite(PIN_DC, HIGH); }
static inline void dat(uint8_t d) { SPI.write(d); }
extern "C" {
void doom_main_entry(void);
void glue_log(const char *s, int n) { Serial.write((const uint8_t *)s, n); }
void glue_wdt(void) { ESP.wdtFeed(); }
int glue_serial_read(void) { return Serial.available() ? Serial.read() : -1; }
uint32_t glue_micros(void) { return micros(); }
uint32_t glue_free_heap(void) { return ESP.getFreeHeap(); }
void glue_lcd_window(int x0, int y0, int x1, int y1) {
  cmd(0x2A); dat(x0 >> 8); dat(x0); dat(x1 >> 8); dat(x1);
  cmd(0x2B); dat(y0 >> 8); dat(y0); dat(y1 >> 8); dat(y1);
  cmd(0x2C);
}
void glue_lcd_write(const uint8_t *buf, int n) { SPI.writeBytes(buf, n); }
// Sends up to 64 bytes (whole words) without waiting for the end, so the caller can compute the next piece meanwhile.
void glue_lcd_push(const uint32_t *w, int bytes) {
  while (SPI1CMD & SPIBUSY) {}
  uint32_t bits = bytes * 8 - 1;
  SPI1U1 = (SPI1U1 & ~((SPIMMOSI << SPILMOSI) | (SPIMMISO << SPILMISO))) | (bits << SPILMOSI) | (bits << SPILMISO);
  volatile uint32_t *f = &SPI1W0; for (int i = 0; i < bytes / 4; i++) f[i] = w[i];
  SPI1CMD |= SPIBUSY;
}
void glue_lcd_sync(void) { while (SPI1CMD & SPIBUSY) {} }       // before touching the DC pin again
void glue_lcd_rect(int x0, int y0, int x1, int y1, uint16_t c) {
  glue_lcd_window(x0, y0, x1, y1); uint8_t p[2] = { (uint8_t)(c >> 8), (uint8_t)c }; SPI.writePattern(p, 2, (uint32_t)(x1 - x0 + 1) * (y1 - y0 + 1));
}
void glue_lcd_fill(uint16_t c) { glue_lcd_rect(0, 0, 239, 239, c); }
bool info_boot(void);
void *glue_alloc(unsigned n) { return malloc(n); }
uint32_t glue_max_block(void) { return ESP.getMaxFreeBlockSize(); }
}
void setup() {
  Serial.setRxBufferSize(64); Serial.begin(115200);
  pinMode(PIN_DC, OUTPUT); pinMode(PIN_RST, OUTPUT); pinMode(PIN_BL, OUTPUT);
  digitalWrite(PIN_BL, HIGH);
  SPI.begin(); SPI.beginTransaction(SPISettings(40000000, MSBFIRST, SPI_MODE3));
  digitalWrite(PIN_RST, HIGH); delay(10); digitalWrite(PIN_RST, LOW); delay(20); digitalWrite(PIN_RST, HIGH); delay(150);
  cmd(0x01); delay(150); cmd(0x11); delay(120);
  cmd(0x3A); dat(0x55); cmd(0x36); dat(0x00); cmd(0x21); cmd(0x13); cmd(0x29); delay(20);
  glue_lcd_fill(0);
  digitalWrite(PIN_BL, LOW);     // backlight on (inverted pin); no PWM, saves ~580 B of RAM
  info_boot();         // internet mode: fetches time and weather and reboots (no return). Doom mode: returns here.
  wifi_set_opmode_current(NULL_MODE); wifi_fpm_set_sleep_type(MODEM_SLEEP_T); wifi_fpm_open(); wifi_fpm_do_sleep(0xFFFFFFF); delay(1);
  Serial.printf_P(PSTR("\n[doom] start, built " __DATE__ " " __TIME__ ", free heap %u\n"), ESP.getFreeHeap());
#ifndef CLOCK_FACE       // clock-only builds never get here: leaving Doom out of the link frees ~35 KB of RAM
  ESP.wdtDisable();
  doom_main_entry();   // does not return
#endif
}
void loop() {}
