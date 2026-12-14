// Hora, data e clima nas faixas pretas da tela (y 0-23 e 216-239), em volta do Doom.
//
// O Wi-Fi nao cabe na RAM junto com o Doom, entao o relogio alterna entre dois modos:
//  - modo internet (ao ligar, e a cada 30 min): conecta na rede salva, pega o clima de Londrina
//    no Open-Meteo e a hora pelo cabecalho Date da mesma resposta, guarda tudo na memoria RTC
//    (sobrevive a reinicio) e reinicia;
//  - modo Doom: sem Wi-Fi, conta a hora pelo relogio interno a partir do que ficou na RTC.
// Com o controle do PC em uso, a atualizacao de 30 min espera o jogo ficar parado.
#include <Arduino.h>
#include <ESP8266WiFi.h>
extern "C" {
#include <user_interface.h>
void glue_lcd_window(int x0, int y0, int x1, int y1);
void glue_lcd_write(const uint8_t *buf, int n);
void glue_lcd_rect(int x0, int y0, int x1, int y1, uint16_t c);
}
#include "font10x18.h"

#define TZ_OFFSET   (-3 * 3600)          // Londrina: UTC-3, sem horario de verao
#define LAT "-23.30"
#define LON "-51.17"
#define REFRESH_MS  (30UL * 60 * 1000)   // atualizar clima a cada 30 min
#define CTRL_IDLE_S 120                  // so reinicia se o controle estiver parado ha 2 min

struct RtcInfo {
  uint32_t magic, want_doom, have_time, have_weather;
  uint32_t epoch;                        // hora local (segundos desde 1970) no momento em que foi salva
  int32_t temp10, tmin10, tmax10, code;
  uint32_t crc;
};
static RtcInfo rtc;
static const uint32_t RTC_MAGIC = 0xD0D0C10Cu, RTC_SLOT = 64;   // bloco 64 = byte 256 da memoria de usuario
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

// ---------- texto na tela ----------
extern "C" uint16_t glue_font_row(int ch, int row) {
  if (ch < 32 || ch > 127) ch = '?';
  return pgm_read_word(&font10x18[(ch - 32) * FONT_H + row]);
}
static uint16_t swap565(uint16_t c) { return (c >> 8) | (c << 8); }
#define RGB(r, g, b) ((uint16_t)((((r) & 0xF8) << 8) | (((g) & 0xFC) << 3) | ((b) >> 3)))

// desenha texto (fundo preto) com o canto superior esquerdo em x,y
static void draw_text(int x, int y, const char *s, uint16_t color) {
  int n = strlen(s); if (n == 0) return;
  if (x + n * FONT_W > 240) n = (240 - x) / FONT_W;
  uint16_t fg = swap565(color);
  uint16_t buf[2 * FONT_W];                // 2 caracteres por envio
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

static const char *weather_text(int c) {
  if (c == 0) return "Ceu limpo";
  if (c == 1) return "Sol e nuvens";
  if (c == 2) return "Parc nublado";
  if (c == 3) return "Nublado";
  if (c == 45 || c == 48) return "Neblina";
  if (c >= 51 && c <= 57) return "Garoa";
  if (c >= 61 && c <= 67) return "Chuva";
  if (c >= 71 && c <= 77) return "Neve";
  if (c >= 80 && c <= 82) return "Pancadas";
  if (c >= 85 && c <= 86) return "Neve";
  if (c >= 95) return "Trovoadas";
  return "";
}
static void fmt_temp(char *o, int t10) {      // arredonda para grau inteiro
  int t = t10 >= 0 ? (t10 + 5) / 10 : -((-t10 + 5) / 10);
  sprintf(o, "%d", t);
}

static bool hidden = false;
static int shown_min = -1;

static void draw_bands() {
  glue_lcd_rect(0, 0, 239, 23, 0); glue_lcd_rect(0, 216, 239, 239, 0);
  if (hidden) return;
  char a[32], b[32];
  if (rtc.have_time) {
    uint32_t e = now_epoch(); uint32_t days = e / 86400, sod = e % 86400;
    sprintf(a, "%02u:%02u", (unsigned)(sod / 3600), (unsigned)(sod / 60 % 60));
    // dia/mes a partir dos dias desde 1970 (algoritmo civil_from_days)
    int32_t z = days + 719468, era = z / 146097; uint32_t doe = z - era * 146097;
    uint32_t yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365, doy = doe - (365 * yoe + yoe / 4 - yoe / 100);
    uint32_t mp = (5 * doy + 2) / 153, d = doy - (153 * mp + 2) / 5 + 1, m = mp < 10 ? mp + 3 : mp - 9;
    static const char *const dow[] = { "QUI", "SEX", "SAB", "DOM", "SEG", "TER", "QUA" };   // 1/1/1970 foi quinta
    sprintf(b, "%s %02u/%02u", dow[days % 7], (unsigned)d, (unsigned)m);
  } else { strcpy(a, "--:--"); strcpy(b, "sem hora"); }
  draw_text(5, 3, a, RGB(255, 255, 255));
  draw_text_right(235, 3, b, RGB(200, 200, 200));
  if (rtc.have_weather) {
    char t[8], lo[8], hi[8];
    fmt_temp(t, rtc.temp10); strcat(t, "\x7f"); fmt_temp(lo, rtc.tmin10); fmt_temp(hi, rtc.tmax10);
    draw_text(5, 219, t, RGB(255, 190, 60));
    draw_text(5 + (strlen(t) + 1) * FONT_W, 219, weather_text(rtc.code), RGB(200, 200, 200));
    sprintf(b, "%s/%s", lo, hi);
    draw_text_right(235, 219, b, RGB(140, 170, 255));
  } else draw_center(219, "sem clima", RGB(140, 140, 140));
}

// chamado pelo motor ao fim de cada quadro. ctrl_age_s: segundos desde o ultimo pacote do controle (-1 = nunca)
extern "C" void info_tick(int hide, int ctrl_age_s) {
  bool h = hide != 0;
  int minute = rtc.have_time ? (int)(now_epoch() / 60) : 0;
  if (h != hidden || minute != shown_min) { hidden = h; shown_min = minute; draw_bands(); }
  static uint32_t last_save = 0;
  if (rtc.have_time && millis() - last_save > 60000) { last_save = millis(); rtc.epoch = now_epoch(); rtc_save(); }
  bool idle = ctrl_age_s < 0 || ctrl_age_s > CTRL_IDLE_S;
  if (millis() - boot_ms > REFRESH_MS && idle) {
    rtc.epoch = now_epoch(); rtc.want_doom = 0; rtc_save();
    Serial.printf("\n[info] reiniciando para atualizar hora e clima\n");
    ESP.restart();
  }
}

// erro fatal no motor: reinicia direto no Doom (sem passar pelo modo internet), mantendo a hora
extern "C" void glue_restart_to_doom(void) {
  if (rtc.have_time) rtc.epoch = now_epoch() + 1;
  rtc.want_doom = 1; rtc_save();
  ESP.restart();
}

// ---------- modo internet ----------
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

static bool fetch_weather() {
  WiFiClient c;
  if (!c.connect("api.open-meteo.com", 80)) { Serial.println("[info] sem conexao com o servidor do clima"); return false; }
  c.print(F("GET /v1/forecast?latitude=" LAT "&longitude=" LON
            "&current=temperature_2m,weather_code&daily=temperature_2m_max,temperature_2m_min"
            "&timezone=America%2FSao_Paulo&forecast_days=1 HTTP/1.0\r\nHost: api.open-meteo.com\r\nConnection: close\r\n\r\n"));
  const int MAX = 2048; char *buf = (char *)malloc(MAX + 1); if (!buf) return false;
  int n = 0; uint32_t t0 = millis();
  while ((c.connected() || c.available()) && millis() - t0 < 8000 && n < MAX) {
    int k = c.read((uint8_t *)buf + n, MAX - n); if (k > 0) n += k; else delay(10);
  }
  buf[n] = 0; c.stop();
  bool ok = false; uint32_t utc;
  const char *p = strstr(buf, "Date: ");
  if (p && parse_date(p + 6, &utc)) { rtc.epoch = utc + TZ_OFFSET + 1; rtc.have_time = 1; ok = true; }   // +1 s: tempo do reinicio
  const char *cur = strstr(buf, "\"current\":{");
  if (cur) {
    const char *t = strstr(cur, "\"temperature_2m\":"), *w = strstr(cur, "\"weather_code\":");
    const char *hi = strstr(buf, "\"temperature_2m_max\":["), *lo = strstr(buf, "\"temperature_2m_min\":[");
    if (t && w && hi && lo) {
      rtc.temp10 = parse_num10(t + 17); rtc.code = atoi(w + 15);
      rtc.tmax10 = parse_num10(hi + 22); rtc.tmin10 = parse_num10(lo + 22);
      rtc.have_weather = 1;
    }
  }
  Serial.printf("[info] resposta %d bytes, hora %s, clima %s\n", n, rtc.have_time ? "ok" : "falhou", cur ? "ok" : "falhou");
  free(buf);
  return ok;
}

// Decide o modo na partida. Retorna se deve rodar o Doom; no modo internet nao retorna (reinicia).
extern "C" bool info_boot() {
  bool valid = rtc_load();
  int reason = ESP.getResetInfoPtr()->reason;
  if (valid && rtc.want_doom && reason == REASON_SOFT_RESTART) {
    rtc.want_doom = 0; rtc_save();             // se o Doom travar, a proxima partida passa pelo modo internet
    boot_epoch = rtc.epoch; boot_ms = millis();
    return true;
  }
  if (!valid) memset(&rtc, 0, sizeof rtc);
  uint32_t t_start = millis();
  draw_center(96, "Atualizando", RGB(255, 255, 255));
  draw_center(120, "hora e clima...", RGB(200, 200, 200));
  WiFi.persistent(false);                      // nunca regrava a configuracao de rede da flash
  WiFi.mode(WIFI_STA);
  WiFi.begin();                                // rede salva pelo firmware original
  while (WiFi.status() != WL_CONNECTED && millis() - t_start < 20000) delay(100);
  bool ok = false;
  if (WiFi.status() == WL_CONNECTED) { Serial.printf("[info] Wi-Fi conectado em %lu ms\n", millis() - t_start); ok = fetch_weather(); }
  else Serial.println("[info] Wi-Fi nao conectou (rede salva ausente ou fora de alcance)");
  if (!ok && rtc.have_time) rtc.epoch += (millis() - t_start) / 1000 + 1;   // segue contando a hora antiga
  if (!ok) { glue_lcd_rect(0, 90, 239, 145, 0); draw_center(108, "Sem internet", RGB(255, 120, 120)); delay(1500); }
  rtc.want_doom = 1; rtc_save();
  ESP.restart();
  return false;
}
