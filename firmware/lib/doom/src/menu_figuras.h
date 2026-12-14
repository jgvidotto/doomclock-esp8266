// Gerado por mkmenu.py: figuras do menu do Doom na resolucao da tela, gravadas na flash em MENU_PHYS.
#pragma once
#include <stdint.h>
#define MENU_PHYS 0x3A0000u
enum {
  MI_DOOM,
  MI_NGAME,
  MI_OPTION,
  MI_LOADG,
  MI_SAVEG,
  MI_EPISOD,
  MI_EPI1,
  MI_EPI2,
  MI_EPI3,
  MI_NEWG,
  MI_SKILL,
  MI_JKILL,
  MI_ROUGH,
  MI_HURT,
  MI_ULTRA,
  MI_NMARE,
  MI_OPTTTL,
  MI_ENDGAM,
  MI_MESSG,
  MI_ARUN,
  MI_GAMMA,
  MI_SVOL,
  MI_MSGON,
  MI_MSGOFF,
  MI_SKULL1,
  MI_SKULL2,
  MI_COUNT
};
typedef struct { uint16_t w, h; uint32_t off; } menu_fig_t;
extern const menu_fig_t menu_figs[MI_COUNT];
extern const char menu_fig_names[MI_COUNT][9];
#ifdef MENU_FIGURAS_IMPL
const char menu_fig_names[MI_COUNT][9] = { "M_DOOM", "M_NGAME", "M_OPTION", "M_LOADG", "M_SAVEG", "M_EPISOD", "M_EPI1", "M_EPI2", "M_EPI3", "M_NEWG", "M_SKILL", "M_JKILL", "M_ROUGH", "M_HURT", "M_ULTRA", "M_NMARE", "M_OPTTTL", "M_ENDGAM", "M_MESSG", "M_ARUN", "M_GAMMA", "M_SVOL", "M_MSGON", "M_MSGOFF", "M_SKULL1", "M_SKULL2" };
const menu_fig_t menu_figs[MI_COUNT] = {
  { 123, 60, 0x00000 },  // M_DOOM
  { 110, 15, 0x03A20 },  // M_NGAME
  { 92, 15, 0x04704 },  // M_OPTION
  { 125, 15, 0x051CC },  // M_LOADG
  { 125, 15, 0x06090 },  // M_SAVEG
  { 173, 15, 0x06F54 },  // M_EPISOD
  { 208, 12, 0x083B8 },  // M_EPI1
  { 180, 12, 0x09738 },  // M_EPI2
  { 71, 12, 0x0A818 },  // M_EPI3
  { 121, 15, 0x0AED8 },  // M_NEWG
  { 236, 15, 0x0BD24 },  // M_SKILL
  { 206, 13, 0x0D8CC },  // M_JKILL
  { 208, 13, 0x0EDB8 },  // M_ROUGH
  { 154, 13, 0x102D8 },  // M_HURT
  { 167, 13, 0x1127C },  // M_ULTRA
  { 104, 16, 0x1238C },  // M_NMARE
  { 100, 15, 0x1308C },  // M_OPTTTL
  { 113, 15, 0x13C44 },  // M_ENDGAM
  { 118, 15, 0x149A0 },  // M_MESSG
  { 145, 15, 0x15774 },  // M_ARUN
  { 157, 15, 0x16890 },  // M_GAMMA
  { 168, 15, 0x17B14 },  // M_SVOL
  { 32, 12, 0x18EC4 },  // M_MSGON
  { 39, 12, 0x191C4 },  // M_MSGOFF
  { 20, 19, 0x19584 },  // M_SKULL1
  { 20, 19, 0x1987C },  // M_SKULL2
};
#endif
