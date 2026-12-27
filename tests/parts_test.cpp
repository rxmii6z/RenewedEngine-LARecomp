// Every part alone, then many sets of parts: the engine pulls from 2000 rpm to the limiter, lifts, and idles. Prints its
// levels and its tone against the stock engine's. PartsTest <pack folder> [<share> <shares>]: a share of the sets.
// PartsTest <pack folder> wav <levels> <file>: one set to listen to. Levels: exhaust, headers, intake, turbo, engine, chip,
// tailpipe, such as 2220200.
#include <atomic>
#include <cmath>
#include <cstdio>
#include <cstdarg>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <vector>

#include "audio.h"
#include "parts.h"

static std::atomic<double> g_now{1};
namespace re { double AudioNow() { return g_now; } }
static void NoLog(const char*, ...) {}
static void Print(const char* f, ...) { va_list a; va_start(a, f); vprintf(f, a); puts(""); va_end(a); }

struct Sound { bool ok = true; int pops = 0; double peak = 0, bang = 0, pull = 0, lift = 0, idle = 0, band[5] = {}; };

static std::vector<float> g_wav;  // what was played last, one channel

static Sound Play(int prof) {
  static uintptr_t key = 100;
  key++;
  g_wav.clear();
  Sound s;
  std::vector<float> b(2 * re::kAudioBlock * 4);
  double lo[5] = {}, hi[5] = {}, n[3] = {};
  const double edge[6] = {20, 120, 300, 800, 2500, 8000};
  for (int i = -30; i < 560; i++) {  // 0.3 s to come in, 3 s of pull, 1 s of lift, 1.6 s of idle
    re::EngineFrame f;
    const int part = i < 300 ? 0 : i < 400 ? 1 : 2;
    f.key = key, f.active = true, f.profile = prof, f.synthGear = -1;
    f.rpm = part == 0 ? 2000 + 4900.0 * std::max(i, 0) / 300 : part == 1 ? 6900 - 40.0 * (i - 300) : std::max(750.0, 2900 - 60.0 * (i - 400));
    f.throttle = f.load = f.pedal = part == 0 ? 1 : 0;
    if (part == 1) f.load = -0.45;
    f.speed = 20;
    f.limiter = part == 0 && i > 260;
    f.pose.exterior = true;
    f.pose.car = {0, 0, 0}, f.pose.lis = {0, 2, 6};
    f.pose.lisRight = {1, 0, 0}, f.pose.up = {0, 1, 0}, f.pose.right = {1, 0, 0}, f.pose.back = {0, 0, 1};
    f.pose.src[0] = {0.45, -0.25, 2.1}, f.pose.src[1] = {0, 0.25, -1.8}, f.pose.src[2] = {0, 0.1, -1.3};
    s.pops += std::max(0, re::AudioPush(f));
    g_now = g_now + 0.01;
    re::AudioRender(b.data(), 4);
    for (size_t k = 0; k < b.size(); k += 2) {
      const double x = b[k];
      if (!std::isfinite(x)) return s.ok = false, s;
      if (i < 0) continue;
      g_wav.push_back(b[k]);
      s.peak = std::max(s.peak, std::fabs(x));
      if (part == 1) s.bang = std::max(s.bang, std::fabs(x));
      if (part < 2 || i > 480) (part == 0 ? s.pull : part == 1 ? s.lift : s.idle) += x * x, n[part]++;
      if (part == 0)
        for (int q = 0; q < 5; q++) {
          hi[q] += (x - hi[q]) * (1 - std::exp(-6.2832 * edge[q + 1] / 48000));
          lo[q] += (hi[q] - lo[q]) * (1 - std::exp(-6.2832 * edge[q] / 48000));
          s.band[q] += (hi[q] - lo[q]) * (hi[q] - lo[q]);
        }
    }
  }
  double all = 0;
  for (double v : s.band) all += v;
  for (double& v : s.band) v = 10 * std::log10(v / all + 1e-12);
  s.pull = 10 * std::log10(s.pull / n[0] + 1e-12), s.lift = 10 * std::log10(s.lift / n[1] + 1e-12), s.idle = 10 * std::log10(s.idle / n[2] + 1e-12);
  return s;
}

int main(int c, char** v) {
  if (c < 2) return 2;
  static re::Catalog cat = re::LoadCatalog(v[1], {}, {}, &NoLog);
  const auto veh = cat.vehicles.find("vp_nsn_240sx_98");
  if (veh == cat.vehicles.end()) return puts("no car"), 1;
  parts::Load(cat, std::filesystem::path(v[1]) / "Realistic" / "parts.json", &Print);
  re::AudioSetup(&cat.profiles, {}, 0.6, 48000);
  std::thread([] { re::AudioBuildLoop(); }).detach();
  if (c > 4 && !strcmp(v[2], "wav") && strlen(v[3]) == 7) {
    const char* l = v[3];
    const int prof = parts::Profile(cat, veh->second, {l[0] - '0', l[1] - '0', l[2] - '0', l[3] - '0', l[4] - '0', l[5] - '0', l[6] - '0'});
    re::AudioPrepare({prof});
    std::this_thread::sleep_for(std::chrono::milliseconds(500));
    Play(prof);
    FILE* f = fopen(v[4], "wb");
    if (!f) return 1;
    const uint32_t bytes = uint32_t(g_wav.size() * 4), head[11] = {0x46464952, 36 + bytes, 0x45564157, 0x20746d66, 16, 0x00010003, 48000, 192000, 0x00200004, 0x61746164, bytes};
    fwrite(head, 4, 11, f), fwrite(g_wav.data(), 4, g_wav.size(), f), fclose(f);
    _Exit(0);
  }
  std::vector<parts::Fit> sets = {{}};
  const int share = c > 3 ? atoi(v[2]) : 0, shares = c > 3 ? atoi(v[3]) : 0;
  if (!shares) {
    for (int p = 0; p < 6; p++)
      for (int l = 1; l <= 2; l++) {
        int a[6] = {};
        a[p] = l;
        sets.push_back({a[0], a[1], a[2], a[3], a[4], a[5], 0});
      }
    sets.push_back({2, 0, 0, 0, 0, 1, 0}), sets.push_back({2, 0, 0, 0, 0, 2, 0}), sets.push_back({1, 1, 1, 0, 1, 1, 0}), sets.push_back({2, 2, 2, 0, 0, 0, 0}), sets.push_back({2, 2, 2, 0, 2, 2, 0});
    sets.push_back({1, 1, 1, 1, 1, 1, 0}), sets.push_back({2, 2, 2, 2, 2, 2, 0}), sets.push_back({2, 2, 2, 2, 2, 2, 4});
  } else {
    for (int i = share; i < 4374; i += 37 * shares) {
      int k = i * 1009 % 4374, a[7];
      for (int p = 0; p < 6; p++) a[p] = k % 3, k /= 3;
      sets.push_back({a[0], a[1], a[2], a[3], a[4], a[5], k % 6});
    }
  }
  int bad = 0;
  Sound stock;
  for (size_t i = 0; i < sets.size(); i++) {
    const parts::Fit& f = sets[i];
    const int prof = parts::Profile(cat, veh->second, f);
    re::AudioPrepare({prof});
    std::this_thread::sleep_for(std::chrono::milliseconds(350));
    const Sound s = Play(prof);
    if (!i) stock = s;
    // headers all of one length make every cylinder sound the same: four of them are heard as one, twice as fast (a moped)
    double shortest = 1e9, longest = 0;
    for (const auto& len : cat.profiles[size_t(prof)].raw["acoustics"]["manifold"]["primaryLens"].arr)
      shortest = std::min(shortest, len.number()), longest = std::max(longest, len.number());
    const bool alike = longest < 1.1 * shortest;
    const bool ok = !alike && s.ok && s.peak <= 1.01 && s.pull > -30 && s.pull < stock.pull + 7 && s.idle > -60;
    bad += !ok;
    printf("ex%d he%d in%d tu%d en%d ch%d tail%d: peak %.2f, pull %+5.1f, lift %+5.1f, idle %+5.1f dB, lift peak %.2f, %2d flames |", f.exhaust, f.headers, f.intake, f.turbo,
           f.engine, f.chip, f.tail, s.peak, s.pull - stock.pull, s.lift - stock.lift, s.idle - stock.idle, s.bang, s.pops);
    for (int q = 0; q < 5; q++) printf(" %+5.1f", s.band[q] - stock.band[q]);
    puts(alike ? "  BAD: headers of one length" : ok ? "" : "  BAD");
  }
  printf("%d sets, %d bad\n", int(sets.size()), bad);
  fflush(stdout);
  _Exit(bad != 0);
}
