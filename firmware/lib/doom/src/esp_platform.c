/* Camada de plataforma do MG21DOOM para o relogio (ESP8266). */
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include "doomdef.h"
#include "d_main.h"
#include "d_event.h"
#include "i_video.h"
#include "i_system.h"
#include "z_zone.h"
#include "global_data.h"
#include "r_draw.h"
#include "w_wad.h"
#include "pwm_audio.h"
#include "i_memory.h"
#include "spiFlashDual.h"
#include "g_game.h"
#define MENU_FIGURAS_IMPL
#include "menu_figuras.h"
#include "p_mobj.h"
#include "d_player.h"
#include <c_types.h>
#include <spi_flash.h>

void glue_log(const char *s, int n); void glue_wdt(void); uint32_t glue_micros(void); uint32_t glue_free_heap(void);
void glue_lcd_window(int x0, int y0, int x1, int y1); void glue_lcd_write(const uint8_t *buf, int n);
void esp_switch_stack(void (*fn)(void), void *top);
extern void InitGlobals(void);
extern int pc_zone_peak(void);
extern char _irom0_text_end;

/* ---- mapa da flash (4 MB) ----
   0x000000 firmware (ate 640 KB) | 0x0A0000..0x0FFFFF cache de dados do motor (mapeada em 0x402A0000)
   0x100000..        WAD: [tamanho][WAD]  | 0x3FA000 save (sem uso) | 0x3FB000.. SDK */
#define WAD_PHYS        0x100000u
#define CACHE_PHYS      0x0A0000u
uint32_t esp_flash_cache_base = 0x40200000u + CACHE_PHYS;
uint32_t esp_flash_cache_size = 0x100000u - CACHE_PHYS;

unsigned esp_visplane_steals = 0;   /* visplanes reaproveitados por falta de zona (r_fast_stuff.c) */

/* ---- log ---- */
static int log_on = 1, log_until = 100;
int doom_printf(const char *fmt, ...) {
  if (!log_on) return 0;
  char b[160]; va_list ap; va_start(ap, fmt); int n = vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
  if (n > (int)sizeof b - 1) n = sizeof b - 1;
  if (n > 0) glue_log(b, n);
  return n;
}
static void logf_force(const char *fmt, ...) {
  char b[200]; va_list ap; va_start(ap, fmt); int n = vsnprintf(b, sizeof b, fmt, ap); va_end(ap);
  if (n > (int)sizeof b - 1) n = sizeof b - 1; glue_log(b, n);
}

/* ---- leitura do WAD ("flash externa" do MG21) ---- */
uint32_t esp_rb_addr = 0x80000000u, esp_cur = 0;   /* longe de qualquer cursor: forca a 1a leitura */
uint8_t esp_rb[ESP_RB_SIZE] __attribute__((aligned(4)));
static uint32_t wad_reads = 0;
void esp_rb_fill(uint32_t addr) {
  uint32_t a = addr & ~3u;
  spi_flash_read(WAD_PHYS + a, (uint32_t *)esp_rb, ESP_RB_SIZE);
  esp_rb_addr = a; wad_reads++;
  if ((wad_reads & 255) == 0) glue_wdt();
}
uint32_t setSpiFlashAddressDualContinuousRead(uint32_t address) { esp_cur = address & 0x0FFFFFFFu; return address; }
void *spiFlashGetDataDual(void *dest, int len) {
  uint8_t *d = (uint8_t *)dest;
  while (len > 0) {
    if (len >= 64 && !(esp_cur & 3) && !((uint32_t)d & 3)) {
      int n = len & ~63;
      spi_flash_read(WAD_PHYS + esp_cur, (uint32_t *)d, n);
      d += n; esp_cur += n; len -= n; continue;
    }
    uint32_t o = esp_cur - esp_rb_addr;
    if (o >= ESP_RB_SIZE) { esp_rb_fill(esp_cur); o = esp_cur - esp_rb_addr; }
    int n = ESP_RB_SIZE - o; if (n > len) n = len;
    memcpy(d, esp_rb + o, n); d += n; esp_cur += n; len -= n;
  }
  return dest;
}
uint32_t spiFlashSetAddress(uint32_t a) { return setSpiFlashAddressDualContinuousRead(a); }
void *spiFlashGetData(void *d, unsigned int l) { return spiFlashGetDataDual(d, l); }

/* ---- flash "interna": area de cache mapeada, gravada pelo motor ---- */
static uint32_t flash_erases = 0, flash_words = 0, flash_bad = 0;
void esp_flash_erase_block(uint32_t addr) {
  uint32_t phys = addr - 0x40200000u;
  if (phys < CACHE_PHYS || phys >= 0x100000u) { logf_force("[doom] erase fora da area 0x%08x\n", addr); while (1); }
  spi_flash_erase_sector(phys / 4096); spi_flash_erase_sector(phys / 4096 + 1);
  flash_erases++; glue_wdt();
}
void esp_flash_program_word(uint32_t addr, uint32_t word) {
  uint32_t phys = addr - 0x40200000u;
  if (phys < CACHE_PHYS || phys >= 0x100000u) { logf_force("[doom] escrita fora da area 0x%08x\n", addr); while (1); }
  uint32_t w = word;
  spi_flash_write(phys, &w, 4);
  flash_words++;
  if (*(volatile uint32_t *)addr != word && flash_bad++ < 5) logf_force("[doom] flash leu 0x%08x apos gravar 0x%08x em 0x%08x\n", *(volatile uint32_t *)addr, word, addr);
  if ((flash_words & 1023) == 0) glue_wdt();
}

/* ---- pilha grande para a logica do jogo (como no original) ---- */
uint8_t displayBuffer[DISPLAY_BLOCK_ROWS * SCREENWIDTH_PHYSICAL] __attribute__((aligned(16)));
void esp_run_on_big_stack(void (*fn)(void)) { esp_switch_stack(fn, displayBuffer + sizeof(displayBuffer) - 16); }

/* ---- audio: desligado ---- */
int16_t *audioBuffer; soundChannel_t soundChannels[MAX_CHANNELS];
void initPwmAudio(void) {} void updateSound(void) {} void muteSound(void) {}

/* ---- tempo ---- */
static uint32_t us_last = 0; static uint64_t us_total = 0;
static uint64_t now_us(void) { uint32_t u = glue_micros(); us_total += (uint32_t)(u - us_last); us_last = u; return us_total; }
unsigned int I_GetTimeDeciMicrosecs(void) { return (unsigned int)(now_us() * 10); }
unsigned int I_GetTime(void) { glue_wdt(); return (unsigned int)(now_us() * TICRATE / 1000000ULL); }
void I_Init(void) { if (!(nomusicparm && nosfxparm)) I_InitSound(); }

/* ---- entrada ----
   Controle pela serial: o PC manda pacotes de 3 bytes com as teclas apertadas (bits = KEYD_*):
   0x80 | bits 0-6, bits 7-13, bits 14-15 + (bit 2 = esconder hora e clima).
   Sem pacote nenhum desde o boot: jogador automatico. */
int glue_serial_read(void);
void info_tick(int hide, int ctrl_age_s);
static int frames = 0;
static int manual = 0, info_hide = 0;
static uint16_t manual_keys = 0;
static uint32_t last_pkt_us = 0;
uint8_t keysDown(void) { return 0; }
static void read_serial_keys(void) {
  static int st = 0, b1 = 0, b2 = 0; int c;
  while ((c = glue_serial_read()) >= 0) {
    if (c & 0x80) { b1 = c & 0x7F; st = 1; }
    else if (st == 1) { b2 = c; st = 2; }
    else if (st == 2) {
      manual_keys = (uint16_t)(b1 | (b2 << 7) | ((c & 3) << 14)); info_hide = (c >> 2) & 1;
      st = 0; manual = 1; last_pkt_us = glue_micros();
    }
  }
  if (manual && glue_micros() - last_pkt_us > 1500000u) manual_keys = 0;   /* PC parou de mandar: solta tudo */
  if (manual && glue_micros() - last_pkt_us > 5000000u) info_hide = 0;     /* programa fechado: hora e clima voltam */
}
/* ---- modo enfeite (sem controle conectado) ----
   Comeca sozinho uma fase, joga com invencibilidade, nunca fica parado:
   se nao sai do lugar, vira e aperta "usar" (abre portas); a cada 4 minutos recomeca a fase.
   Menus abertos sao fechados e telas de fim de fase sao passadas. */
#ifndef ATTRACT_LEVEL_MS
#define ATTRACT_LEVEL_MS (4u * 60 * 1000)   /* troca de fase a cada 4 min */
#endif
/* So o E1M1 cabe na RAM: o E1M3 pede ~53 KB de zona na carga (medido no simulador), o relogio tem ~30 KB.
   O modo enfeite recomeca o E1M1 a cada 4 min, para a cena nunca ficar parada. */
static const uint8_t attract_maps[] = { 1 };
#define ATTRACT_NMAPS (sizeof attract_maps / sizeof attract_maps[0])
static int attract_god = 0;
static uint32_t rnd_state = 0x1234567u;
static uint32_t rnd(void) { rnd_state = rnd_state * 1103515245u + 12345u; return rnd_state >> 16; }
static void attract_leave(void) {
  if (attract_god && _g->gamestate == GS_LEVEL) _g->player.cheats &= ~CF_GODMODE;
  attract_god = 0;
}
static void attract_start(int idx) {
  if (_g->gameaction != ga_nothing) return;
  G_DeferedInitNew(sk_medium, 1, attract_maps[idx % ATTRACT_NMAPS]);
}
static uint16_t attract_keys(void) {
  static uint32_t t_state = 0, t_level = 0, t_check = 0, t_turn_end = 0, t_wiggle = 0;
  static int map_idx = 0, turn_dir = 0, was_level = 0;
  static fixed_t lx = 0, ly = 0;
  uint32_t now = glue_micros() / 1000;          /* ms */
  uint16_t k = 0;
  if (!t_state) t_state = now;
  if (_g->menuactive) { if ((now / 300) % 2) k |= 1 << KEYD_MENU; return k; }   /* fecha o menu */
  if (_g->gamestate != GS_LEVEL || !_g->player.mo) {
    was_level = 0;
    if (_g->gamestate == GS_DEMOSCREEN) { if (now - t_state > 4000) { attract_start(map_idx); t_state = now; } }
    else if ((now / 400) % 2) k |= 1 << KEYD_FIRE;      /* passa a tela de fim de fase */
    return k;
  }
  if (!was_level) { was_level = 1; t_level = now; t_check = now; t_turn_end = 0; lx = _g->player.mo->x; ly = _g->player.mo->y;
                    for (unsigned i = 0; i < ATTRACT_NMAPS; i++) if (attract_maps[i] == _g->gamemap) map_idx = i; }
  _g->player.cheats |= CF_GODMODE; attract_god = 1;
  if (_g->player.playerstate == PST_DEAD) { if ((now / 500) % 2) k |= 1 << KEYD_USE; return k; }
  if (now - t_level > ATTRACT_LEVEL_MS) { map_idx = (map_idx + 1) % ATTRACT_NMAPS; logf_force("[doom] enfeite: recomecando E1M%d\n", attract_maps[map_idx]); log_on = 1; log_until = frames + 60; attract_start(map_idx); t_level = now; }
  if (now - t_check > 1200) {                   /* andou menos de 24 unidades em 1,2 s: travado */
    fixed_t dx = _g->player.mo->x - lx, dy = _g->player.mo->y - ly;
    if (dx < 0) dx = -dx; if (dy < 0) dy = -dy;
    if (dx + dy < 24 * FRACUNIT && now > t_turn_end) { turn_dir = (rnd() & 1) ? KEYD_LEFT : KEYD_RIGHT; t_turn_end = now + 300 + rnd() % 700; }
    lx = _g->player.mo->x; ly = _g->player.mo->y; t_check = now;
  }
  if (now - t_wiggle > 3000) { t_wiggle = now; if (rnd() % 3 == 0 && now > t_turn_end) { turn_dir = (rnd() & 1) ? KEYD_LEFT : KEYD_RIGHT; t_turn_end = now + 150 + rnd() % 400; } }
  if (now < t_turn_end) { k |= 1 << turn_dir; k |= 1 << KEYD_USE; }
  else k |= 1 << KEYD_UP;
  if ((now / 700) % 3 == 0) k |= 1 << KEYD_FIRE;
  return k;
}

void I_StartTic(void) {
  static uint16_t old = 0; uint16_t k = 0;
  read_serial_keys();
  if (manual) { k = manual_keys; attract_leave(); }
  else k = attract_keys();
  uint16_t ch = old ^ k; event_t ev;
  for (int i = 0; i < NUMKEYS; i++) if ((ch >> i) & 1) { ev.type = ((k >> i) & 1) ? ev_keydown : ev_keyup; ev.data1 = i; D_PostEvent(&ev); }
  old = k;
}

/* ---- video: 160x128 indexado -> 240x192 RGB565 (escala 1,5) centrado na tela 240x240 ---- */
static uint16_t pal565[256];
static int cur_pal = -1;
static uint8_t line[240] __attribute__((aligned(4)));   /* meia linha da tela */
static uint32_t t_frame = 0, t_push = 0;
boolean I_StartDisplay(void) { _g->screens[0].data = displayBuffer; drawvars.byte_topleft = displayBuffer; return true; }
void I_SetPalette(int pal) { _g->newpal = pal; }
static inline uint8_t flash_u8(const uint8_t *p) { uint32_t a = (uint32_t)p; return (*(const uint32_t *)(a & ~3u)) >> ((a & 3) * 8); }
static void build_palette(int pal) {
  const uint8_t *src = (const uint8_t *)p_wad_immutable_flash_data->palette_lump + pal * 768;
  for (int i = 0; i < 256; i++) {
    uint8_t r = flash_u8(src + 3 * i), g = flash_u8(src + 3 * i + 1), b = flash_u8(src + 3 * i + 2);
    uint16_t c = ((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3);
    pal565[i] = (c >> 8) | (c << 8);        /* ja na ordem de bytes do SPI */
  }
  cur_pal = pal;
}
/* ---- camada de texto ----
   O motor desenha em 160x128 e os textos do menu perdem metade das colunas. Os menus mandam o texto para ca
   (esp_ovl_set) e ele e desenhado com a fonte 10x18 direto na resolucao da tela (area do Doom: 240x192),
   numa caixa preta. As entradas valem por um quadro. */
#define OVL_SLOTS 12
#define OVL_CHARS 24
uint16_t glue_font_row(int ch, int row);
static struct { int16_t x, y; uint8_t n, color; int8_t img; char s[OVL_CHARS]; } ovl[OVL_SLOTS];   /* img >= 0: figura do menu */
static uint8_t ovl_used = 0;
static const uint16_t ovl_colors[] = {   /* RGB565 ja com bytes trocados para o SPI */
  0xFFFF,                                  /* branco */
  0xE0FF,                                  /* amarelo (item escolhido) */
  0x00FC,                                  /* laranja-avermelhado (titulo) */
  0x18C6,                                  /* cinza */
};
void esp_ovl_set(int slot, int x, int y, const char *str, int color) {
  if (slot < 0 || slot >= OVL_SLOTS) return;
  int n = 0; while (n < OVL_CHARS && str[n]) { ovl[slot].s[n] = str[n]; n++; }
  if (x < 0) x = (240 - n * 10) / 2;     /* x < 0: centralizado */
  ovl[slot].x = x; ovl[slot].y = y; ovl[slot].n = n; ovl[slot].color = color; ovl[slot].img = -1;
  ovl_used = 1;
}
/* figura do menu (menu_figuras.bin na flash): x par, linhas com numero par de pixels, 0x0000 = transparente */
void esp_ovl_img(int slot, int x, int y, int img) {
  if (slot < 0 || slot >= OVL_SLOTS || img < 0 || img >= MI_COUNT) return;
  ovl[slot].x = x & ~1; ovl[slot].y = y; ovl[slot].img = img; ovl[slot].n = 1; ovl_used = 1;
}
static void ovl_compose_img(uint16_t *l, int dy, int xh, int k) {
  const menu_fig_t *f = &menu_figs[ovl[k].img];
  int w = f->w, h = f->h, stride = (w + 1) & ~1;
  int r = dy - ovl[k].y; if (r < 0 || r >= h) return;
  int a = ovl[k].x > xh ? ovl[k].x : xh, b = ovl[k].x + stride < xh + 120 ? ovl[k].x + stride : xh + 120;
  uint32_t buf[16];
  while (a < b) {
    int n = b - a > 32 ? 32 : b - a;           /* n e par */
    spi_flash_read(MENU_PHYS + f->off + (uint32_t)(r * stride + (a - ovl[k].x)) * 2, buf, n * 2);
    const uint16_t *px = (const uint16_t *)buf;
    for (int i = 0; i < n; i++) if (px[i]) l[a - xh + i] = px[i];
    a += n;
  }
}
static void ovl_compose(uint16_t *l, int dy, int xh) {   /* meia linha: pixels xh..xh+119 */
  for (int k = 0; k < OVL_SLOTS; k++) {
    if (!ovl[k].n) continue;
    if (ovl[k].img >= 0) { ovl_compose_img(l, dy, xh, k); continue; }
    int r = dy - ovl[k].y; if (r < -2 || r > 19) continue;          /* caixa com 2 px de margem em cima/embaixo */
    int x0 = ovl[k].x - 3, x1 = ovl[k].x + ovl[k].n * 10 + 3;
    uint16_t fg = ovl_colors[ovl[k].color];
    for (int x = x0 < xh ? xh : x0; x < x1 && x < xh + 120; x++) {
      uint16_t px = 0;
      int cx = x - ovl[k].x;
      if (r >= 0 && r < 18 && cx >= 0 && cx < ovl[k].n * 10) {
        uint16_t bits = glue_font_row((uint8_t)ovl[k].s[cx / 10], r);
        if (bits >> (cx % 10) & 1) px = fg;
      }
      l[x - xh] = px;
    }
  }
}

void I_FinishUpdateBlock(void) {
  uint32_t t0 = glue_micros();
  if (cur_pal != _g->newpal) build_palette(_g->newpal);
  int dy0 = (draw_starty * 3 + 1) / 2, dy1 = (3 * (draw_stopy + 1) - 1) / 2;
  glue_lcd_window(0, 24 + dy0, 239, 24 + dy1);
  uint16_t *l = (uint16_t *)line;
  for (int dy = dy0; dy <= dy1; dy++) {
    const uint8_t *row = displayBuffer + ((dy * 2) / 3 - draw_starty) * SCREENWIDTH_PHYSICAL;
    for (int h = 0; h < 2; h++) {
      const uint8_t *r = row + h * 80;
      for (int x = 0, sx = 0; x < 120; x += 3, sx += 2) { uint16_t a = pal565[r[sx]]; l[x] = a; l[x + 1] = a; l[x + 2] = pal565[r[sx + 1]]; }
      if (ovl_used) ovl_compose(l, dy, h * 120);
      glue_lcd_write(line, 240);
    }
  }
  t_push += glue_micros() - t0;
  glue_wdt();
  if (draw_stopy >= 127) {
    frames++;
    if (ovl_used) { for (int k = 0; k < OVL_SLOTS; k++) ovl[k].n = 0; ovl_used = 0; }   /* menus redesenham a cada quadro */
    info_tick(info_hide, manual ? (int)((glue_micros() - last_pkt_us) / 1000000u) : -1);
    if (frames == log_until) log_on = 0;       /* para de logar depois de entrar no jogo (religa na troca de fase) */
    if (frames % 100 == 0) {
      uint32_t t = glue_micros(); uint32_t dt = t - t_frame; t_frame = t;
      logf_force("[doom] quadro %d, E1M%d: %u.%02u fps (tela %u%%), zona pico %d, heap %u, wad %u leituras, flash %u apagadas %u palavras %u erros, visplanes reaproveitados %u\n",
        frames, _g->gamemap, (unsigned)(100000000ULL / dt), (unsigned)(10000000000ULL / dt % 100), (unsigned)(100ULL * t_push / dt), pc_zone_peak(), glue_free_heap(), wad_reads, flash_erases, flash_words, flash_bad, esp_visplane_steals);
      t_push = 0;
    }
  }
}

extern unsigned esp_zone_size;
void I_Error_Hook(void) { log_on = 1; }
void glue_restart_to_doom(void);
void esp_fatal(void) {
  log_on = 1;
  logf_force("\n[doom] erro fatal no motor (zona pico %d de %u), chamado de %p, reiniciando direto no Doom\n", pc_zone_peak(), esp_zone_size, __builtin_return_address(0));
  glue_restart_to_doom();
  while (1) glue_wdt();
}

void doom_main_entry(void) {
  logf_force("[doom] firmware termina em %p, cache de dados em 0x%08x (%u KB)\n", &_irom0_text_end, esp_flash_cache_base, esp_flash_cache_size / 1024);
  if ((uint32_t)&_irom0_text_end > esp_flash_cache_base) { logf_force("[doom] ERRO: firmware invade a area de cache\n"); while (1) glue_wdt(); }
  uint32_t len; spi_flash_read(WAD_PHYS, &len, 4);
  logf_force("[doom] WAD %u bytes, heap livre %u\n", len, glue_free_heap());
  if (len > 0x2FA000) { logf_force("[doom] ERRO: WAD nao gravado\n"); while (1) glue_wdt(); }
  /* zona na heap: no modo internet essa RAM fica para o Wi-Fi. Ate 30 KB, deixando ~768 B livres para o sistema. */
  extern uint8_t *staticZone; extern unsigned esp_zone_size; extern void *glue_alloc(unsigned); extern uint32_t glue_max_block(void);
  unsigned zs = MAX_STATIC_ZONE, blk = glue_max_block();
  if (blk < zs + 768) zs = (blk - 768) & ~63u;
  staticZone = glue_alloc(zs); esp_zone_size = zs;
  logf_force("[doom] zona %u bytes (maior bloco livre era %u)\n", zs, blk);
  if (!staticZone || zs < 26 * 1024) { logf_force("[doom] ERRO: sem RAM para a zona\n"); while (1) glue_wdt(); }
  Z_Init(); InitGlobals();
  logf_force("[doom] zona e globais ok, heap livre %u\n", glue_free_heap());
  D_DoomMain();
}
