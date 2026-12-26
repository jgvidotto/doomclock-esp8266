// PC preview of the cyberpunk face: writes raw RGB24 240x240 frames to stdout.
//   g++ -O2 -Ifirmware/src tools/cyber_preview.cpp firmware/src/cyber.cpp -o cyber_preview
//   [SCENE=0|1|2] ./cyber_preview HOUR MIN CODE TEMP "Clear sky" FRAMES FPS START_SECOND | ffmpeg -f rawvideo -pix_fmt rgb24 -s 240x240 -r FPS -i - out.mp4
#include "cyber.h"
#include <cstdio>
#include <cstdlib>
int main(int, char **a) {
  int h = atoi(a[1]), m = atoi(a[2]), code = atoi(a[3]), temp = atoi(a[4]), n = atoi(a[6]), fps = atoi(a[7]), s0 = atoi(a[8]);
  if (!cyber_begin(20771) || !show_start()) return 1;
  int scene = getenv("SCENE") ? atoi(getenv("SCENE")) : 0;
  for (int f = 0; f < n; f++) {
    uint32_t ms = 10000 + f * 1000 / fps, t = s0 * 1000 + f * 1000 / fps, mm = m + t / 60000;
    CyberInfo in = { true, true, (int)(h + mm / 60) % 24, (int)mm % 60, 1, 25, 12, t % 60000, temp, code, a[5] };
    show_scene(scene, ms); cyber_frame(in, ms); show_update(ms);
    for (int y = 0; y < 240; y++) {
      uint16_t l[240]; cyber_line(y, l); unsigned char o[720];
      for (int x = 0; x < 240; x++) { uint16_t v = l[x] >> 8 | l[x] << 8; o[x*3] = (v >> 11) * 255 / 31; o[x*3+1] = (v >> 5 & 63) * 255 / 63; o[x*3+2] = (v & 31) * 255 / 31; }
      fwrite(o, 1, 720, stdout);
    }
  }
}
