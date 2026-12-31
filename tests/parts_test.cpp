// Every part alone, then some sets of parts, on one car or on all: the engine pulls from low revs to the limiter, lifts, and
// idles. Prints its levels and its tone against the car's stock engine.
//   PartsTest <pack folder> [<car or "all"> [<share> <shares>]]   a share: of the cars, or of 119 mixed sets of parts of one car
//   PartsTest <pack folder> all <share> <shares> stock             the cars without parts
//   PartsTest <pack folder> wav <car> <levels> <file>             one set to listen to
// Levels: exhaust, headers, intake, turbo, engine, chip, tailpipe, such as 2220200. The car is the 240SX if none is given.
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <cstdarg>
#include <cstdlib>
#include <cstring>
#include <thread>
#include <vector>

#include "audio.h"
#include "limiter.h"
#include "output.h"
#include "parts.h"
#include "speaker.h"

static std::atomic<double> g_now{1};
namespace re { double AudioNow() { return g_now; } }
static void NoLog(const char*, ...) {}
static std::atomic<int> g_built{0};
static void Built(const char* f, ...) { g_built += strstr(f, "ready in") != nullptr; }
static void Prepare(int prof) {
  const int had = g_built;
  re::AudioPrepare({prof});
  for (int i = 0; i < 400 && g_built == had; i++) std::this_thread::sleep_for(std::chrono::milliseconds(5));
  std::this_thread::sleep_for(std::chrono::milliseconds(5));  // (it is put on the shelf right after it says so)
}
static void Print(const char* f, ...) { va_list a; va_start(a, f); vprintf(f, a); puts(""); va_end(a); }

struct Sound { bool ok = true; int pops = 0; double held = 0, peak = 0, bang = 0, pull = 0, lift = 0, idle = 0, cpu = 0, band[5] = {}; };

static std::vector<float> g_wav;  // what was played last, one channel

static Sound Play(int prof, const grw::CarSpec& sp) {
  static uintptr_t key = 100;
  key++;
  g_wav.clear();
  Sound s;
  std::vector<float> b(2 * re::kAudioBlock * 4);
  Speaker speaker;
  Limiter last;
  // (the sound before this one is left to fade out: its end came on top of this one's start)
  g_now = g_now + 1;
  for (int i = 0; i < 80; i++) re::AudioRender(b.data(), 4);
  const auto t0 = std::chrono::steady_clock::now();
  double lo[5] = {}, hi[5] = {}, n[3] = {};
  const double top = sp.limiterRpm - 100, low = 0.29 * top, idle = sp.idleRpm;
  const double edge[6] = {20, 120, 300, 800, 2500, 8000};
  for (int i = -30; i < 560; i++) {  // 0.3 s to come in, 3 s of pull, 1 s of lift, 1.6 s of idle
    re::EngineFrame f;
    const int part = i < 300 ? 0 : i < 400 ? 1 : 2;
    f.key = key, f.active = true, f.profile = prof, f.synthGear = -1;
    f.rpm = part == 0 ? low + (top - low) * std::max(i, 0) / 300 : part == 1 ? top * (1 - 0.0058 * (i - 300)) : std::max(idle, top * (0.42 - 0.0087 * (i - 400)));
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
    // (as in the game: the peak the engine asks for, then the last stage, which turns down what is too loud)
    for (float& x : b) x *= kUp;
    for (float x : b)
      if (!std::isfinite(x)) return s.ok = false, s;
    if (i >= 0) for (float x : b) s.peak = std::max(s.peak, std::fabs(double(x)));
    speaker.process(b.data(), int(b.size() / 2));
    const double gain = last.process(b.data(), int(b.size() / 2));
    if (i < 0) continue;
    if (part == 0) s.held += (1 - gain) / 300;
    for (size_t k = 0; k < b.size(); k += 2) {
      const double x = b[k];
      g_wav.push_back(b[k]);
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
  s.cpu = 100 * std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() / (590 * 0.01);
  double all = 0;
  for (double v : s.band) all += v;
  for (double& v : s.band) v = 10 * std::log10(v / all + 1e-12);
  s.pull = 10 * std::log10(s.pull / n[0] + 1e-12), s.lift = 10 * std::log10(s.lift / n[1] + 1e-12), s.idle = 10 * std::log10(s.idle / n[2] + 1e-12);
  return s;
}

int main(int c, char** v) {
  if (c < 2) return 2;
  static re::Catalog cat = re::LoadCatalog(v[1], {}, {}, &NoLog);
  parts::Load(cat, std::filesystem::path(v[1]) / "Realistic" / "parts.json", &Print);
  re::AudioHooks hooks;
  hooks.log = &Built;
  re::AudioSetup(&cat.profiles, hooks, 0.45 * kQuiet, 48000);  // (the ini's volume)
  std::thread([] { re::AudioBuildLoop(); }).detach();
  const bool wav = c > 5 && !strcmp(v[2], "wav") && strlen(v[4]) == 7;
  const std::string one = wav ? v[3] : c > 2 ? v[2] : "vp_nsn_240sx_98";
  const int share = c > 4 ? atoi(v[3]) : 0, shares = c > 4 && !wav ? atoi(v[4]) : 0;
  std::vector<const re::CatalogVehicle*> cars;
  int n = 0;
  for (const auto& [name, veh] : cat.vehicles)
    if (name == one || (one == "all" && name.starts_with("vp") && (!shares || n++ % shares == share))) cars.push_back(&veh);
  if (cars.empty()) return puts("no car"), 1;
  if (wav) {
    const char* l = v[4];
    const int prof = parts::Profile(cat, *cars[0], {l[0] - '0', l[1] - '0', l[2] - '0', l[3] - '0', l[4] - '0', l[5] - '0', l[6] - '0'});
    Prepare(prof);
    Play(prof, cat.profiles[size_t(cars[0]->stock)]);
    FILE* f = fopen(v[5], "wb");
    if (!f) return 1;
    const uint32_t bytes = uint32_t(g_wav.size() * 4), head[11] = {0x46464952, 36 + bytes, 0x45564157, 0x20746d66, 16, 0x00010003, 48000, 192000, 0x00200004, 0x61746164, bytes};
    fwrite(head, 4, 11, f), fwrite(g_wav.data(), 4, g_wav.size(), f), fclose(f);
    _Exit(0);
  }
  std::vector<parts::Fit> sets = {{}};
  if (c > 5) {  // "stock": the cars as they come, to compare their loudness
  } else if (!shares || one == "all") {
    for (int p = 0; p < 6; p++)
      for (int l = 1; l <= 2; l++) {
        int a[6] = {};
        a[p] = l;
        sets.push_back({a[0], a[1], a[2], a[3], a[4], a[5], 0});
      }
    for (int t = 1; t < 6; t++) sets.push_back({0, 0, 0, 0, 0, 0, t});
    sets.push_back({2, 0, 0, 0, 0, 1, 0}), sets.push_back({2, 0, 0, 0, 0, 2, 0}), sets.push_back({1, 1, 1, 0, 1, 1, 0}), sets.push_back({2, 2, 2, 0, 0, 0, 0}), sets.push_back({2, 2, 2, 0, 2, 2, 0});
    sets.push_back({1, 1, 1, 1, 1, 1, 0}), sets.push_back({2, 2, 2, 2, 2, 2, 0}), sets.push_back({2, 2, 2, 2, 2, 2, 4});
  } else {
    for (int i = share; i < 4374; i += 37 * shares) {
      int k = i * 1009 % 4374, a[7];
      for (int p = 0; p < 6; p++) a[p] = k % 3, k /= 3;
      sets.push_back({a[0], a[1], a[2], a[3], a[4], a[5], k % 6});
    }
  }
  int bad = 0, done = 0;
  for (const re::CatalogVehicle* veh : cars) {
  const grw::CarSpec& sp = cat.profiles[size_t(veh->stock)];
  Sound stock;
  std::vector<int> had;
  for (size_t i = 0; i < sets.size(); i++) {
    const parts::Fit& f = sets[i];
    const int prof = parts::Profile(cat, *veh, f);
    if (std::find(had.begin(), had.end(), prof) != had.end()) continue;  // (a part this car has not)
    had.push_back(prof), done++;
    Prepare(prof);
    const Sound s = Play(prof, sp);
    if (!i) {
      stock = s;
      printf("%s: %s, peak %.2f, held %.0f %%, pull %.1f, lift %.1f, idle %.1f dB, %.0f %% of a core\n", veh->name.c_str(), veh->engine.c_str(), s.peak, 100 * s.held, s.pull, s.lift, s.idle, s.cpu);
    }
    // headers all of one length make every cylinder sound the same: four of them are heard as one, twice as fast (a moped)
    double shortest = 1e9, longest = 0;
    for (const auto& len : cat.profiles[size_t(prof)].raw["acoustics"]["manifold"]["primaryLens"].arr)
      shortest = std::min(shortest, len.number()), longest = std::max(longest, len.number());
    const bool alike = sp.cylinders == 4 && longest < 1.1 * shortest;
    const bool ok = !alike && s.ok && s.held < 0.25 && s.pull > -38 && s.pull < stock.pull + 12 && s.idle > -66;
    bad += !ok;
    printf("ex%d he%d in%d tu%d en%d ch%d tail%d: peak %.2f, held %.0f %%, pull %+5.1f, lift %+5.1f, idle %+5.1f dB, lift peak %.2f, %2d flames |", f.exhaust, f.headers, f.intake, f.turbo,
           f.engine, f.chip, f.tail, s.peak, 100 * s.held, s.pull - stock.pull, s.lift - stock.lift, s.idle - stock.idle, s.bang, s.pops);
    for (int q = 0; q < 5; q++) printf(" %+5.1f", s.band[q] - stock.band[q]);
    puts(alike ? "  BAD: headers of one length" : ok ? "" : "  BAD");
  }
  }
  printf("%d sets, %d bad\n", done, bad);
  fflush(stdout);
  _Exit(bad != 0);
}
