// The end of the chain by itself. The reverb: stays finite, dies away, grows with the amount and the size, and what it costs.
// The limiter: a note four times too loud comes out under full scale, and still is the same wave.
#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstdio>
#include <vector>

#include "limiter.h"
#include "room.h"

int main() {
  int bad = 0;
  double last = 0;
  const float places[][2] = {{0, 0.7f}, {0.11f, 0.7f}, {0.5f, 0.6f}, {0.5f, 1.0f}};
  for (const auto& p : places) {
    std::vector<float> zero(48000 * 2 * 14, 0.f);
    room::Set(0, 0);
    room::Process(zero.data(), 48000 * 14);  // the tail of the last place
    room::Set(p[0], p[1]);
    std::vector<float> b(48000 * 2 * 5, 0.f);
    unsigned seed = 1;
    for (int i = 0; i < 48000; i++) {  // 1 s of noise, then silence
      seed = seed * 1664525u + 1013904223u;
      b[size_t(2 * i)] = b[size_t(2 * i + 1)] = 0.3f * (float(seed >> 8) / float(1 << 23) - 1);
    }
    double dry = 0;
    for (int i = 24000; i < 48000; i++) dry += b[size_t(2 * i)] * b[size_t(2 * i)];
    const auto t0 = std::chrono::steady_clock::now();
    for (int i = 0; i < 48000 * 5; i += 480) room::Process(&b[size_t(2 * i)], 480);
    const double cost = std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count() / 5 * 100;
    auto rms = [&](double from) {
      double s = 0;
      const int a = int(from * 48000);
      for (int i = a; i < a + 4800; i++) s += b[size_t(2 * i)] * b[size_t(2 * i)];
      return std::sqrt(s / 4800);
    };
    bool finite = true;
    for (float x : b) finite = finite && std::isfinite(x) && std::fabs(x) <= 1;
    const double d = std::sqrt(dry / 24000), tail = rms(1.02);
    printf("amount %.2f size %.2f: tail %.1f dB under the sound, %.1f dB after 1 s, %.1f dB after 3.5 s; %.2f %% of a core%s\n", p[0], p[1],
           20 * std::log10(tail / d + 1e-9), 20 * std::log10(rms(2) / d + 1e-9), 20 * std::log10(rms(4.5) / d + 1e-9), cost,
           finite ? "" : ", NOT FINITE");
    bad += !finite || tail < last || rms(4.5) > tail;
    last = tail;
  }
  {
    Limiter last;
    const auto note = [](int i) { return 4 * std::sin(i * 0.02); };  // 153 Hz
    std::vector<float> b(48000 * 2);
    for (int i = 0; i < 48000; i++) b[size_t(2 * i)] = b[size_t(2 * i + 1)] = float(note(i));
    last.process(b.data(), 48000);
    double top = 0, xy = 0, yy = 0, xx = 0;
    for (int i = 144; i < 48000; i++) {
      const double x = b[size_t(2 * i)], y = note(i - 144);  // (it is 3 ms late)
      top = std::max(top, std::fabs(x));
      if (i > 9600) xy += x * y, yy += y * y, xx += x * x;
    }
    const double off = std::sqrt(std::max(0.0, 1 - xy * xy / (xx * yy)));
    printf("limiter: a note at 4.00 comes out at %.2f, %.2f %% of distortion\n", top, 100 * off);
    bad += top > 0.75 || top < 0.6 || off > 0.01;
  }
  printf(bad ? "FAILED\n" : "ok\n");
  return bad;
}
