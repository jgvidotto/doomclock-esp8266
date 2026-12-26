// Wi-Fi updater: lets tools/ota.py replace the firmware, the WAD and the menu graphics over the network,
// so the clock doesn't have to be opened to be reflashed.
//
// It only runs in internet mode (Doom and Wi-Fi never share the RAM):
//  - after joining the network the clock listens on UDP port OTA_PORT for a moment. tools/ota.py, when it
//    is running, broadcasts a hello every 0.1 s. The clock opens a TCP server on the same port and answers;
//  - the PC connects and sends parts. Data (menu, WAD) is written straight to its place. The firmware
//    (gzip) goes to the staging area and the ESP8266 bootloader (eboot) unpacks it over the old one at reboot;
//  - every part counts only after its MD5, read back from flash, matches what the PC sent.
// Safety: before any data is overwritten a "busy" flag is saved in its own flash sector, and it is cleared
// only when the PC says everything was sent. While it is set the clock never starts Doom: it stays online
// waiting for the PC. What this can't protect against: losing power while eboot copies the firmware
// (a few seconds), or a new firmware that crashes before reaching internet mode. Both need the serial cable.
//
// Nothing here uses static RAM: Doom runs with less than 1 KB to spare.
#include <Arduino.h>
#include <ESP8266WiFi.h>
#include <WiFiUdp.h>
#include <MD5Builder.h>
#include <eboot_command.h>
#include "flash_layout.h"

extern "C" void info_message_P(PGM_P line1, PGM_P line2);
extern "C" void info_progress(int percent);

#define OTA_PORT 41794
enum { PART_DATA = 1, PART_FIRMWARE = 2, PART_DONE = 3 };

struct OtaState { uint32_t magic, busy, cache_dirty, crc; };
static const uint32_t STATE_MAGIC = 0xD0D07A7Eu;

static uint32_t state_crc(const OtaState &s) { return (s.magic ^ (s.busy * 0x9E3779B1u) ^ (s.cache_dirty * 0x85EBCA77u)) + 0x2545F491u; }
static OtaState state_load() {
  OtaState s; ESP.flashRead(LAYOUT_STATE, (uint32_t *)&s, sizeof s);
  if (s.magic != STATE_MAGIC || s.crc != state_crc(s)) { s.busy = 0; s.cache_dirty = 0; }   // erased or garbage: nothing pending
  return s;
}
static void state_save(uint32_t busy, uint32_t cache_dirty) {
  OtaState s = { STATE_MAGIC, busy, cache_dirty, 0 }; s.crc = state_crc(s);
  ESP.flashEraseSector(LAYOUT_STATE / 4096);
  ESP.flashWrite(LAYOUT_STATE, (uint32_t *)&s, sizeof s);
}

// At boot, before anything else: after a firmware update the engine cache holds the staged image. Erase it.
// Returns whether an update was left unfinished (then Doom must not start).
extern "C" bool ota_boot_check() {
  OtaState s = state_load();
  if (s.cache_dirty) {
    info_message_P(PSTR("Finishing"), PSTR("update..."));
    for (uint32_t a = LAYOUT_CACHE; a < LAYOUT_CACHE_END; a += 4096) { ESP.flashEraseSector(a / 4096); ESP.wdtFeed(); }
    state_save(s.busy, 0);
  }
  return s.busy != 0;
}

static bool recv_exact(WiFiClient &c, uint8_t *p, size_t n) {
  uint32_t t = millis();
  while (n) {
    int a = c.available();
    if (a > 0) {
      int k = c.read(p, n < (size_t)a ? n : (size_t)a);
      if (k > 0) { p += k; n -= k; t = millis(); continue; }
    }
    if (!c.connected() && !c.available()) return false;
    if (millis() - t > 15000) return false;
    delay(1);
  }
  return true;
}

// receives size bytes into flash at addr (sector aligned), then checks the MD5 read back from flash
static bool write_part(WiFiClient &c, uint8_t *buf, uint32_t addr, uint32_t size, const uint8_t *md5) {
  int shown = -1;
  for (uint32_t off = 0; off < size; off += 4096) {
    uint32_t n = size - off < 4096 ? size - off : 4096;
    if (!recv_exact(c, buf, n)) return false;
    if (n < 4096) memset(buf + n, 0xFF, 4096 - n);
    if (!ESP.flashEraseSector((addr + off) / 4096) || !ESP.flashWrite(addr + off, (uint32_t *)buf, 4096)) return false;
    int pct = (uint64_t)(off + n) * 100 / size;
    if (pct / 5 != shown) { shown = pct / 5; info_progress(pct); }
  }
  MD5Builder m; m.begin();
  for (uint32_t off = 0; off < size; off += 4096) {
    uint32_t n = size - off < 4096 ? size - off : 4096;
    if (!ESP.flashRead(addr + off, (uint32_t *)buf, 4096)) return false;
    m.add(buf, n);
  }
  m.calculate(); uint8_t got[16]; m.getBytes(got);
  return memcmp(got, md5, 16) == 0;
}

static void reply(WiFiClient &c, PGM_P msg) { char b[48]; strncpy_P(b, msg, sizeof b - 1); b[sizeof b - 1] = 0; c.print(b); c.print('\n'); }

// one session with the PC. Returns only on failure; on success it reboots.
static void session(WiFiClient &c, bool busy) {
  uint8_t *buf = (uint8_t *)malloc(4096);
  if (!buf) { reply(c, PSTR("ERR out of memory")); return; }
  c.setNoDelay(true);
  c.printf_P(PSTR("DOOMCLOCK 1 layout=%u busy=%d heap=%u\n"), LAYOUT_VERSION, busy ? 1 : 0, ESP.getFreeHeap());
  uint32_t fw_size = 0;
  bool cache_dirty = false;
  for (;;) {
    struct { char magic[4]; uint32_t kind, addr, size; uint8_t md5[16]; } h;
    if (!recv_exact(c, (uint8_t *)&h, sizeof h) || memcmp(h.magic, "DCUP", 4)) break;
    if (h.kind == PART_DONE) {
      if (fw_size) {
        eboot_command cmd; memset(&cmd, 0, sizeof cmd);
        cmd.action = ACTION_COPY_RAW; cmd.args[0] = LAYOUT_STAGE; cmd.args[1] = 0; cmd.args[2] = fw_size;
        eboot_command_write(&cmd);             // eboot copies (and unzips) it to address 0 at the next boot
      }
      state_save(0, cache_dirty ? 1 : 0);
      reply(c, fw_size ? PSTR("OK rebooting into the new firmware") : PSTR("OK rebooting"));
      c.flush(); delay(200); c.stop();
      info_message_P(PSTR("Update done"), fw_size ? PSTR("installing...") : PSTR("restarting..."));
      free(buf);
      ESP.restart();
      for (;;) delay(100);
    }
    bool ok_hdr = h.size > 0 && (h.addr & 0xFFF) == 0;
    if (h.kind == PART_DATA) ok_hdr = ok_hdr && h.addr >= LAYOUT_MENU && h.addr + h.size <= LAYOUT_STATE && h.addr + h.size > h.addr;
    else if (h.kind == PART_FIRMWARE) ok_hdr = ok_hdr && h.size <= LAYOUT_STAGE_END - LAYOUT_STAGE;
    else ok_hdr = false;
    if (!ok_hdr) { reply(c, PSTR("ERR bad part header")); break; }
    if (h.kind == PART_DATA) {
      if (!busy) { state_save(1, cache_dirty ? 1 : 0); busy = true; }    // from here on, Doom waits for a complete update
      info_message_P(PSTR("Updating"), h.addr == LAYOUT_MENU ? PSTR("menu graphics") : PSTR("game data"));
      reply(c, PSTR("GO"));
      if (!write_part(c, buf, h.addr, h.size, h.md5)) { reply(c, PSTR("ERR write or MD5 check failed")); break; }
    } else {
      if (!cache_dirty) { state_save(busy ? 1 : 0, 1); cache_dirty = true; }   // the staging area overlaps the engine cache
      info_message_P(PSTR("Updating"), PSTR("firmware"));
      reply(c, PSTR("GO"));
      if (!write_part(c, buf, LAYOUT_STAGE, h.size, h.md5)) { reply(c, PSTR("ERR write or MD5 check failed")); break; }
      uint8_t b0[4], tail[4];
      ESP.flashRead(LAYOUT_STAGE, b0, 4);
      ESP.flashRead(LAYOUT_STAGE + h.size - 4, tail, 4);
      uint32_t real = (b0[0] == 0x1F && b0[1] == 0x8B) ? (tail[0] | tail[1] << 8 | tail[2] << 16 | (uint32_t)tail[3] << 24) : h.size;
      if (!((b0[0] == 0x1F && b0[1] == 0x8B) || b0[0] == 0xE9) || real > LAYOUT_FW_MAX) { reply(c, PSTR("ERR not a firmware image, or too big")); break; }
      fw_size = h.size;
    }
    reply(c, PSTR("OK"));
  }
  free(buf);
}

// The PC said hello: opens the TCP server, answers and waits for the connection. u is closed.
static void hello(WiFiUDP &u, bool busy) {
  IPAddress pc = u.remoteIP();
  WiFiServer srv(OTA_PORT); srv.begin();            // listen before answering: the PC connects right away
  u.beginPacket(pc, u.remotePort()); u.printf_P(PSTR("DOOMCLOCK!1 busy=%d\n"), busy ? 1 : 0); u.endPacket();
  u.stop();
  Serial.printf_P(PSTR("[ota] PC found at %s\n"), pc.toString().c_str());
  uint32_t t1 = millis();
  while (millis() - t1 < 5000) {
    WiFiClient c = srv.accept();
    if (c) {
      if (c.remoteIP() == pc) { session(c, busy); c.stop(); srv.stop(); Serial.println(F("[ota] session failed")); ESP.restart(); }
      c.stop();
    }
    delay(5);
  }
  srv.stop();
}

#ifdef CLOCK_FACE
// Clock-only builds keep Wi-Fi on: call this often, it returns at once when nobody is calling.
// Besides the updater it answers "DOOMCLOCK?S" (status line) and "DOOMCLOCK?P" (screenshot, see tools/clockshot.py).
// "DOOMCLOCK?D hour minute code temp scene seconds" shows a made-up weather for a while (tools/weatherdemo.py).
extern "C" { int face_demo[6]; uint32_t face_demo_until; }
extern "C" void ota_poll(void (*status)(char *, int), void (*line)(int, uint16_t *)) {
  static WiFiUDP *u = nullptr;
  if (!u) { u = new WiFiUDP; if (!u->begin(OTA_PORT)) { delete u; u = nullptr; return; } }
  if (u->parsePacket() <= 0) return;
  char b[48]; int k = u->read(b, sizeof b - 1); b[k > 0 ? k : 0] = 0;
  if (!strcmp_P(b, PSTR("DOOMCLOCK?1"))) { hello(*u, false); delete u; u = nullptr; }
  else if (!strcmp_P(b, PSTR("DOOMCLOCK?S"))) {
    char t[128]; status(t, sizeof t);
    u->beginPacket(u->remoteIP(), u->remotePort()); u->print(t); u->endPacket();
  } else if (!strncmp_P(b, PSTR("DOOMCLOCK?D "), 12)) {
    int v[6], n = 0; char *p = b + 12, *e;
    while (n < 6) { long q = strtol(p, &e, 10); if (e == p) break; v[n++] = q; p = e; }
    bool ok = n == 6 && v[0] >= 0 && v[0] < 24 && v[1] >= 0 && v[1] < 60 && v[2] >= 0 && v[2] < 100 && v[3] > -100 && v[3] < 100 && v[4] >= 0 && v[4] < 3 && v[5] >= 0 && v[5] <= 600;
    if (ok) { memcpy(face_demo, v, sizeof v); face_demo_until = v[5] ? (millis() + v[5] * 1000) | 1 : 0; }
    u->beginPacket(u->remoteIP(), u->remotePort()); u->print(ok ? F("ok") : F("bad")); u->endPacket();
  } else if (line && !strcmp_P(b, PSTR("DOOMCLOCK?P"))) {
    IPAddress ip = u->remoteIP(); int port = u->remotePort(); uint16_t px[241];
    for (int y = 0; y < 240; y++) {
      px[0] = y; line(y, px + 1);
      u->beginPacket(ip, port); u->write((const uint8_t *)px, sizeof px); u->endPacket(); delay(2);
    }
  }
}
#endif

// Called in internet mode with Wi-Fi connected. Waits window_ms for the PC (0 = forever).
// Returns if the PC didn't show up or the session failed; on success the clock reboots.
extern "C" void ota_listen(uint32_t window_ms, bool busy) {
  WiFiUDP u;
  if (!u.begin(OTA_PORT)) return;
  uint32_t t0 = millis();
  while (window_ms == 0 || millis() - t0 < window_ms) {
    if (u.parsePacket() > 0) {
      char b[16]; int k = u.read(b, sizeof b - 1); b[k > 0 ? k : 0] = 0;
      if (!strcmp_P(b, PSTR("DOOMCLOCK?1"))) {
        hello(u, busy);
        return;
      }
    }
    delay(5);
  }
  u.stop();
}
