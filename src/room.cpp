#include "room.h"

#include <algorithm>
#include <atomic>
#include <cmath>
#include <vector>

namespace room {
namespace {

std::atomic<float> g_amount{0}, g_size{0}, g_level{1};

constexpr int kCombs = 8, kPasses = 4;
constexpr int kComb[kCombs] = {1116, 1188, 1276, 1356, 1424, 1491, 1556, 1616}, kPass[kPasses] = {556, 440, 340, 224};
constexpr float kInput = 0.015f, kPassGain = 0.5f, kWet = 3;

struct Line {
  std::vector<float> d;
  int p = 0;
  float low = 0;
};
struct Reverb {
  float feedback, damp;
  Line comb[2][kCombs], pass[2][kPasses];
  float send = 0;
  int left = 0;  // frames its tail may still last

  Reverb(float size, float damping) : feedback(size * 0.28f + 0.7f), damp(damping * 0.4f) {
    for (int c = 0; c < 2; c++) {
      for (int i = 0; i < kCombs; i++) comb[c][i].d.assign(size_t(kComb[i]), 0.f);
      for (int i = 0; i < kPasses; i++) pass[c][i].d.assign(size_t(kPass[i]), 0.f);
    }
  }
  float tick(int c, float in) {
    in *= kInput;
    float out = 0;
    for (Line& l : comb[c]) {
      const float y = l.d[size_t(l.p)];
      l.low = y * (1 - damp) + l.low * damp;
      l.d[size_t(l.p)] = in + l.low * feedback;
      if (++l.p == int(l.d.size())) l.p = 0;
      out += y;
    }
    for (Line& l : pass[c]) {
      const float y = l.d[size_t(l.p)];
      l.d[size_t(l.p)] = out + y * kPassGain;
      if (++l.p == int(l.d.size())) l.p = 0;
      out = y - out;
    }
    return out * kWet;
  }
  void clear() {
    for (int c = 0; c < 2; c++) {
      for (Line& l : comb[c]) std::fill(l.d.begin(), l.d.end(), 0.f), l.low = 0;
      for (Line& l : pass[c]) std::fill(l.d.begin(), l.d.end(), 0.f);
    }
  }
};

/** only what goes above the last 3 dB is bent, so that the sum never clips */
float Soft(float x) {
  const float a = std::fabs(x), k = 0.7f;
  return a <= k ? x : std::copysign(k + (1 - k) * std::tanh((a - k) / (1 - k)), x);
}

}  // namespace

void Set(float amount, float size) {
  g_amount.store(std::isfinite(amount) ? std::clamp(amount, 0.f, 1.f) : 0.f);
  g_size.store(std::isfinite(size) ? std::clamp(size, 0.f, 1.f) : 0.f);
}
void SetLevel(float level) { g_level.store(std::clamp(level, 0.f, 3.f)); }

void Process(float* io, int frames) {
  static Reverb rv[3] = {{0.1f, 0.8f}, {0.5f, 0.5f}, {1.0f, 0.2f}};
  const float s = g_size.load(), a = g_amount.load() * g_level.load();
  // small at 0, medium at 0.5, large at 1, straight lines in between
  const float target[3] = {a * std::max(0.f, 1 - 2 * s), a * std::max(0.f, 1 - std::fabs(2 * s - 1)), a * std::max(0.f, 2 * s - 1)};
  bool on[3];
  for (int k = 0; k < 3; k++) {
    if (target[k] > 1e-5f || rv[k].send > 1e-5f) rv[k].left = 48000 * 12;
    on[k] = rv[k].left > 0;
    if (!on[k]) continue;
    rv[k].left -= frames;
    if (rv[k].left <= 0) rv[k].clear(), rv[k].send = 0;
  }
  if (!on[0] && !on[1] && !on[2]) return;
  bool ok = true;
  for (int i = 0; i < frames; i++) {
    const float l = io[2 * i], r = io[2 * i + 1];
    float wl = 0, wr = 0;
    for (int k = 0; k < 3; k++) {
      if (!on[k]) continue;
      rv[k].send += (target[k] - rv[k].send) * 0.0005f;  // (~40 ms)
      wl += rv[k].tick(0, l * rv[k].send);
      wr += rv[k].tick(1, r * rv[k].send);
    }
    ok = ok && std::isfinite(wl + wr);
    io[2 * i] = Soft(l + (ok ? wl : 0));
    io[2 * i + 1] = Soft(r + (ok ? wr : 0));
  }
  if (!ok) for (Reverb& v : rv) v.clear();
}

}  // namespace room
