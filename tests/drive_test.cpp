// A short drive as in the game, 60 images a second: idle, a blip, a pull with two gear changes, the limiter, the foot lifted, back to idle, ignition off.
//   DriveTest <pack folder> <car> <levels> <file.wav> [<quality> [<more cars>...]]   writes the sound, says what it costs
//   DriveTest <pack folder> <car> <levels> sheet                                    prints the sheet of engine.h; levels may be "-": read from the input
// Levels: exhaust, headers, intake, turbo, engine, chip, tailpipe, such as 2220200. After them: p = without the pops, l = without the leveler. Quality: 1 to 4 (engine/voice.h).
#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <string>
#include <thread>
#include <vector>

#include "audio.h"
#include "leveler.h"
#include "limiter.h"
#include "output.h"
#include "parts.h"
#include "speaker.h"

static std::atomic<double> g_now{1};
namespace re { double AudioNow() { return g_now; } }
static void Print(const char* f, ...) {
  va_list a;
  va_start(a, f);
  vfprintf(stderr, f, a);
  fputs("\n", stderr);
  va_end(a);
}

static parts::Fit Levels(const char* l) {
  if (strlen(l) < 7) return {};
  const auto at = [&](int i) { return l[i] - '0'; };
  return {.exhaust = at(0), .headers = at(1), .intake = at(2), .turbo = at(3), .engine = at(4), .chip = at(5), .tail = at(6), .pops = !strchr(l + 7, 'p')};
}

static std::string Text(const grw::json::Value& v) {
  using Type = grw::json::Value::Type;
  std::string s;
  switch (v.type) {
    case Type::Number: {
      char b[40];
      snprintf(b, sizeof b, "%.12g", v.num);
      return b;
    }
    case Type::String: return '"' + v.str + '"';
    case Type::Bool: return v.b ? "true" : "false";
    case Type::Array:
      for (const auto& e : v.arr) s += (s.empty() ? "" : ",") + Text(e);
      return '[' + s + ']';
    case Type::Object:
      for (const auto& [k, e] : v.obj) s += (s.empty() ? "\"" : ",\"") + k + "\":" + Text(e);
      return '{' + s + '}';
    default: return "null";
  }
}

static void WriteWav(const char* path, const std::vector<float>& w) {
  FILE* f = fopen(path, "wb");
  if (!f) return Print("cannot write %s", path);
  const uint32_t n = uint32_t(w.size() * 4), head[11] = {0x46464952, 36 + n, 0x45564157, 0x20746d66, 16, 0x00020003, 48000, 384000, 0x00200008, 0x61746164, n};
  fwrite(head, 4, 11, f);
  fwrite(w.data(), 4, w.size(), f);
  fclose(f);
}

int main(int argc, char** argv) {
  if (argc < 5) return Print("DriveTest <pack folder> <car> <levels> <file.wav | sheet> [<quality> [<more cars>...]]"), 1;
  static re::Catalog cat = re::LoadCatalog(argv[1], {}, {}, &Print);
  parts::Load(cat, std::filesystem::path(argv[1]) / "Realistic" / "parts.json", &Print);
  const auto found = cat.vehicles.find(argv[2]);
  if (found == cat.vehicles.end()) return Print("no car '%s'", argv[2]), 1;
  if (!strcmp(argv[4], "sheet")) {
    const auto show = [&](const char* l) { puts(Text(cat.profiles[size_t(parts::Profile(cat, found->second, Levels(l)))].raw["live"]).c_str()); };
    if (strcmp(argv[3], "-")) return show(argv[3]), 0;
    for (std::string l; std::cin >> l;) show(l.c_str());
    return 0;
  }

  re::AudioHooks hooks;
  hooks.log = &Print;
  re::AudioSetup(&cat.profiles, hooks, 0.45 * kQuiet, 48000);
  std::thread([] { re::AudioBuildLoop(); }).detach();
  std::vector<int> cars{parts::Profile(cat, found->second, Levels(argv[3]))};
  engine::Leveler::on = !strchr(argv[3], 'l');
  const int quality = argc > 5 ? atoi(argv[5]) : 1;
  for (int i = 6; i < argc; i++) cars.push_back(cat.vehicles[argv[i]].stock);
  re::AudioPrepare(cars, quality);
  if (quality > 2) re::AudioPrepare(cars, 2);  // (the other cars)
  std::this_thread::sleep_for(std::chrono::milliseconds(3000 + 1000 * int(cars.size())));

  const grw::CarSpec& sp = cat.profiles[size_t(cars[0])];
  const double idle = sp.idleRpm, top = sp.limiterRpm * 1.02, d = 1 / 60.0;
  std::vector<float> b(2 * re::kAudioBlock), wav;
  Speaker speaker;
  Limiter last;
  double rpm = idle, push = 0, worst = 0, all = 0, shift = 0, atTop = 0;
  int gear = 0, blocks = 0;
  for (double t = 0; t < 26; t += 0.0025) {
    g_now = g_now + 0.0025;
    if (t >= push) {
      push += d;
      double throttle = 0, load = 0;
      bool limiter = false;
      if (t < 3) rpm += (idle - rpm) * 0.1;
      else if (t < 3.6) throttle = 1, load = 0.65, rpm = std::min(top, rpm + d * 9000);
      else if (t < 6) rpm = std::max(idle, rpm - d * 3500);
      else if (t < 15) {
        throttle = load = 1;
        if (shift > 0) {
          shift -= d, load = -0.3;
          rpm = std::max(rpm - d * 9000, top * 0.68);
        } else {
          rpm += d * (4200 / (1 + gear));
          if (rpm > top * 0.985 && gear < 2) gear++, shift = 0.25;
        }
        rpm = std::min(rpm, top);
        atTop = rpm > 0.985 * top && shift <= 0 ? atTop + d : 0;
        limiter = atTop > 0.1;
      } else if (t < 19) load = -0.45, rpm = std::max(top * 0.35, rpm - d * 900);
      else rpm = std::max(idle, rpm - d * 2500);
      for (size_t i = 0; i < cars.size(); i++) {
        re::EngineFrame f;
        f.key = 100 + i, f.active = true, f.dying = t > 25.2, f.profile = cars[i], f.synthGear = -1;
        f.quality = i ? std::min(quality, 2) : quality;
        f.rpm = rpm * (1 - 0.03 * double(i)), f.throttle = f.pedal = throttle, f.load = load, f.limiter = limiter, f.speed = 20;
        f.pose.exterior = true, f.pose.lis = {0, 2, 6}, f.pose.car = {3.0 * double(i), 0, -4.0 * double(i)};
        f.pose.lisRight = f.pose.right = {1, 0, 0}, f.pose.up = {0, 1, 0}, f.pose.back = {0, 0, 1}, f.pose.src[0] = {0.45, -0.25, 2.1};
        re::AudioPush(f);
      }
    }
    const auto t0 = std::chrono::steady_clock::now();
    re::AudioRender(b.data(), 1);
    const double ms = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() * 1000;
    all += ms, worst = std::max(worst, ms), blocks++;
    for (float& x : b) x *= kUp;
    speaker.process(b.data(), re::kAudioBlock);
    last.process(b.data(), re::kAudioBlock);
    wav.insert(wav.end(), b.begin(), b.end());
  }
  printf("%s %s: %d cars, %.0f %% of a core, longest block %.2f ms of 2.50\n", argv[2], argv[3], int(cars.size()), 100 * all / (blocks * 2.5), worst);
  WriteWav(argv[4], wav);
  fflush(stdout);
  _Exit(0);  // (the thread that builds the synths never ends)
}
