// Reads an airport weather report (METAR) into a WMO weather code and a temperature. No Arduino here: it also builds on a PC.
//   "SBLO 292000Z 03009KT 350V070 9999 FEW040 35/20 Q1013" -> day 29, 20:00 UTC, code 1, 35 degrees
#pragma once
#include <stdlib.h>
#include <string.h>

struct Metar { int day, minute, code, temp; bool has_temp, has_code; };

static inline bool metar_digits(const char *p, int n) { while (n--) if (*p < '0' || *p++ > '9') return false; return true; }

// Rain, snow, storm and fog groups: "-RA", "+TSRA", "SHRA", "DZ"... Returns -1 when the token isn't one of them.
static inline int metar_weather(const char *t) {
  int force = 1;
  if (*t == '-') { force = 0; t++; } else if (*t == '+') { force = 2; t++; }
  int len = strlen(t); if (len < 2 || len > 8 || (len & 1)) return -1;
  bool ts = false, sh = false, ra = false, dz = false, sn = false, fg = false;
  for (int i = 0; i < len; i += 2) {
    static const char known[] = "TS SH RA DZ SN SG PL GR GS FG BR HZ FU DU SA SQ FC PO VA UP IC FZ DR BL MI BC PR ";
    char k[4] = { t[i], t[i + 1], ' ', 0 };
    const char *f = strstr(known, k); if (!f) return -1;                    // also drops "VC..": seen near, not here
    if (!strcmp(k, "TS ")) ts = true; else if (!strcmp(k, "SH ")) sh = true; else if (!strcmp(k, "RA ")) ra = true;
    else if (!strcmp(k, "DZ ")) dz = true; else if (!strcmp(k, "SN ") || !strcmp(k, "SG ")) sn = true;
    else if (!strcmp(k, "FG ")) fg = true;
    else if (!strcmp(k, "MI ") || !strcmp(k, "BC ") || !strcmp(k, "PR ")) return -1;   // only patches of fog
  }
  if (ts) return 95;
  if (sn) return 71 + 2 * force;
  if (ra) return sh ? 80 + force : 61 + 2 * force;
  if (dz) return 51 + 2 * force;
  return fg ? 45 : -1;
}

static inline bool metar_parse(const char *s, Metar *m) {
  memset(m, 0, sizeof *m); m->day = -1;
  int sky = -1, wx = -1;
  while (*s && *s != '"') {
    char t[12]; int n = 0;
    while (*s && *s != ' ' && *s != '"') { if (n < 11) t[n++] = *s; s++; }
    t[n] = 0; while (*s == ' ') s++;
    if (!strcmp(t, "RMK") || !strcmp(t, "TEMPO") || !strcmp(t, "BECMG") || !strcmp(t, "NOSIG")) break;   // forecast or notes
    if (n == 7 && t[6] == 'Z' && metar_digits(t, 6)) {
      m->day = (t[0] - '0') * 10 + t[1] - '0'; m->minute = ((t[2] - '0') * 10 + t[3] - '0') * 60 + (t[4] - '0') * 10 + t[5] - '0'; continue;
    }
    if (m->day < 0) continue;                                              // station name, "COR"...
    int c = -1;
    if (!strcmp(t, "CAVOK") || !strcmp(t, "NSC") || !strcmp(t, "SKC") || !strcmp(t, "CLR") || !strcmp(t, "NCD")) c = 0;
    else if (n >= 6 && metar_digits(t + 3, 3)) c = !strncmp(t, "FEW", 3) ? 1 : !strncmp(t, "SCT", 3) ? 2 : !strncmp(t, "BKN", 3) || !strncmp(t, "OVC", 3) ? 3 : -1;
    else if (n == 5 && !strncmp(t, "VV", 2)) c = 3;
    if (c >= 0) { if (c > sky) sky = c; continue; }
    const char *p = t; bool neg = *p == 'M'; if (neg) p++;
    if (metar_digits(p, 2) && p[2] == '/') { m->temp = atoi(p); if (neg) m->temp = -m->temp; m->has_temp = true; continue; }
    c = metar_weather(t); if (c > wx) wx = c;
  }
  m->code = wx >= 0 ? wx : sky; m->has_code = m->code >= 0;
  return m->day > 0;
}

// Minutes since the report, given the UTC time; reports of the previous day are fine. -1 when it doesn't add up.
static inline int metar_age(const Metar *m, int utc_day, int utc_minute) {
  int a = utc_minute - m->minute;
  if (m->day != utc_day) a += 1440;                                        // the caller drops old reports, so the month doesn't matter
  return a < -10 || a >= 1440 ? -1 : a < 0 ? 0 : a;
}
