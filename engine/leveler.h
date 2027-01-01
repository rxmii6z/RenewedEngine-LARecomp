// The only filter of the new engines, at the very end. It knows nothing about the engine: it takes the real sound (Pa, where the ear is) and makes it
// fit for loudspeakers. All its settings are in leveler.json.
//  1. the ear: it follows the mean power over a few firings (never one firing alone, or the sound would seem compressed) and opens again
//     gently. An idle (60 dB) comes up, full throttle (110 dB) comes down: everything is heard. The level is measured as the ear and a
//     loudspeaker take it, without the lows. What is louder than a stock car at full throttle is brought down much less, or a race exhaust
//     would come out hardly louder than a stock one. The very loudest are held back again: the last limiter would crush them. on = false: 1 is left out, and everything is as far apart as in reality
//     When the foot goes down, the first firing is far louder than the idle it was turned up for: the volume comes down with it, 3 ms ahead
//  2. the loudspeaker: nothing under 30 Hz, which none of them plays and which would only shake it. Lows and clarity to taste, neutral at first
//  3. the peaks: the volume goes down 3 ms before what would be far too loud. The wave is never bent nor cut. It is left plenty of room: a race
//     exhaust is all peaks, and would come out no louder than a stock one. The last limiter of the mod does the rest
#pragma once
#include <algorithm>
#include <atomic>
#include <cmath>
#include <utility>

#include "grw/json.h"

namespace engine {

class Leveler {
 public:
  /** the ini's Leveler, at any time, for all the cars */
  static inline std::atomic<bool> on{true};

  Leveler() {
    for (double& g : gain_) g = 1;
  }
  void Set(const grw::json::Value& j, double fs) {
    auto num = [&](const char* k, double d) { return j[k].number(d); };
    auto dB = [](double x) { return std::pow(10, x / 20); };
    squeeze_ = std::clamp(num("squeeze", 0.62), 0.0, 0.95);
    loud_ = std::clamp(num("loud", 0.35), 0.0, 0.95);
    knee_ = dB(num("loud_dB", 3));
    top_ = std::max(knee_, dB(num("loudest_dB", 17)));
    loudest_ = std::clamp(num("loudest", 0.75), 0.0, 0.95);
    full_ = 2e-5 * dB(num("full_dB", 98));
    volume_ = dB(num("volume_dB", -7));
    off_ = dB(num("off_dB", -10));
    most_ = dB(num("most_dB", 45));
    peak_ = num("peak", 4);
    jump_ = std::clamp(num("jump", 0.75), 0.0, 1.0) / 3;
    wait_ = int(0.4 * fs);
    low_[0].HighPass(num("lowest_Hz", 30), 0.541, fs);
    low_[1].HighPass(num("lowest_Hz", 30), 1.307, fs);
    bass_.LowShelf(num("bass_Hz", 110), num("bass_dB", 0), 0.8, fs);
    clear_.Bell(3000, num("clear_dB", 0), 0.6, fs);
    ear_[0].HighPass(107.7, 0.45, fs);
    ear_[1].HighPass(num("ear_Hz", 40), 0.5, fs);
    down_ = 1 - std::exp(-1 / (num("down_s", 0.05) * fs));
    up_ = 1 - std::exp(-2 / (num("up_s", 0.18) * fs));
    release_ = 1 / (0.25 * fs);
    turn_ = 1 / (0.1 * fs);
    even_ = on;
  }
  /** the foot goes down: for 0.4 s, the sound may jump */
  void FootDown() { jumping_ = wait_; }
  /** a sample in Pa -> a sample for the mixer, 3 ms later. It may go over 1: the mix leaves room for it */
  double operator()(double x) {
    const double w = ear_[1](ear_[0](x));
    e1_ += (w * w - e1_) * down_;
    e2_ += (e1_ - e2_) * (e1_ > e2_ ? down_ : up_);
    double before = 0;
    if (jumping_ > 0) {
      jumping_--;
      if (const double least = jump_ * jump_ * w * w; least > e2_) before = Gain(), e2_ = least, e1_ = std::max(e1_, least);
    }
    even_ = std::clamp(even_ + (on ? turn_ : -turn_), 0.0, 1.0);  // (from one to the other in 0.1 s, without a click)
    const double g = Gain();
    if (before > 0)  // what is still waiting to go out slides to the new volume
      for (int k = 0; k < kAhead; k++) wave_[(i_ + k) % kAhead] *= 1 + (g / before - 1) * (k + 1) / kAhead;
    double y = clear_(bass_(low_[1](low_[0](x)))) / full_ * g;
    const double p = std::fabs(y), v = p > peak_ ? peak_ / p : 1;
    if (v <= held_) held_ = v, hold_ = kAhead;
    else if (hold_ > 0) hold_--;
    else held_ += (1 - held_) * release_;
    sum_ += held_ - gain_[i_];
    gain_[i_] = held_;
    std::swap(y, wave_[i_]);
    if (++i_ == kAhead) i_ = 0;
    return y * (sum_ / kAhead);
  }

 private:
  static constexpr int kAhead = 144;
  double Gain() const {
    if (even_ <= 0) return off_;
    const double level = 3 * std::sqrt(e2_) / full_ + 1e-6;
    double g = volume_ * std::min(most_, std::pow(level, -squeeze_));
    if (level > knee_) g *= std::pow(std::min(level, top_) / knee_, squeeze_ - loud_);
    if (level > top_) g *= std::pow(level / top_, squeeze_ - loudest_);
    return off_ + (g - off_) * even_;
  }
  struct Filter {
    double b0 = 1, b1 = 0, b2 = 0, a1 = 0, a2 = 0, z1 = 0, z2 = 0;
    void Put(double B0, double B1, double B2, double A0, double A1, double A2) {
      b0 = B0 / A0;
      b1 = B1 / A0;
      b2 = B2 / A0;
      a1 = A1 / A0;
      a2 = A2 / A0;
    }
    void HighPass(double f, double q, double fs) {
      const double w = 6.283185307 * f / fs, c = std::cos(w), a = std::sin(w) / 2 / q;
      Put((1 + c) / 2, -1 - c, (1 + c) / 2, 1 + a, -2 * c, 1 - a);
    }
    void Bell(double f, double db, double q, double fs) {
      const double w = 6.283185307 * f / fs, c = std::cos(w), a = std::sin(w) / 2 / q, A = std::pow(10, db / 40);
      Put(1 + a * A, -2 * c, 1 - a * A, 1 + a / A, -2 * c, 1 - a / A);
    }
    void LowShelf(double f, double db, double s, double fs) {
      const double w = 6.283185307 * f / fs, c = std::cos(w), A = std::pow(10, db / 40);
      const double a = std::sin(w) / 2 * std::sqrt((A + 1 / A) * (1 / s - 1) + 2), r = 2 * std::sqrt(A) * a;
      Put(A * (A + 1 - (A - 1) * c + r), 2 * A * (A - 1 - (A + 1) * c), A * (A + 1 - (A - 1) * c - r), A + 1 + (A - 1) * c + r,
          -2 * (A - 1 + (A + 1) * c), A + 1 + (A - 1) * c - r);
    }
    double operator()(double x) {
      const double y = b0 * x + z1;
      z1 = b1 * x - a1 * y + z2;
      z2 = b2 * x - a2 * y;
      return y;
    }
  };
  Filter low_[2], bass_, clear_, ear_[2];
  double squeeze_ = 0, loud_ = 0, knee_ = 1, loudest_ = 0, top_ = 1, off_ = 1, even_ = 1, turn_ = 0, full_ = 1, volume_ = 1, most_ = 1, peak_ = 4, down_ = 0, up_ = 0, release_ = 0, jump_ = 0, e1_ = 0, e2_ = 0;
  double wave_[kAhead] = {}, gain_[kAhead], held_ = 1, sum_ = kAhead;
  int i_ = 0, hold_ = 0, wait_ = 0, jumping_ = 0;
};

}  // namespace engine
