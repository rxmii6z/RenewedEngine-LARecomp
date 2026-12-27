// The car as the game's adapter pushes it (no gearbox: synthGear -1, shiftCount 0): it is heard, stays finite, and has
// none of the gearbox's sounds a RenewedEngine car has with the same revs.
#include <atomic>
#include <cmath>
#include <cstdio>
#include <thread>
#include <vector>

#include "audio.h"
#include "catalog.h"

static std::atomic<double> g_now{1};
namespace re { double AudioNow() { return g_now; } }

static void NoLog(const char*, ...) {}

static double Play(int prof, bool box, double* clicks) {
  static uintptr_t key = 100;
  key++;
  double sum = 0, peak = 0;
  *clicks = 0;
  std::vector<float> b(2 * re::kAudioBlock * 4);
  double lp = 0;
  for (int i = 0; i < 300; i++) {  // 3 s, a gear change at 1.5 s
    re::EngineFrame f;
    f.key = key, f.active = true, f.profile = prof, f.rpm = 3500, f.throttle = 0.15, f.load = 0.1, f.speed = 20, f.pedal = 0.15;
    f.synthGear = box ? 3 : -1;
    f.outRev = 40;
    f.shiftKind = 2;
    f.shiftCount = box && i >= 150 ? 1 : 0;
    f.pose.exterior = false;
    re::AudioPush(f);
    g_now = g_now + 0.01;
    re::AudioRender(b.data(), 4);
    for (size_t k = 0; k < b.size(); k += 2) {
      if (!std::isfinite(b[k])) return -1;
      if (i > 100) sum += b[k] * b[k], peak = std::max(peak, std::fabs(double(b[k])));
      lp += (b[k] - lp) * 0.3;  // what is above ~2.7 kHz: the synchro's ring
      if (i >= 150 && i < 190) *clicks += (b[k] - lp) * (b[k] - lp);
    }
  }
  *clicks = std::sqrt(*clicks / (40 * 480));
  return std::sqrt(sum / (199 * 480));
}

int main(int c, char** v) {
  if (c < 2) return 2;
  static re::Catalog cat = re::LoadCatalog(v[1], {}, {}, &NoLog);
  if (!cat.vehicles.count("vp_nsn_240sx_98")) return puts("no car"), 1;
  re::AudioSetup(&cat.profiles, {}, 0.6, 48000);
  std::thread([] { re::AudioBuildLoop(); }).detach();
  const int prof = cat.vehicles.at("vp_nsn_240sx_98").stock;
  re::AudioPrepare({prof});
  std::this_thread::sleep_for(std::chrono::seconds(3));
  double with, without;
  const double a = Play(prof, true, &with), b = Play(prof, false, &without);
  printf("engine level: %.4f with RenewedEngine's gearbox, %.4f without; highs at the gear change %.5f, %.5f\n", a, b, with, without);
  const bool ok = a > 0.001 && b > 0.001 && without < with;
  puts(ok ? "ok" : "FAILED");
  fflush(stdout);
  _Exit(ok ? 0 : 1);
}
