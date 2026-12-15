// Flash map of the clock (4 MB). Shared by the engine platform layer, the Wi-Fi updater and tools/.
// If you change it, also change tools/flash.py, tools/ota.py and MENU_PHYS in tools/mkmenu.py.
//
//   0x000000  firmware (up to 640 KB)
//   0x0A0000  engine data cache (384 KB, must stay in the first MB: it is read through the memory map)
//   0x100000  spare (256 KB)
//   0x140000  menu graphics (up to 128 KB)
//   0x160000  WAD: [size][WAD] (up to 2664 KB)
//   0x3FA000  updater state (one sector)
//   0x3FB000  SDK: eeprom, RF calibration, Wi-Fi settings (never touched)
//
// Over-the-air firmware updates are staged in cache + spare (0x0A0000..0x13FFFF, 640 KB): the cache is
// only scratch space for the engine, so it can be overwritten and is erased again after the update.
#pragma once

#define LAYOUT_VERSION    1u
#define LAYOUT_FW_MAX     0x0A0000u
#define LAYOUT_CACHE      0x0A0000u
#define LAYOUT_CACHE_END  0x100000u
#define LAYOUT_STAGE      0x0A0000u
#define LAYOUT_STAGE_END  0x140000u
#define LAYOUT_MENU       0x140000u
#define LAYOUT_WAD        0x160000u
#define LAYOUT_STATE      0x3FA000u
