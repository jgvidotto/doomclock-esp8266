// Cyberpunk clock face. Everything is computed one 240-pixel line at a time: sky, moon or sun, three layers of
// buildings, neon signs, flying cars, rain, and the wet street, which re-renders the city upside down.
// The real weather drives the scene (rain, storm, fog, snow, clear) and the real hour drives the light.
#if !defined(ARDUINO) || defined(FACE_CYBER)
#include "cyber.h"
#include <stdlib.h>
#include <string.h>
#include <math.h>
#ifdef ARDUINO
#include <Arduino.h>
#else
#define PROGMEM
#define pgm_read_dword(p) (*(const uint32_t *)(p))
#define pgm_read_byte(p) (*(const uint8_t *)(p))
#define FACE_SHOW
#define IRAM_ATTR
#endif
#include "cyber_font.h"
#pragma GCC optimize("O3")
// Speed notes (160 MHz, no divide instruction): the loops copy the pointers to locals (writes through uint8_t* may
// alias anything), divisions stay out of the per-pixel code and the final RGB888 -> RGB565 step is table lookups.

// Layout: time on top (ink 11-229, y 17-70), the city in the middle, a panel with date, weather and temperature below.
#define GROUND 170
#define TIME_Y 8
#define PANEL  194
#define NDROPS 70
#define NCARS  6
#define NSIGNS 4
struct RGB8 { uint8_t r, g, b; };
struct Car  { int32_t x; int16_t v; uint8_t y, col, front; };     // x in 1/256 px
struct Drop { int16_t x, y; uint8_t len, v; };
struct Sign { uint8_t c, y, n, col, seed; };                      // c: column in the near layer, n: characters
struct Text { int16_t x; uint8_t y, w, h, n; const uint32_t *font; uint8_t adv; uint8_t g[20]; RGB8 c; };

struct State {
  uint16_t tr[8][256], tg[4][256], tb[8][256];                          // dithered color -> RGB565 in SPI byte order
  uint8_t r[240], g[240], b[240];
  uint8_t ov[272];                        // text intensity for the current line (16 px margin on both sides)
  uint8_t top[3][256], win[3][256];       // building height and window flag per column
  uint8_t rnd[256]; int8_t sn[256];
  Car cars[NCARS]; Drop drops[NDROPS]; Sign signs[NSIGNS];
  RGB8 sky_top, sky_hor, lay[3], disc;
  uint8_t density, scroll[3], sign_lum[NSIGNS];
  int ndrops; bool snow, clear, storm, fog, night, day;
  int dx; const uint8_t *by;              // current line: ripple offset and dither row
  uint32_t ms, last_ms, frame, glitch_until, next_glitch, change_ms, flash_ms, next_flash; int bolt;
  int last_min; uint8_t dig[4], old[4];
  CyberInfo in; Text date, sky; uint8_t ntemp, temp[5]; int temp_x;
};
static State *s;
static uint32_t rs = 1;
static uint32_t rnd32() { rs ^= rs << 13; rs ^= rs >> 17; rs ^= rs << 5; return rs; }
static int rr(int a, int b) { return a + rnd32() % (uint32_t)(b - a); }

static const RGB8 NEON[5] = { { 255, 30, 150 }, { 0, 230, 255 }, { 255, 210, 40 }, { 150, 60, 255 }, { 60, 255, 150 } };
static inline uint8_t mix8(int a, int b, int t) { return a + (((b - a) * t) >> 8); }
static RGB8 mix(RGB8 a, RGB8 b, int t) { return { mix8(a.r, b.r, t), mix8(a.g, b.g, t), mix8(a.b, b.b, t) }; }
static inline uint8_t sat(int v) { return v > 255 ? 255 : v; }
static inline void add(int x, int r, int g, int b) {
  if ((unsigned)x < 240) { s->r[x] = sat(s->r[x] + r); s->g[x] = sat(s->g[x] + g); s->b[x] = sat(s->b[x] + b); }
}
static inline void add(int x, RGB8 c, int k) { add(x, c.r * k >> 8, c.g * k >> 8, c.b * k >> 8); }
static inline void add(int x, int r, int g, int b, int k) { add(x, r * k >> 8, g * k >> 8, b * k >> 8); }

bool cyber_begin(uint32_t seed) {
  s = (State *)calloc(1, sizeof(State)); if (!s) return false;
  rs = seed | 1;
  for (int j = 0; j < 256; j++) for (int d = 0; d < 8; d++) {
    int i = j, ib = j;
#ifdef ARDUINO
    i = j * (90 + j * 166 / 255) >> 8; ib = j * (50 + j * 206 / 255) >> 8;           // the real panel shows dark tones
    // much brighter and bluer than a monitor: push the shadows down, blue most of all
#endif
    uint16_t v = (sat(i + d) & 0xF8) << 8; s->tr[d][j] = v >> 8 | v << 8;
    v = sat(ib + d) >> 3; s->tb[d][j] = v >> 8 | v << 8;
    if (d < 4) { v = (sat(i + d) & 0xFC) << 3; s->tg[d][j] = v >> 8 | v << 8; }
  }
  for (int i = 0; i < 256; i++) { s->rnd[i] = i; s->sn[i] = (int8_t)lroundf(127 * sinf(i * 6.2831853f / 256)); }
  for (int i = 255; i > 0; i--) { int j = rr(0, i + 1); uint8_t t = s->rnd[i]; s->rnd[i] = s->rnd[j]; s->rnd[j] = t; }
  static const uint8_t lo[3] = { 88, 100, 116 }, hi[3] = { 124, 138, 156 }, wmin[3] = { 9, 15, 24 }, wmax[3] = { 20, 30, 44 };
  int nsign = 0;
  for (int l = 0; l < 3; l++) for (int x = 0; x < 256;) {
    int w = rr(wmin[l], wmax[l]); if (256 - x - w < wmin[l]) w = 256 - x;
    int t = rr(lo[l], hi[l]), kind = rr(0, 4), id = rr(0, 128), step = l == 2 ? 6 : l == 1 ? 4 : 3;
    if (l == 2 && nsign < NSIGNS && w > 22 && x > nsign * 56) {
      if (t > 122) t = rr(112, 122);
      s->signs[nsign] = { (uint8_t)(x + 4), (uint8_t)(t + 5), (uint8_t)((GROUND - 9 - t) / 10), (uint8_t)(nsign % 5), (uint8_t)rr(0, 256) }; nsign++;
    }
    for (int i = 0; i < w; i++) {
      int h = t;
      if (kind == 1 && (i < w / 4 || i >= w - w / 4)) h += 7;           // stepped roof
      if (kind == 2) h += i / 3;                                         // slanted roof
      if (kind == 3 && i == w / 2) h -= 12;                              // antenna
      s->top[l][x + i] = h;
      int k = (i - 2) % step; bool on = i >= 2 && i < w - 2 && k < (l ? 2 : 1);
      s->win[l][x + i] = on ? 0x80 | ((id + (i - 2) / step * 11) & 0x7F) : i == 0 ? 1 : 0;   // 1 = lit edge of the building
    }
    x += w;
  }
  for (int i = 0; i < NCARS; i++) {
    int v = rr(16, 60) * (i & 1 ? -1 : 1);                               // 1/256 px per ms * 4
    s->cars[i] = { rr(0, 280) * 256, (int16_t)v, (uint8_t)(98 + i * 10), (uint8_t)rr(0, 5), (uint8_t)(i % 3 == 0) };
  }
  for (int i = 0; i < NDROPS; i++) s->drops[i] = { (int16_t)rr(0, 300), (int16_t)rr(-20, PANEL), (uint8_t)rr(5, 12), (uint8_t)rr(10, 16) };
  s->last_min = -1; s->next_glitch = 4000;
  return true;
}

static void set_text(Text &t, const char *str, int y, RGB8 c, int right) {     // right < 0: centered; 0: left margin
  t.n = 0; for (; *str && t.n < 20; str++) {
    char ch = *str; if (ch >= 'a' && ch <= 'z') ch -= 32;
    t.g[t.n++] = ch >= '0' && ch <= '9' ? ch - '0' : ch >= 'A' && ch <= 'Z' ? ch - 'A' + 10 : ch == '-' ? 36 : 255;
  }
  t.font = FSMALL; t.w = FSMALL_W; t.h = FSMALL_H; t.adv = 12; t.y = y; t.c = c;
  int w = t.n * t.adv; t.x = right < 0 ? (240 - w) / 2 : right ? right - w : 9;
}

// light of the city by hour
static void set_light() {
  static const struct { int m; RGB8 top, hor, disc; uint8_t dens; } K[] = {
    {    0, {  4,  3, 18 }, {  70,  12,  88 }, { 170, 200, 255 }, 110 },
    {  300, {  4,  3, 18 }, {  70,  12,  88 }, { 170, 200, 255 }, 80 },
    {  390, { 30, 16, 62 }, { 225,  84,  96 }, { 255, 150, 110 }, 80 },
    {  500, { 58, 104, 136 }, { 255, 206, 140 }, { 255, 240, 190 }, 30 },
    {  960, { 66, 100, 122 }, { 255, 188, 100 }, { 255, 232, 160 }, 36 },
    { 1110, { 46, 10, 74 }, { 250,  80,  60 }, { 255, 120,  70 }, 90 },
    { 1200, { 10,  4, 34 }, { 128,  16, 110 }, { 170, 200, 255 }, 130 },
    { 1440, {  4,  3, 18 }, {  70,  12,  88 }, { 170, 200, 255 }, 110 } };
  int m = s->in.have_time ? s->in.hour * 60 + s->in.minute : 1300, i = 0; while (m >= K[i + 1].m) i++;
  int t = (m - K[i].m) * 256 / (K[i + 1].m - K[i].m);
  s->sky_top = mix(K[i].top, K[i + 1].top, t); s->sky_hor = mix(K[i].hor, K[i + 1].hor, t);
  s->disc = mix(K[i].disc, K[i + 1].disc, t); s->density = mix8(K[i].dens, K[i + 1].dens, t);
  s->night = m < 360 || m > 1140; s->day = m >= 440 && m < 1060;
  int c = s->in.have_weather ? s->in.code : 0;
  s->clear = c <= 2; s->storm = c >= 95; s->fog = c == 45 || c == 48; s->snow = (c >= 71 && c <= 77) || c == 85 || c == 86;
  s->ndrops = s->snow ? 60 : c >= 95 || c == 65 || c == 82 ? NDROPS : c >= 61 && c <= 82 ? 45 : c >= 51 && c <= 57 ? 22 : 0;
  if (!s->clear) {                                                       // overcast: greyer, lit from below by the city
    RGB8 grey = s->day ? RGB8{ 112, 120, 132 } : RGB8{ 40, 44, 58 }; s->sky_top = mix(s->sky_top, grey, s->day ? 190 : 90); s->sky_hor = mix(s->sky_hor, s->day ? RGB8{ 168, 170, 172 } : grey, s->day ? 200 : 60);
  }
  RGB8 dark = { 6, 5, 16 }; static const uint8_t d[3] = { 120, 185, 232 };
  for (int l = 0; l < 3; l++) s->lay[l] = mix(s->sky_hor, s->day ? RGB8{ 20, 24, 36 } : dark, (s->fog ? d[l] - 60 : d[l]) - (s->day ? 24 : 0));
}

void cyber_frame(const CyberInfo &in, uint32_t ms) {
  uint32_t dt = ms - s->last_ms; if (dt > 200) dt = 200;
  s->last_ms = s->ms = ms; s->frame++; s->in = in;
  int now = in.have_time ? in.hour * 60 + in.minute : 0;
  if (now != s->last_min || (s->frame & 255) == 1) {
    if (now != s->last_min) { memcpy(s->old, s->dig, 4); s->change_ms = ms; s->glitch_until = ms + 500; }
    s->last_min = now;
    s->dig[0] = in.hour / 10; s->dig[1] = in.hour % 10; s->dig[2] = in.minute / 10; s->dig[3] = in.minute % 10;
    static const char DOW[] = "THUFRISATSUNMONTUEWED", MON[] = "JANFEBMARAPRMAYJUNJULAUGSEPOCTNOVDEC";
    char t[12] = "NO SIGNAL";
    if (in.have_time) { memcpy(t, DOW + in.dow * 3, 3); t[3] = ' '; t[4] = '0' + in.day / 10; t[5] = '0' + in.day % 10; t[6] = ' '; memcpy(t + 7, MON + (in.month - 1) * 3, 3); t[10] = 0; }
    set_text(s->date, t, PANEL + 6, NEON[0], 0);
    set_light();
  }
  // temperature + weather
  s->ntemp = 0;
  if (in.have_weather) {
    int v = in.temp; if (v < 0) { s->temp[s->ntemp++] = 10; v = -v; }
    if (v >= 10) s->temp[s->ntemp++] = v / 10 % 10;
    s->temp[s->ntemp++] = v % 10; s->temp[s->ntemp++] = 11;
    s->temp_x = 229 - ((s->ntemp - 1) * 23 + 10);                        // right aligned
    set_text(s->sky, in.sky, PANEL + 24, NEON[1], 0);
  } else s->sky.n = 0;

  s->scroll[0] = ms / 700; s->scroll[1] = ms / 330; s->scroll[2] = ms / 140;
  for (Car &c : s->cars) {
    c.x += c.v * (int)dt / 4;
    if (c.x > 300 * 256 || c.x < -60 * 256) { c.x = c.v > 0 ? -50 * 256 : 290 * 256; c.y = rr(94, 158); c.col = rr(0, 5); }
  }
  for (int i = 0; i < s->ndrops; i++) {
    Drop &d = s->drops[i];
    if (s->snow) { d.y += 1 + (d.v & 1); d.x += (s->sn[(d.y * 3 + i * 40) & 255] > 0) ? 1 : -1; }
    else { int k = d.v * (int)dt / 32; d.y += k; d.x -= k / 4; }
    if (d.y > PANEL) { d.y = rr(-30, 0); d.x = rr(0, 300); }
  }
  for (int i = 0; i < NSIGNS; i++) {                                     // breathing, with a faulty tube now and then
    int l = 190 + (s->sn[(ms / 16 + i * 70) & 255] >> 2);
    if (s->rnd[(ms / 70 + i * 61) & 255] < 14) l = 50;
    s->sign_lum[i] = s->night || s->ndrops || s->fog ? l : l * 5 / 8;      // neon is dimmer in daylight
  }
  if (ms > s->next_glitch) { s->glitch_until = ms + rr(120, 330); s->next_glitch = ms + rr(5000, 13000); }
  if (s->storm && ms > s->next_flash) { s->flash_ms = ms; s->bolt = rr(20, 220); s->next_flash = ms + rr(2500, 9000); }
}

static int flash() {                                                     // lightning: two quick pulses
  if (!s->storm || !s->flash_ms) return 0;
  uint32_t t = s->ms - s->flash_ms; return t < 70 ? 150 : t < 120 ? 30 : t < 320 ? 130 - (t - 120) / 2 : 0;
}

static void draw_cars(int y, int front) {
  const uint8_t *top = front ? nullptr : s->top[2]; uint8_t sc = s->scroll[2];
#define SEEN(p) (!top || y < top[(uint8_t)((p) + sc)])
  for (Car &c : s->cars) {
    int dy = y - c.y; if (c.front != front || dy < 0 || dy > 3) continue;
    int x = c.x >> 8, dir = c.v > 0 ? 1 : -1;
    if (dy < 2) {
      for (int i = 0; i < 26; i++) { int p = x - dir * (8 + i); if (SEEN(p)) add(p, 255, 40, 70, (26 - i) * (dy ? 3 : 6)); }    // trail
      for (int i = 0; i < 9; i++) { int p = x - dir * i; if ((unsigned)p < 240 && SEEN(p)) { s->r[p] = 26; s->g[p] = 24; s->b[p] = 40; } }
      for (int i = 0; i < 12; i++) { int p = x + dir * (1 + i); if (SEEN(p)) add(p, 200, 240, 255, (12 - i) * (dy ? 14 : 8)); }   // headlight
    } else for (int i = 0; i < 9; i++) { int p = x - dir * i; if (SEEN(p)) add(p, NEON[c.col], dy == 2 ? 230 : 90); }            // underglow
  }
}

// the three layers in one pass, nearest first
static void draw_city(int y) {
  static const uint8_t RH[3] = { 4, 5, 7 };
  static const RGB8 WC[4] = { { 255, 196, 92 }, { 70, 220, 255 }, { 255, 170, 70 }, { 255, 70, 190 } };
  struct { const uint8_t *top, *win; RGB8 col, rim, edge, w[4]; int rk; bool wr; uint8_t c; } L[3];
  for (int l = 0; l < 3; l++) {
    int haze = y > 90 ? (y - 90) * (l == 0 ? 2 : 1) : 0; if (s->fog) haze = haze * 3 / 2 + 30; if (haze > 200) haze = 200;
    L[l].top = s->top[l]; L[l].win = s->win[l]; L[l].c = s->scroll[l];
    RGB8 col = mix(s->lay[l], s->sky_hor, haze * (3 - l) / 4);
    L[l].col = col; L[l].rim = mix(col, s->sky_hor, 130); L[l].edge = mix(col, s->sky_hor, 60);
    int row = y / RH[l]; L[l].wr = y - row * RH[l] < (l ? 2 : 1); L[l].rk = row * 37;
    if (s->snow) L[l].rim = mix(L[l].rim, { 225, 235, 255 }, 120 + l * 50);  // snow on the roofs
    if (L[l].wr) for (int i = 0; i < 4; i++) L[l].w[i] = mix(col, WC[i], l == 0 ? 110 : l == 1 ? 170 : 225);
  }
  const uint8_t dens = s->density, slow = s->ms >> 11, *rnd = s->rnd, *t0 = L[0].top, *t1 = L[1].top, *t2 = L[2].top;
  const bool snowy = s->snow;
  uint8_t *R = s->r, *G = s->g, *B = s->b, c0 = L[0].c, c1 = L[1].c, c2 = L[2].c;
  for (int x = 0; x < 240; x++, c0++, c1++, c2++) {
    int l, t; uint8_t c;
    if (y >= t2[c2]) { l = 2; t = t2[c2]; c = c2; }
    else if (y >= t1[c1]) { l = 1; t = t1[c1]; c = c1; }
    else if (y >= t0[c0]) { l = 0; t = t0[c0]; c = c0; }
    else continue;
    const auto &q = L[l]; const RGB8 *p = &q.col; uint8_t w = q.win[c];
    if (y == t || (snowy && y == t + 1)) p = &q.rim;
    else if (w == 1) p = &q.edge;
    else if (q.wr && w && y > t + 3) {
      uint8_t h = rnd[(w + q.rk) & 255];
      if (h < 12) h = rnd[(h * 19 + slow) & 255];                        // a few windows switch on and off
      if (h < dens) p = &q.w[h & 3];
    }
    R[x] = p->r; G[x] = p->g; B[x] = p->b;
  }
  draw_cars(y, 0);
}

static void draw_signs(int y) {
  for (int i = 0; i < NSIGNS; i++) {
    const Sign &g = s->signs[i]; int h = g.n * 10 + 2, dy = y - g.y; if (!g.n || dy < -3 || dy >= h + 3) continue;
    int x0 = (uint8_t)(g.c - s->scroll[2]); if (x0 > 244) x0 -= 256;
    int lum = s->sign_lum[i]; RGB8 c = NEON[g.col];
    int out = dy < 0 ? -dy : dy >= h ? dy - h + 1 : 0;
    int cy = dy - 2, bits = 0;                                           // made-up characters: 7x7, mostly mirrored
    if (cy >= 0 && !out) {
      int n = cy / 10, gy = cy - n * 10;
      if (gy < 7) {
        int m = s->rnd[(g.seed + n * 23 + gy * 5) & 255];
        if ((gy == 0 || gy == 3 || gy == 6) && (s->rnd[(g.seed + n) & 255] >> (gy / 3) & 1)) m |= 7;
        for (int k = 0; k < 7; k++) if (m >> (k > 3 ? 6 - k : k) & 1) bits |= 4 << k;
      }
    }
    for (int x = -5; x < 16; x++) {
      int ox = x < 0 ? -x : x > 10 ? x - 10 : 0;
      if (ox || out) { int d = ox + out; if (d < 6) add(x0 + x, c, (6 - d) * lum >> 5); continue; }
      int bit = bits >> x & 1;
      bool edge = x == 0 || x == 10 || dy == 0 || dy == h - 1;
      int p = x0 + x; if ((unsigned)p >= 240) continue;
      int k = bit ? lum : edge ? lum >> 1 : 26, wh = bit ? lum >> 2 : 0;
      s->r[p] = sat((c.r * k >> 8) + wh); s->g[p] = sat((c.g * k >> 8) + wh); s->b[p] = sat((c.b * k >> 8) + wh);
    }
  }
}

static void scene(int y) {                                               // y < GROUND
  int t = y * 256 / GROUND; t = t * t >> 8; RGB8 c = mix(s->sky_top, s->sky_hor, t);
  int f = flash(); if (f) { c.r = sat(c.r + f); c.g = sat(c.g + f); c.b = sat(c.b + f + 20); }
  memset(s->r, c.r, 240); memset(s->g, c.g, 240); memset(s->b, c.b, 240);
  if (s->clear) {
    if (s->night && y < 150) {                                           // stars
      int a = s->rnd[y & 255], x = s->rnd[(y * 13 + 5) & 255]; int tw = 90 + (s->sn[(s->ms / 12 + a * 3) & 255] >> 1);
      if (a < 150) add(x, tw, tw, tw + 20);
    }
    int dy = y - 112, R = 27;                                            // moon or sun, low behind the skyline
    if (dy > -R - 14 && dy < R + 14) {
      int cx = 168, d2 = dy * dy;
      const uint8_t *t1 = s->top[1], *t2 = s->top[2]; uint8_t c1 = s->scroll[1], c2 = s->scroll[2];
      for (int x = cx - R - 14; x < cx + R + 14; x++) {
        if (y >= t2[(uint8_t)(x + c2)] || y >= t1[(uint8_t)(x + c1)]) continue;      // hidden by the buildings
        int q = (x - cx) * (x - cx) + d2;
        if (q < R * R) { int k = 230 - (dy + R) * 2; if (((x * 5 + dy * 3) & 63) < 9 && (s->rnd[((x >> 3) + (dy >> 2) * 9) & 255] < 90)) k -= 30; if ((unsigned)x < 240) { s->r[x] = mix8(c.r, s->disc.r, k); s->g[x] = mix8(c.g, s->disc.g, k); s->b[x] = mix8(c.b, s->disc.b, k); } }
        else if (q < (R + 14) * (R + 14)) add(x, s->disc, ((R + 14) * (R + 14) - q) / 26);
      }
    }
  } else if (s->day) {                                                   // banks of cloud drifting by
    const int8_t *sn = s->sn; uint8_t *R = s->r, *G = s->g, *B = s->b; int o1 = s->ms / 70 + y * 2 + sn[(y * 9) & 255] / 4, o2 = y * 5 - s->ms / 110; int k = y < 20 ? y * 2 : y > 100 ? (130 - y) * 40 / 30 : 40; if (k < 0) k = 0;
    for (int x = 0; x < 240; x += 2) { int q = (sn[(x + o1) & 255] + sn[(x * 2 + o2) & 255] / 2) * k >> 8; int r = R[x] + q, g = G[x] + q, b = B[x] + q; R[x] = R[x + 1] = r < 0 ? 0 : sat(r); G[x] = G[x + 1] = g < 0 ? 0 : sat(g); B[x] = B[x + 1] = b < 0 ? 0 : sat(b); }
  } else {                                                               // searchlights sweeping the clouds
    for (int i = 0; i < 2; i++) {
      int h = GROUND - y, sl = s->sn[(s->ms / (i ? 90 : 64) + i * 128) & 255];
      int cx = (i ? 60 : 185) + (h * sl >> 8), w = 2 + h / 14, k = 50 - h / 5; if (k <= 0) continue;
      for (int x = cx - w; x <= cx + w; x++) add(x, 150, 200, 255, k * (w + 1 - abs(x - cx)) / (w + 1));
    }
  }
  if (f > 60 && y < 150) {
    int x = s->bolt; for (int i = 0; i <= y >> 3; i++) x += (s->rnd[(s->bolt + i * 7) & 255] & 15) - 7;
    int nx = x + (s->rnd[(s->bolt + ((y >> 3) + 1) * 7) & 255] & 15) - 7; x += (nx - x) * (y & 7) / 8;
    add(x - 1, 90, 90, 160); add(x, 255, 255, 255); add(x + 1, 255, 255, 255); add(x + 2, 90, 90, 160);
  }
  if (y > 74) { draw_city(y); draw_signs(y); draw_cars(y, 1); }
}

// adds one line of a 4-bit glyph to the text buffer
static void glyph_line(const uint32_t *font, int w, int h, int g, int x, int row) {
  if ((unsigned)row >= (unsigned)h) return;
  const uint32_t *p = font + (g * h + row) * (w / 8); uint8_t *o = s->ov + 16 + x;
  for (int i = 0; i < w; i += 8, p++) {
    uint32_t v = pgm_read_dword(p); if (!v) continue;
    for (int k = 0; k < 8; k++, v >>= 4) { int q = x + i + k; if ((v & 15) && q > -16 && q < 256) { int n = o[i + k] + (v & 15); o[i + k] = n > 15 ? 15 : n; } }
  }
}
// adds the text buffer to the picture as neon light; sp = how far red and blue drift apart
static void blend(RGB8 c, int gain, int shift, int sp) {
  uint8_t lr[16], lg[16], lb[16];
  for (int i = 0; i < 16; i++) {
    int k = i < 9 ? i * i * 3 : 256, w = i > 9 ? (i - 9) * 26 : 0;       // glow, then tube, then white core
    lr[i] = sat(((c.r * k >> 8) + w) * gain >> 8); lg[i] = sat(((c.g * k >> 8) + w) * gain >> 8); lb[i] = sat(((c.b * k >> 8) + w) * gain >> 8);
  }
  const uint8_t *o = s->ov + 16 - shift; uint8_t *R = s->r, *G = s->g, *B = s->b;
  for (int x = 0; x < 240; x++) {
    int a = o[x - sp], m = o[x], z = o[x + sp]; if (!(a | m | z)) continue;
    R[x] = sat(R[x] + lr[a]); G[x] = sat(G[x] + lg[m]); B[x] = sat(B[x] + lb[z]);
  }
}

static void dim(int m) {                                                 // whole line times m/256, two channels per multiply
  uint8_t *R = s->r, *G = s->g, *B = s->b;
  for (int x = 0; x < 240; x++) { uint32_t v = (R[x] | (uint32_t)B[x] << 16) * m; R[x] = v >> 8; B[x] = v >> 24; G[x] = G[x] * m >> 8; }
}

static void overlay(int y) {
  bool gl = (int32_t)(s->glitch_until - s->ms) > 0;
  int jump = 0, sp = 1;
  if (gl) { uint8_t q = s->rnd[((y >> 2) * 3 + s->frame * 29) & 255]; if (q < 90) jump = (q & 15) - 7; sp = 3; }
  int scan = y % 3 == 0 ? 170 : 256;                                     // hologram scan lines
  if (y >= TIME_Y && y < TIME_Y + FBIG_H) {
    memset(s->ov, 0, sizeof s->ov);
    int row = y - TIME_Y; static const int16_t X[4] = { 0, 50, 126, 176 };
    for (int i = 0; i < 4; i++) {
      int g = s->in.have_time ? s->dig[i] : 8;
      if (s->ms - s->change_ms < 500 && s->dig[i] != s->old[i]) g = s->rnd[(s->ms / 45 + i * 50) & 255] % 10;   // scramble
      glyph_line(FBIG, FBIG_W, FBIG_H, g, X[i], row);
    }
    if (s->ms / 500 % 2 == 0) glyph_line(FBIG, FBIG_W, FBIG_H, 10, 88, row);
    RGB8 c = mix(NEON[1], NEON[0], row * 255 / 71);
    int band = (int)(s->ms / 14 % 260) - row; int hot = band >= 0 && band < 10 ? 60 : 0;                       // light sweeping down
    blend(c, scan + hot > 256 ? 256 : scan + hot, jump, sp);
  }
  if (y >= PANEL + 4) {
    memset(s->ov, 0, sizeof s->ov); const Text &a = s->date, &b = s->sky;
    for (int i = 0; i < a.n; i++) if (a.g[i] != 255) glyph_line(a.font, a.w, a.h, a.g[i], a.x + i * a.adv, y - a.y);
    if (y < b.y) blend(a.c, 256, jump, gl ? 2 : 0);
    else {
      for (int i = 0; i < b.n; i++) if (b.g[i] != 255) glyph_line(b.font, b.w, b.h, b.g[i], b.x + i * b.adv, y - b.y);
      blend(b.c, 256, jump, gl ? 2 : 0);
    }
    if (s->ntemp) {
      memset(s->ov, 0, sizeof s->ov);
      for (int i = 0; i < s->ntemp; i++) glyph_line(FMID, FMID_W, FMID_H, s->temp[i], s->temp_x - 5 + i * 23, y - PANEL - 3);
      blend(NEON[2], 256, jump, gl ? 2 : 0);
    }
  }
}

static void panel(int y) {                                               // background; its top edge is the seconds bar
  int k = y - PANEL; memset(s->r, 10, 240); memset(s->g, 6, 240); memset(s->b, 18, 240);
  if (k >= 3) return;
  int w = s->in.ms_of_minute * 240 / 60000, on = k == 1 ? 250 : 110, off = k == 1 ? 80 : 20;
  for (int i = 0; i < 240; i++) add(i, NEON[i < w ? 2 : 3], i < w ? on : off);
  for (int i = -4; i <= 4; i++) { int v = 220 - abs(i) * 45; add(w + i, v, v, v); }
}

#ifdef FACE_SHOW
#include "scenes.h"
bool show_start() { return show_begin(); }
void show_scene(int scene, uint32_t ms) { if (scene != w->scene) { w->scene = scene; w->start = ms; } }
void show_update(uint32_t ms) { show_frame(ms); }
#endif

static const uint8_t BAYER[4][4] = { { 0, 4, 1, 5 }, { 6, 2, 7, 3 }, { 1, 5, 0, 4 }, { 7, 3, 6, 2 } };
void cyber_compose(int y) {
  int dx = 0;
#ifdef FACE_SHOW
  if (w && w->scene == SC_RANGER) { ranger_line(y); return; }
  if (w && w->scene == SC_CONVOY) {
    convoy_line(y);
    if (y < 176) for (int i = 0; i < s->ndrops; i++) { const Drop &d = s->drops[i]; int e = y - d.y; if (e >= 0 && e < (s->snow ? 2 : d.len)) add(d.x - (s->snow ? 0 : e / 4), 70, 84, 100); }
    s->by = BAYER[y & 3]; s->dx = 0; return;
  }
#endif
  if (y < GROUND) {
    scene(y);
    if (y < TIME_Y + FBIG_H) overlay(y);
  } else if (y >= PANEL) {
    panel(y); overlay(y);
  } else {                                                               // wet street: the city upside down, rippling
    int k = y - GROUND;
    if (k < 3 || !(k & 1)) { scene(GROUND - 1 - k * 2); dim(190 - k * 2); }           // odd lines reuse the previous one
    dx = (s->sn[(k * 23 + s->ms / 9) & 255] * (k + 6) >> 10) + (s->sn[(k * 61 - s->ms / 5) & 255] >> 6);
    if (k < 2) for (int x = 0; x < 240; x++) add(x, NEON[0], k ? 60 : 150);
    if (s->ndrops && !s->snow) for (int i = 0; i < s->ndrops / 6; i++) {  // splashes
      uint8_t q = s->rnd[(y * 7 + s->frame / 2 * 31 + i * 41) & 255]; if (q < 60) { int x = s->rnd[(q * 3 + s->frame / 2 + i * 17) & 255]; add(x, 90, 130, 150); add(x + 1, 60, 90, 110); }
    }
  }
  if (y < PANEL) for (int i = 0; i < s->ndrops; i++) {
    const Drop &d = s->drops[i]; int e = y - d.y;
    if (s->snow) { if (e >= 0 && e < 2) { add(d.x, 150, 160, 180); add(d.x + 1, 150, 160, 180); } }
    else if (e >= 0 && e < d.len) { int k = 50 + e * 9; add(d.x - e / 4, k, k + 14, k + 30); }
  }
  s->by = BAYER[y & 3]; s->dx = dx;
}

void cyber_pixels(int x0, int n, uint16_t *out) {
#ifdef FACE_SHOW
  if (w && w->scene == SC_RANGER) { memcpy(out, w->line + x0, n * 2); return; }
#endif
  const uint8_t *by = s->by, *R = s->r + x0, *G = s->g + x0, *B = s->b + x0; int dx = s->dx;
  for (int k = 0; k < 4; k++) {                                          // one dither column at a time: fixed tables
    const uint16_t *tr = s->tr[by[k]], *tg = s->tg[by[k] >> 1], *tb = s->tb[by[k]];
    if (!dx) for (int x = k; x < n; x += 4) out[x] = tr[R[x]] | tg[G[x]] | tb[B[x]];
    else for (int x = k; x < n; x += 4) { int q = x0 + x + dx; q = q < 0 ? 0 : q > 239 ? 239 : q; out[x] = tr[s->r[q]] | tg[s->g[q]] | tb[s->b[q]]; }
  }
}

void cyber_line(int y, uint16_t *out) { cyber_compose(y); cyber_pixels(0, 240, out); }
#endif
