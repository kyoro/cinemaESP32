// Runs the firmware's renderer on a computer and writes PPM frames.
//   sim <show> <start seconds> <frames> <step seconds> <output prefix> [tap x y]
// Environment: DT = seconds per frame (default .07, what the device does), FULL=1 = no interlacing, SEED, ASSETS,
// PLAY=1 = go on to the next show like the device; otherwise the show stays, and a short shot starts again
#include "cinema/core.h"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <vector>
namespace cinema {
void *plat_fast(size_t n) {
  n = (n + 63) & ~63;
  return memset(aligned_alloc(64, n), 0, n);
}
void *plat_big(size_t n) { return plat_fast(n); }
void plat_parallel(int n, void (*fn)(int, int)) {
  for (int i = 0; i < n; i++) fn(i, i & 1);
}
uint32_t plat_us() { return std::chrono::duration_cast<std::chrono::microseconds>(std::chrono::steady_clock::now().time_since_epoch()).count(); }
} // namespace cinema
using namespace cinema;
static const char *env_or(const char *k, const char *d) {
  const char *v = getenv(k);
  return v ? v : d;
}
int main(int c, char **v) {
  const bool list = c == 2 && !strcmp(v[1], "list");
  if (c < 6 && !list) {
    fprintf(stderr, "sim <show> <start> <frames> <step> <prefix> [tapx tapy]\n");
    return 2;
  }
  FILE *f = fopen(env_or("ASSETS", "build/assets.bin"), "rb");
  if (!f) {
    perror("assets");
    return 1;
  }
  fseek(f, 0, SEEK_END);
  const size_t n = ftell(f);
  rewind(f);
  uint8_t *a = (uint8_t *)aligned_alloc(4096, (n + 4095) & ~4095);
  if (fread(a, 1, n, f) != n) return 1;
  fclose(f);
  engine_interlace(!getenv("FULL"));
  const ShowList L = cinema_shows();
  if (!engine_init(a, L)) {
    fprintf(stderr, "ERROR: the assets do not match the list of shows\n");
    return 1;
  }
  if (list) {
    for (int i = 0; i < engine_shows().n; i++) {
      const Show &w = engine_shows().show[i];
      w.shot ? printf("%s.%d\n", w.pack, w.shot) : puts(w.pack);
    }
    return 0;
  }
  const int show = atoi(v[1]), frames = atoi(v[3]);
  const float start = atof(v[2]), step = atof(v[4]), dt = atof(env_or("DT", ".07"));
  const bool tap = c > 7;
  if (show < 0 || show >= engine_shows().n) return 2;
  std::vector<uint16_t> fb(SW * SH), pv(SW * SH);
  g_rng.s = atoi(env_or("SEED", "1234"));
  engine_goto(show);
  engine_hold(!getenv("PLAY"));
  Input in{};
  float t = 0;
  for (int k = 0; k < frames;) {
    in.down = tap && t > start - 1.2f && t < start - 1.05f;
    if (tap) {
      in.x = atof(v[6]);
      in.y = atof(v[7]);
    }
    std::swap(fb, pv);
    memset(g_work, 0, sizeof g_work);
    engine_frame(dt, fb.data(), pv.data(), in);
    t += dt;
    if (t < start + k * step) continue;
    char nm[512];
    snprintf(nm, sizeof nm, "%s%02d.ppm", v[5], k);
    FILE *o = fopen(nm, "wb");
    if (!o) {
      perror(nm);
      return 1;
    }
    fprintf(o, "P6 %d %d 255\n", SW, SH);
    for (int y = 0; y < SH; y++)
      for (int x = 0; x < SW; x++) {
        uint16_t q = fb[x * SH + y];
        q = q >> 8 | q << 8;
        const uint8_t p[3] = {(uint8_t)((q >> 11) * 255 / 31), (uint8_t)((q >> 5 & 63) * 255 / 63), (uint8_t)((q & 31) * 255 / 31)};
        fwrite(p, 1, 3, o);
      }
    fclose(o);
    printf("@{\"type\":\"frame\",\"file\":\"%s\",\"show\":%d,\"t\":%.2f,\"splats\":%d,\"tris\":%d,\"work\":[", nm, show, t, g_stats.splats,
           g_stats.tris);
    for (int i = 0; i < NWORK; i++) printf("%s%llu", i ? "," : "", (unsigned long long)g_work[i]);
    printf("]}\n");
    k++;
  }
}
