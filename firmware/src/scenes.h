// Two more scenes for the animated face, included by cyber.cpp (they share its line buffers and tables):
//   Ranger: a green-screen gadget with an original desert ranger and his armadillo
//   Convoy: an armoured estate car (3D render) outrunning a sandstorm, with two more vehicles far off in the dust
// Both follow the real weather (sun, clouds, fog, rain, storm, snow) and the real hour.
// scenes_art.h holds the art (tools/mkscenes.py). Time, date, weather and seconds are drawn live.
#include <initializer_list>
#include "scenes_art.h"

struct Show {
  uint32_t ms, start; int scene;
  uint16_t line[240], lut[256], pal[256];                 // Ranger: finished pixels, green ramp, case colors
  uint8_t base[256]; const uint8_t *anim; int needle, tune, kx, ky;
  uint8_t dune[2][256]; RGB8 sky0, sky1, dcol[2], road, sun, spal[16], tint; int light, bump[3];      // Convoy
  RGB8 sand[256]; uint8_t inv[48]; uint8_t noise[64][64], cut; int storm_x, wet; bool cloudy, rain;
  int kind, tx, ty, tframe, sunx, suny; bool day;                          // Ranger: outfit, armadillo, sun or moon
  char date[12], small[24]; uint8_t nsmall;
};
static Show *w;
enum { SC_CYBER, SC_CONVOY, SC_RANGER, SC_COUNT };

static const char *short_weather(int c) {
  return c <= 1 ? "CLEAR" : c == 2 ? "CLOUDY" : c == 3 ? "OVERCAST" : c <= 48 ? "FOG" : c <= 57 ? "DRIZZLE" : c <= 67 ? "RAIN" :
         c <= 77 ? "SNOW" : c <= 82 ? "RAIN" : c <= 86 ? "SNOW" : "STORM";
}
static int glyph_of(char c) { return c >= '0' && c <= '9' ? c - '0' : c >= 'A' && c <= 'Z' ? c - 'A' + 10 : c == '-' ? 36 : c == '*' ? 37 : -1; }
static uint16_t rgb16(int r, int g, int b) { uint16_t v = (r & 0xF8) << 8 | (g & 0xFC) << 3 | b >> 3; return v >> 8 | v << 8; }
static RGB8 rgb8(uint32_t v) { return { (uint8_t)v, (uint8_t)(v >> 8), (uint8_t)(v >> 16) }; }

static bool show_begin() {
  w = (Show *)calloc(1, sizeof(Show)); if (!w) return false;
  for (int i = 0; i < 256; i++) {
    int white = i > 200 ? (i - 200) * 2 : 0;
    w->lut[i] = rgb16(4 + white, sat(8 + i * 247 / 255), sat(4 + i * 90 / 255 + white));
    RGB8 c = rgb8(pgm_read_dword(CASE_PAL + i));
#ifdef ARDUINO
    c.r = c.r * (90 + c.r * 166 / 255) >> 8; c.g = c.g * (90 + c.g * 166 / 255) >> 8; c.b = c.b * (50 + c.b * 206 / 255) >> 8;
#endif
    w->pal[i] = rgb16(c.r, c.g, c.b);
    float a = i * 6.2831853f / 256;
    w->dune[0][i] = 152 + (int)(7 * sinf(a) + 5 * sinf(3 * a + 1) + 2 * sinf(7 * a + 2));
    w->dune[1][i] = 167 + (int)(4 * sinf(2 * a + 2) + 3 * sinf(5 * a) + sinf(11 * a));
  }
  for (int o = 0; o < 3; o++) {                            // soft tileable noise for sand and clouds
    int st = 16 >> o, n = 64 / st;
    for (int y = 0; y < 64; y++) for (int x = 0; x < 64; x++) {
      int a = x / st, b = y / st, fx = x % st * 256 / st, fy = y % st * 256 / st; fx = fx * fx / 256 * (768 - 2 * fx) >> 8; fy = fy * fy / 256 * (768 - 2 * fy) >> 8;
      int q[4]; for (int k = 0; k < 4; k++) q[k] = s->rnd[(s->rnd[((a + (k & 1)) % n + o * 50) & 255] + (b + (k >> 1)) % n) & 255];
      int u = q[0] + ((q[1] - q[0]) * fx >> 8), v = q[2] + ((q[3] - q[2]) * fx >> 8); w->noise[y][x] += (u + ((v - u) * fy >> 8)) * (4 >> o) / 7;
    }
  }
  for (int k = 4; k < 48; k++) w->inv[k] = 256 / k;
  int hist[256] = {}, left = 64 * 64 / 14, c0 = 255; for (auto &l : w->noise) for (uint8_t v : l) hist[v]++;
  while (c0 > 0 && (left -= hist[c0]) > 0) c0--;
  w->cut = c0;                                             // the brightest part of the noise: scratches on the digits
  for (int x = 0; x < 240; x++) { int d = abs(x - 105); w->base[x] = d > 92 ? 4 : 22 - d * d / 520; }
  return true;
}

static void show_frame(uint32_t ms) {
  if (w->scene == SC_CYBER) return;
  w->ms = ms; const CyberInfo &in = s->in;
  static const char DOW[] = "THUFRISATSUNMONTUEWED", MON[] = "JANFEBMARAPRMAYJUNJULAUGSEPOCTNOVDEC";
  strcpy(w->date, "NO SIGNAL");
  if (in.have_time) { memcpy(w->date, DOW + in.dow * 3, 3); w->date[3] = ' '; w->date[4] = '0' + in.day / 10; w->date[5] = '0' + in.day % 10; w->date[6] = ' '; memcpy(w->date + 7, MON + (in.month - 1) * 3, 3); w->date[10] = 0; }
  char *o = w->small; *o = 0;                              // "28* CLEAR" (* = degree sign)
  if (in.have_weather) {
    int v = in.temp; if (v < 0) { *o++ = '-'; v = -v; } if (v > 9) *o++ = '0' + v / 10 % 10; *o++ = '0' + v % 10; *o++ = '*'; *o++ = ' '; strcpy(o, short_weather(in.code));
  }
  w->nsmall = strlen(w->small);
  int code = in.have_weather ? in.code : 0, mins = in.have_time ? in.hour * 60 + in.minute : 700;
  w->cloudy = code >= 2 && code != 45 && code != 48; w->rain = s->ndrops && !s->snow; w->day = mins >= 360 && mins < 1110;
  if (w->scene == SC_RANGER) {
    w->kind = s->snow ? 3 : w->rain ? 2 : w->day ? 0 : 1;
    w->anim = (const uint8_t *)ANIM + pgm_read_dword(ANIM_OFF + w->kind * ANIM_N + ms / 100 % ANIM_N);
    // sun or moon crossing the little sky: 6:00-18:30 and the rest of the day
    int a = w->day ? mins - 360 : (mins + 1440 - 1110) % 1440, len = w->day ? 750 : 690; if (a > len) a = len;
    w->sunx = 31 + a * 10 / len; int h = (a * 2 - len) * 16 / len; w->suny = 111 + h * h / 7;    // left of the hat
    // the armadillo trots; it rolls up now and then, and whenever lightning strikes
    uint32_t q = ms % 7000; bool scared = s->storm && s->flash_ms && ms - s->flash_ms < 1500; if (scared) q = ms - s->flash_ms;
    if (q < 1500) { int z = s->sn[(q * 256 / 1500) & 255]; w->tframe = 6 + (ms / 60 & 3); w->ty = 158 - (abs(z) * 9 >> 7); } else { w->tframe = ms / 100 % 6; w->ty = 158; }
    bool gl = (int32_t)(s->glitch_until - ms) > 0;
    int deg = in.have_weather ? in.temp : 10; if (deg < -5) deg = -5; if (deg > 40) deg = 40;       // the meter shows the temperature, -5 to 40
    int aim = 137 + (deg + 5) * 110 / 45 + (s->sn[(ms / 9) & 255] >> 6) + (gl ? s->sn[(ms / 5) & 255] >> 3 : 0); if (aim > 250) aim = 250; if (aim < 134) aim = 134;
    w->needle += (aim - w->needle) / 3;
    w->tune = 38 + mins * 65 / 1440;                        // the slider goes down with the hours of the day
    int turn = ms / 24; w->kx = s->sn[(turn + 64) & 255]; w->ky = s->sn[turn & 255];
    return;
  }
  static const struct { int m; RGB8 a, b, sun, d0, d1; uint8_t light; } K[] = {
    {    0, { 16, 10, 30 }, { 92,  44,  56 }, { 236, 214, 190 }, { 62, 34, 46 }, { 40, 22, 34 }, 105 },
    {  310, { 16, 10, 30 }, { 92,  44,  56 }, { 236, 214, 190 }, { 62, 34, 46 }, { 40, 22, 34 }, 105 },
    {  390, { 98, 60, 104 }, { 255, 164, 112 }, { 255, 226, 180 }, { 176, 92, 70 }, { 122, 58, 56 }, 200 },
    {  540, { 206, 116, 44 }, { 255, 214, 132 }, { 255, 250, 222 }, { 222, 142, 64 }, { 186, 100, 42 }, 255 },
    {  900, { 196, 98, 34 }, { 255, 202, 110 }, { 255, 246, 206 }, { 214, 128, 54 }, { 176, 88, 36 }, 255 },
    { 1080, { 124, 32, 16 }, { 255, 150, 54 }, { 255, 238, 176 }, { 190, 88, 34 }, { 134, 54, 26 }, 215 },
    { 1180, { 40, 14, 34 }, { 156, 52, 44 }, { 255, 190, 130 }, { 92, 40, 42 }, { 58, 26, 32 }, 130 },
    { 1440, { 16, 10, 30 }, { 92,  44,  56 }, { 236, 214, 190 }, { 62, 34, 46 }, { 40, 22, 34 }, 105 } };
  int m = mins, i = 0; while (m >= K[i + 1].m) i++;
  int t = (m - K[i].m) * 256 / (K[i + 1].m - K[i].m);
#define KEY(f) mix(K[i].f, K[i + 1].f, t)
  w->sky0 = KEY(a); w->sky1 = KEY(b); w->sun = KEY(sun); w->dcol[0] = KEY(d0); w->dcol[1] = KEY(d1); w->light = K[i].light + ((K[i + 1].light - K[i].light) * t >> 8);
  uint8_t l = w->light; RGB8 grey = { (uint8_t)(l * 9 / 16), (uint8_t)(l * 8 / 16), (uint8_t)(l * 8 / 16) }, snow = { (uint8_t)(l * 13 / 16), (uint8_t)(l * 14 / 16), l };
  if (s->snow) { grey = { (uint8_t)(l * 9 / 16), (uint8_t)(l * 10 / 16), (uint8_t)(l * 12 / 16) }; w->dcol[0] = mix(w->dcol[0], snow, 215); w->dcol[1] = mix(w->dcol[1], snow, 175); }
  int over = s->snow ? 190 : s->storm ? 150 : w->rain ? 170 : s->fog ? 120 : code == 3 ? 120 : 0;
  w->sky0 = mix(w->sky0, grey, over); w->sky1 = mix(w->sky1, grey, over * 3 / 4);
  if (s->fog) { w->dcol[0] = mix(w->dcol[0], w->sky1, 190); w->dcol[1] = mix(w->dcol[1], w->sky1, 130); }
  // the sandstorm: a real one fills half the sky, rain and snow keep it away, otherwise it chases from behind
  int goal = s->storm ? 150 : s->snow || w->rain || s->fog ? -80 : 84; w->storm_x = goal + (s->sn[(ms / 70) & 255] >> 4); w->wet = w->rain ? 1 : 0;
  w->road = mix(w->dcol[1], { 20, 10, 12 }, s->snow ? 60 : 120);
  for (int k = 0; k < 256; k++) { int q = k * w->light >> 8; w->sand[k] = { sat(q * 299 >> 8), (uint8_t)(q * 142 >> 8), (uint8_t)(q * 65 >> 8) }; }
  for (int k = 0; k < 16; k++) { RGB8 c = rgb8(pgm_read_dword(S_PAL + k)); int l = w->light < 205 ? 205 : w->light; w->spal[k] = mix({ (uint8_t)(c.r * l >> 8), (uint8_t)(c.g * l >> 8), (uint8_t)(c.b * (l + 60 > 256 ? 256 : l + 60) >> 8) }, w->sky1, 24); }
  for (int k = 0; k < 3; k++) w->bump[k] = s->sn[(ms / (5 + k) + k * 80) & 255] > 70;
  w->spal[15] = w->light < 170 || s->fog || s->ndrops ? RGB8{ 255, 246, 214 } : mix({ 120, 100, 76 }, w->sky1, 60);   // lamps: lit in the dark, in rain, snow and fog
}

// ---------- text helpers: add 4-bit glyphs to s->ov
static void show_time(const uint32_t *font, int gw, int gh, const int16_t *cx, int row) {
  memset(s->ov, 0, sizeof s->ov);
  for (int i = 0; i < 4; i++) {
    int g = s->in.have_time ? s->dig[i] : 8;
    if (s->ms - s->change_ms < 500 && s->dig[i] != s->old[i]) g = s->rnd[(s->ms / 45 + i * 50) & 255] % 10;
    glyph_line(font, gw, gh, g, cx[i] - gw / 2, row);
  }
  if (s->ms / 500 % 2 == 0) glyph_line(font, gw, gh, 10, cx[4] - gw / 2, row);
}
static void show_str(const char *t, int x10, int row) {                    // x10: center of the first letter, in 1/10 px
  for (; *t; t++, x10 += 86) { int g = glyph_of(*t); if (g >= 0) glyph_line(RSM, RSM_W, RSM_H, g, x10 / 10 - 8, row); }
}

// ---------- Ranger
static void ranger_line(int y) {
  uint16_t *o = w->line; const uint16_t *pal = w->pal;
  const uint32_t *p = CASE + y * 60; bool in = y >= 34 && y < 203;
  if (in) {
    uint8_t *v = s->r; memcpy(v, w->base, 240);
    const uint32_t *q = LABELS + (y - 32) * 24;
    for (int x = 8; x < 200; x += 8, q++) { uint32_t b = pgm_read_dword(q); for (int k = 0; b; k++, b >>= 4) v[x + k] = sat(v[x + k] + (b & 15) * 13); }
    if (y >= 96 && y < 182) {
      const int X0 = 20, X1 = 102;
      if (y < 150) {                                                       // sky of the hour and of the weather
        if (s->clear || w->cloudy) {
          int dy = y - w->suny, d2 = dy * dy;
          if (!w->rain && !s->snow && abs(dy) < 13) for (int x = w->sunx - 12; x <= w->sunx + 12; x++) {
            if (x < X0 || x >= X1) continue; int dx = x - w->sunx, q = dx * dx + d2;
            if (w->day) { if (q < 30) v[x] = 200; else if (q > 52 && q < 145) { int a = abs(dx), b = abs(dy); if (a < 1 || b < 1 || abs(a - b) < 1) v[x] = (s->ms / 400 + (a > b)) & 1 ? 150 : 90; } }
            else if (q < 40) { int e = (dx - 3) * (dx - 3) + (dy + 1) * (dy + 1); if (e >= 30) v[x] = 190; }     // crescent
          }
          if (!w->day && s->clear) { int a = s->rnd[y & 255]; if (a < 82) v[X0 + a] = 90 + (s->sn[(s->ms / 9 + a * 5) & 255] >> 1); }
        }
        if (w->cloudy && y < 126) for (int i = 0; i < 3; i++) {             // puffy clouds
          int cx = (int)((i * 41 + s->ms / 160) % 122), cy = 111 + i * 5 % 9;
          for (int k = -1; k < 2; k++) { int rr2 = k ? 5 : 7, dy = y - cy + (k ? 0 : 2); if (y > cy + 4 || abs(dy) > rr2) continue; int hw = rr2 + 1 - dy * dy / rr2; for (int x = cx + k * 7 - hw; x <= cx + k * 7 + hw; x++) if (x >= X0 && x < X1) v[x] = 74; }
        }
        int f = flash(); if (f) for (int x = X0; x < X1; x++) v[x] = sat(v[x] + f / 2);
        if (f > 60) { int x = 34 + (s->rnd[(s->bolt + (y >> 2)) & 255] & 7) + (y & 3); v[x] = v[x + 1] = 255; }
      }
      int h = 178 - y;
      if (h >= 0 && h < 21) {                                              // rocks and cacti going by
        for (int i = 0; i < 2; i++) { int x0 = (int)((i * 66 + 30 + 122000 - s->ms / 50) % 122), hh = i ? 13 : 20, hw = (i ? 11 : 15) - h / 5; if (h < hh) for (int x = x0 - hw; x <= x0 + hw; x++) if (x >= X0 && x < X1) v[x] = 44; }
        for (int i = 0; i < 2; i++) {
          int x0 = (int)((i * 61 + 50 + 122000 - s->ms / 25) % 122);
          for (int x = x0 - 6; x <= x0 + 6; x++) { int d = x - x0; if (x < X0 || x >= X1) continue; if ((abs(d) <= 1 && h < 18) || (h >= 7 && h < 9 && d < 0 && d > -6) || (h >= 9 && h < 11 && d > 0 && d < 6) || (h >= 7 && h < 13 && (d == -5 || d == -4)) || (h >= 9 && h < 15 && (d == 5 || d == 4))) v[x] = s->snow && (h == 17 || h == 12 || h == 14) ? 210 : 84; }
        }
      }
      if (s->fog) { int k = w->noise[(y * 2) & 63][(s->ms / 70) & 63]; for (int x = X0; x < X1; x++) { int e = x - X0 < X1 - x ? x - X0 : X1 - x, q = (w->noise[(y * 2) & 63][(x + s->ms / 90) & 63] >> 2) + (k >> 4); if (e < 20) q = q * e / 20; if (y < 108) q = q * (y - 96) / 12; v[x] = sat(v[x] + q); } }
      int row = y - w->ty;
      if (row >= 0 && row < 24) { const uint32_t *a = TATU + (w->tframe * 24 + row) * 6; for (int x = 12; x < 60; x += 8) { uint32_t b = pgm_read_dword(a++); for (int k = 0; b; k++, b >>= 4) if (b & 15) v[x + k] = (b & 15) * 17; } }
      if (y >= ANIM_Y && y < ANIM_Y + ANIM_H) {
        const uint8_t *a = w->anim; int x = 0;
        while (x < ANIM_W) { uint8_t b = pgm_read_byte(a++); int n = (b & 15) + 1, l = b >> 4; if (l) memset(v + ANIM_X + x, l * 17, n); x += n; }
        w->anim = a;
      }
      if (s->ndrops) for (int i = 0; i < s->ndrops / 3; i++) {
        const Drop &d = s->drops[i]; int e = y - (100 + (d.y + 20) * 80 / (PANEL + 20)), x = 20 + d.x * 82 / 300;
        if (x >= X1 || (w->rain && x > 54 && x < 100 && y > 104)) continue;                                      // dry under the umbrella
        if (s->snow) { if (e >= 0 && e < 2) v[x] = 210; } else if (e >= 0 && e < 5) v[x] = 150;
      }
      if (h < 3 && h >= -1 && s->snow) for (int x = X0; x < X1; x++) if (h < 1 + (w->noise[5][(x + s->ms / 50) & 63] >> 6)) v[x] = 200;
      if (h == -1 && w->rain) for (int i = 0; i < 6; i++) { int x = X0 + s->rnd[(s->ms / 120 + i * 37) & 255] % 80; v[x] = v[x + 1] = 170; }       // splashes
    }
    bool ink = true; int row = y - 47;
    if (row >= 0 && row < RBIG_H) { static const int16_t C[5] = { 37, 75, 135, 173, 105 }; show_time(RBIG, RBIG_W, RBIG_H, C, row); }
    else if (y >= 114 && y < 156) {
      memset(s->ov, 0, sizeof s->ov);
      show_str(w->date, 1095, y - 111);
      row = y - 129;
      if (w->small[0] && row >= 0 && row < RMID_H) {
        int x = 105; const char *t = w->small;
        for (; *t && *t != ' '; t++, x += 14) glyph_line(RMID, RMID_W, RMID_H, *t == '-' ? 10 : *t == '*' ? 11 : *t - '0', x, row);
      }
    } else if (y >= 155 && y < 171) { memset(s->ov, 0, sizeof s->ov); const char *t = strchr(w->small, ' '); if (t) show_str(t + 1, 1095, y - 155); }
    else ink = false;
    if (ink) { const uint8_t *t = s->ov + 16; for (int x = 13; x < 198; x++) if (t[x]) v[x] = sat(v[x] + t[x] * 16); }
    if (y > 170 && y < 180) for (int x = 107; x < 190; x++) {               // radio wave
      int h = 175 + (s->sn[(x * 7 - s->ms / 4) & 255] * s->sn[(x * 2 + s->ms / 23) & 255] >> 12); if (y == h) v[x] = 190; else if (abs(y - h) == 1) v[x] = 80;
    }
    if (y >= 189 && y < 196) { int n = s->in.ms_of_minute * 35 / 60000; for (int i = 0; i <= n && i < 35; i++) for (int k = 0; k < 3; k++) v[50 + i * 4 + k] = 205; }
    int f = y % 3 == 0 ? 176 : 256, band = (int)(s->ms / 12 % 330) - 40 - y; if (band >= 0 && band < 16) f += 40;
    uint32_t sh = 0; if ((int32_t)(s->glitch_until - s->ms) > 0) { uint8_t q2 = s->rnd[((y >> 2) * 3 + s->frame * 29) & 255]; if (q2 < 110) sh = (q2 & 15) - 7; }
    const uint16_t *lut = w->lut;
    for (int x = 0; x < 240; x += 4) {
      uint32_t c = pgm_read_dword(p++);
      for (int k = 0; k < 4; k++, c >>= 8) {
        uint8_t i = c; if (i != 255) { o[x + k] = pal[i]; continue; }
        int xx = x + k + (int)sh; int l = v[xx < 13 ? 13 : xx > 197 ? 197 : xx] * f >> 8; o[x + k] = lut[l > 255 ? 255 : l];
      }
    }
  } else for (int x = 0; x < 240; x += 4) { uint32_t c = pgm_read_dword(p++); o[x] = pal[c & 255]; o[x + 1] = pal[c >> 8 & 255]; o[x + 2] = pal[c >> 16 & 255]; o[x + 3] = pal[c >> 24]; }
  // moving parts of the case
  static const uint16_t RED = rgb16(200, 30, 20), INK = rgb16(50, 34, 22);
  int h = 24 - y;
  if (h > 0 && h < 13) { int sn = -s->sn[w->needle & 255], cs = s->sn[(w->needle + 64) & 255]; if (sn > 20 && h * 127 <= sn * 12) { int x = 42 + h * cs * 17 / (sn * 12); o[x] = o[x + 1] = RED; } }
  if (y == w->tune || y == w->tune + 1) for (int x = 213; x < 229; x++) o[x] = RED;
  int dy = y - 141;
  if (abs(dy) < 10) for (int i = 6; i < 18; i++) if ((141 * 128 + w->ky * i / 2 + 64) >> 7 == y) { int x = (220 * 128 + w->kx * i / 2 + 64) >> 7; o[x] = o[x + 1] = INK; }
  for (int i = 0; i < 2; i++) {
    dy = y - (184 + i * 16); if (abs(dy) > 4) continue; bool on = (s->ms / 500 + i) & 1;
    static const uint16_t C[4] = { rgb16(80, 16, 10), rgb16(255, 60, 30), rgb16(84, 56, 14), rgb16(255, 190, 50) };
    int r = abs(dy) == 4 ? 2 : abs(dy) == 3 ? 3 : 4; for (int x = 220 - r; x <= 220 + r; x++) o[x] = C[i * 2 + on];
  }
}

// ---------- Convoy
static inline void put(int x, RGB8 c) { if ((unsigned)x < 240) { s->r[x] = c.r; s->g[x] = c.g; s->b[x] = c.b; } }
static inline void fade(int x, RGB8 c, int k) { if ((unsigned)x < 240) { s->r[x] = mix8(s->r[x], c.r, k); s->g[x] = mix8(s->g[x], c.g, k); s->b[x] = mix8(s->b[x], c.b, k); } }
static inline void put2(int x, const RGB8 &c) { s->r[x] = s->r[x + 1] = c.r; s->g[x] = s->g[x + 1] = c.g; s->b[x] = s->b[x + 1] = c.b; }
static inline void fade2(int x, const RGB8 &c, int k) {                    // x even, both on the screen, neighbours share the result
  uint8_t *R = s->r + x, *G = s->g + x, *B = s->b + x; R[0] = R[1] = R[0] + ((c.r - R[0]) * k >> 8); G[0] = G[1] = G[0] + ((c.g - G[0]) * k >> 8); B[0] = B[1] = B[0] + ((c.b - B[0]) * k >> 8);
}
static inline void fade2(uint8_t *R, uint8_t *G, uint8_t *B, const RGB8 &c, int k) {              // the same for hot loops, pointers in registers
  int r = R[0], g = G[0], b = B[0]; r += (c.r - r) * k >> 8; g += (c.g - g) * k >> 8; b += (c.b - b) * k >> 8; R[0] = R[1] = r; G[0] = G[1] = g; B[0] = B[1] = b;
}
static void sprite(const uint32_t *art, int sw, int sh, int x, int row) {
  if ((unsigned)row >= (unsigned)sh) return;
  const uint32_t *p = art + row * (sw / 8);
  for (int i = 0; i < sw; i += 8) { uint32_t v = pgm_read_dword(p++); for (int k = 0; v; k++, v >>= 4) if (v & 15) put(x + i + k, w->spal[v & 15]); }
}
static void convoy_line(int y) {
  uint8_t *R = s->r, *G = s->g, *B = s->b; uint32_t ms = w->ms;
  if (y >= 209) {                                                          // panel
    int k = y - 209; memset(R, 24, 240); memset(G, 12, 240); memset(B, 10, 240);
    if (k < 2) { int n = s->in.ms_of_minute * 240 / 60000; for (int x = 0; x < 240; x++) if (x < n) put(x, { 255, 140, 50 }); else put(x, { 70, 40, 30 }); return; }
    int row = y - 216; if (row < 0 || row >= RSM_H) return;
    for (int i = 0; i < 2; i++) {
      memset(s->ov, 0, sizeof s->ov); if (i) show_str(w->small, 2260 - (w->nsmall - 1) * 86, row); else show_str(w->date, 140, row);
      RGB8 c = i ? RGB8{ 255, 236, 200 } : RGB8{ 255, 150, 90 }; const uint8_t *t = s->ov + 16; for (int x = 0; x < 240; x++) if (t[x]) fade(x, c, t[x] * 17);
    }
    return;
  }
  // sky, stars, sun or moon
  int t = y * 256 / 160; if (t > 256) t = 256; RGB8 c = mix(w->sky0, w->sky1, t); int f = flash(); if (f) { c.r = sat(c.r + f); c.g = sat(c.g + f); c.b = sat(c.b + f); }
  memset(R, c.r, 240); memset(G, c.g, 240); memset(B, c.b, 240);
  if (s->clear || (w->cloudy && !s->ndrops)) {
    if (w->light < 150 && y < 140) { int a = s->rnd[y & 255]; if (a < 170) { int tw = 90 + (s->sn[(ms / 12 + a * 3) & 255] >> 1); add(s->rnd[(y * 13 + 5) & 255], tw, tw, tw); } }
    int dy = y - 104, d2 = dy * dy; const int r = 25, g = 45;
    if (abs(dy) < g)
      for (int x = 184 - g; x < 184 + g; x++) { int q = (x - 184) * (x - 184) + d2; if (q < r * r) put(x, w->sun); else if (q < g * g) add(x, w->sun, (g * g - q) * 11 >> 8); }
  }
  if ((w->cloudy || s->fog) && y > 60 && y < 150) {                       // cloud or fog bands
    const uint8_t *a = w->noise[(y * 2) & 63], *b = w->noise[(y + 20) & 63]; int o1 = ms / 90, o2 = ms / 60, thr = s->fog ? 60 : s->ndrops ? 90 : 118, k0 = s->fog ? 2 : 3;
    RGB8 cc = mix(w->sky1, { 255, 244, 226 }, w->light >> 2);
    int ramp = y < 110 ? (y - 60) * 5 : 256, x0 = w->storm_x - (y - 60) / 4 - 46; x0 = x0 < 0 ? 0 : x0 & ~1;       // the wall of sand hides the rest
    for (int x = x0; x < 240; x += 2) { int q = ((a[((x >> 1) + o1) & 63] + b[((x * 85 >> 8) + o2) & 63]) >> 1) - thr; if (q > 0) { q *= k0; if (q > 150) q = 150; q = q * ramp >> 8; fade2(R + x, G + x, B + x, cc, q); } }
  }
  if (w->storm_x > 0 && y < 165) {                                        // wall of sand, lit from inside by lightning
    const uint8_t *a = w->noise[(y - ms / 60) & 63], *b = w->noise[(y * 2 + ms / 45) & 63]; int o = ms / 40, e0 = w->storm_x - (y - 60) / 4; int glow = s->storm ? f : (ms % 5200 < 90 || (ms % 5200 > 170 && ms % 5200 < 230)) ? 70 : 0;
    const RGB8 *sand = w->sand;
    for (int x = 0; x < 240; x += 2) {                                    // two pixels at a time
      int n1 = a[((x >> 1) - o) & 63], n2 = b[(x - o) & 63], d = e0 + ((n1 - 128) * 60 >> 8) + ((n2 - 128) * 26 >> 8) - x; if (d < 0) { if (d < -60) break; continue; }
      int q = 14 + (n1 * 3 >> 2) + (n2 >> 2) + (d < 26 ? 52 - d * 2 : 0); RGB8 cc = sand[q > 255 ? 255 : q];
      if (glow) { int g = glow * (90 - abs(x - 40)) >> 7; if (g > 0) { cc.r = sat(cc.r + g); cc.g = sat(cc.g + g); cc.b = sat(cc.b + g); } }
      if (d < 8) fade2(R + x, G + x, B + x, cc, d * 32); else { R[x] = R[x + 1] = cc.r; G[x] = G[x + 1] = cc.g; B[x] = B[x + 1] = cc.b; }
    }
  }
  // dunes, road
  if (y >= 135 && y < 178) for (int l = 0; l < 2; l++) {
    const uint8_t *d = w->dune[l]; uint8_t o = ms / (l ? 17 : 50); RGB8 col = w->dcol[l], rim = mix(col, w->sky1, 110); if (y < 135 + l * 20) continue;
    for (int x = 0; x < 240; x++, o++) if (y >= d[o]) { const RGB8 &q = y == d[o] ? rim : col; R[x] = q.r; G[x] = q.g; B[x] = q.b; }
  }
  if (y >= 176) {                                                          // dirt, faster the closer it gets
    int d = y - 176, sh = d < 8 ? 2 : d < 18 ? 1 : 0, o = ms * (10 + d) >> 7; const uint8_t *a = w->noise[(y * 7) & 63], *b = w->noise[(y * 3 + 31) & 63];
    RGB8 lo = mix(w->road, { 12, 6, 6 }, 60), hi = mix(w->road, w->dcol[0], 200 - d * 3);
    RGB8 tab[16]; for (int k = 0; k < 16; k++) tab[k] = mix(lo, hi, k * 17);
    for (int x = 0; x < 240; x += 2) { int q = (a[((x << sh >> 2) + o) & 63] + b[((x << sh >> 1) + o * 2) & 63] - 130) >> 3; const RGB8 &g = tab[q < 0 ? 0 : q > 15 ? 15 : q]; R[x] = R[x + 1] = g.r; G[x] = G[x + 1] = g.g; B[x] = B[x + 1] = g.b; }
  }
  if (y >= 178 && w->wet) { const uint8_t *a = w->noise[(y * 5) & 63]; int o = s->sn[(y * 40 + ms / 7) & 255] >> 6; const RGB8 k1 = w->sky1; for (int x = 0; x < 240; x += 2) { int q = a[((x >> 1) + o) & 63] - 110; if (q > 0) fade2(R + x, G + x, B + x, k1, q > 90 ? 90 : q); } }
  if (y > 76 && y < 200 && !w->wet && !s->snow) for (int i = 0; i < 2; i++) {                    // sand in the wind
    uint8_t q = s->rnd[(y * 3 + i * 101) & 255]; if (q > 70) continue; int x = 250 - (int)((ms / (2 + (q & 1)) + q * 37) % 280); for (int k = 0; k < 9; k++) fade(x + k, w->sky1, 90);
  }
  // two more vehicles far behind in the haze, then the car and its dust
  const int CX = 22, CY = 107 + w->bump[0]; bool lit = w->light < 170 || s->fog || s->ndrops; RGB8 haze = mix(mix(w->dcol[1], { 24, 12, 14 }, 110), w->sky1, s->fog ? 170 : 40), dust = mix(w->dcol[0], w->wet ? RGB8{ 200, 210, 220 } : w->sky1, w->wet ? 150 : 90);
  if (y >= 140 && y < 180) for (int k = 0; k < 2; k++) {
    int x0 = (k ? 180 : 4) + (s->sn[(ms / (k ? 90 : 70) + k * 90) & 255] >> 4), row = y - 142 - w->bump[1 + k]; if (row < 0 || row >= 36) continue;
    const uint32_t *q = (k ? S_FAR1 : S_FAR0) + row * 7;
    for (int i = 0; i < 56; i += 8) { uint32_t v = pgm_read_dword(q++); for (int n = 0; v; n++, v >>= 4) if (v & 15) put(x0 + i + n, haze); }
    if (lit) { int dy = abs(row - 22); if (dy < 4) for (int i = -3; i < 9 - dy; i++) { int q = 230 - dy * 70 - abs(i) * 26; if (q > 0) add(x0 + 46 + i, w->spal[15], q); } }
    if (row > 20) for (int i = 0; i < 40; i++) { int e = w->noise[(row * 2) & 63][(i + ms / 40) & 63] * (row - 18) >> 5; fade(x0 + 14 - i, dust, (e > 150 ? 150 : e) * (40 - i) * 6 >> 8); }
  }
  // plume thrown up by the wheels: noise under an envelope that opens towards the back
  if (y >= 108 && y < 208) {
    const uint8_t *a = w->noise[(y - ms / 45) & 63], *b = w->noise[(y * 2 - ms / 30) & 63]; int o = ms / 11, full = w->wet ? 130 : s->snow ? 170 : 235;
    RGB8 tab[16]; for (int k = 0; k < 16; k++) tab[k] = mix(dust, w->road, 128 - k * 8);
    int end = y > CY + 50 && y < CY + 76 ? 60 : 150;                       // the body hides the rest
    for (int x = 0; x < end; x += 2) {
      int top = 112 + (x * 3 >> 3), h = y - top; if (h <= 0) break;
      int n = a[((x >> 1) + (o >> 1)) & 63] + (b[(x + o) & 63] >> 1), q = (h > 40 ? 40 : h) * 5 + n - 190; if (x > 70) q -= (x - 70) * 2; if (q <= 0) continue; if (q > full) q = full;
      fade2(R + x, G + x, B + x, tab[n > 255 ? 15 : n >> 4], q);
    }
  }
  int row = y - CY;
  if (y >= 184 && y < 206) {                                               // shadow under the car
    int e = abs(y - 195) * 7, x0 = CX + 26 + e / 2 - (y < 192 ? 0 : (y - 192) * -3), x1 = CX + 158 - e / 3; const RGB8 sh = { 10, 5, 6 }; for (int x = x0 & ~1; x < x1; x += 2) fade2(R + x, G + x, B + x, sh, 170);
  }
  int beam = 300 - w->light;                                               // the darker it is, the more the beams show
  if (lit && row > 30) {                                                   // beams of the headlights and of the roof lamps, showing in the dust
    const uint8_t *a = w->noise[(y * 2) & 63]; static const uint8_t LX[3] = { 158, 146, 108 }, LY[3] = { 56, 59, 33 };
    for (int l = 0; l < 3; l++) {                                          // no divisions here: this chip does them in software
      int x = CX + LX[l], dr = row - LY[l], pw = (l == 2 ? 70 : 120) * beam >> 8; if (dr < -6 || dr > 90) continue;
      for (int i = 0; x < 240; i += 2, x += 2) {
        int wd = 4 + (i * 85 >> 8), d = abs(dr - (i * 3 >> 3)); if (d >= wd) { if (dr < 0 && i > 24) break; continue; }
        int k = ((wd - d) * w->inv[wd] * pw >> 8) * (150 + (a[(x + ms / 12) & 63] >> 1)) >> 8; if (i < 6) k = k * (i + 1) >> 3;
        int cr = k * 255 >> 8, cg = k * 212 >> 8, cb = k * 140 >> 8; R[x] = sat(R[x] + cr); R[x + 1] = sat(R[x + 1] + cr); G[x] = sat(G[x] + cg); G[x + 1] = sat(G[x + 1] + cg); B[x] = sat(B[x] + cb); B[x + 1] = sat(B[x + 1] + cb);
      }
    }
  }
  sprite(S_CAR + (ms / 28 & 3) * 2288, 176, 104, CX, row);
  if (lit) { static const uint8_t LX[4] = { 146, 157, 93, 105 }, LY[4] = { 59, 56, 35, 33 };             // glow around the lamps
    for (int l = 0; l < 4; l++) { int dy = row - LY[l], r = l < 2 ? 11 : 8, kq = (60 + beam / 2) * (l < 2 ? 34 : 64) >> 4; if (abs(dy) < r) for (int i = -r; i <= r; i++) { int q = r * r - i * i - dy * dy; if (q > 0) add(CX + LX[l] + i, 255, 200, 110, q * kq >> 8); } } }
  if (y >= 176 && y < 209) {                                               // dust in front of the wheels, low and fast
    const uint8_t *a = w->noise[(y * 2 - ms / 40) & 63], *b = w->noise[(y + ms / 50) & 63]; int o = ms / 7, h = y - 172; const bool wet = w->wet;
    for (int x = 0; x < 240; x += 2) { int q = (a[((x >> 1) + o) & 63] + (b[(x + o * 2) & 63] >> 1) - 215) * 2 + h * 4 - (x > 150 ? (x - 150) * 2 : 0) + (x < 50 ? 50 - x : 0); if (q <= 0) continue; if (q > 190) q = 190; if (wet) q >>= 1; fade2(R + x, G + x, B + x, dust, q); }
  }
  // time
  row = y - 7;
  if (row >= 0 && row < CBIG_H + 3) {
    static const int16_t C[5] = { 29, 79, 161, 211, 120 }; const uint8_t *o = s->ov + 16;
    if (row >= 3) { show_time(CBIG, CBIG_W, CBIG_H, C, row - 3); for (int x = 2; x < 240; x++) if (o[x - 2]) fade(x, { 40, 10, 6 }, o[x - 2] * 10); }
    if (row < CBIG_H) { show_time(CBIG, CBIG_W, CBIG_H, C, row); RGB8 q = mix({ 255, 246, 214 }, { 255, 156, 52 }, row * 4); const uint8_t *b = w->noise[(row * 7) & 63];
      for (int x = 0; x < 240; x++) if (o[x]) { int k = o[x] * 17; if (w->noise[(row * 2 + x * 3) & 63][(x + row + (x >> 5) * 19) & 63] > w->cut && b[(x * 5) & 63] > 110) k = k * 11 >> 4; fade(x, q, k); } }
  }
}
