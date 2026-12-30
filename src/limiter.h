// The last stage of the sound: what is too loud for the output is turned down a moment before it comes, as a whole. The wave
// itself is never bent or cut, so a race exhaust stays clean at any volume.
#pragma once
#include <algorithm>
#include <cmath>

class Limiter {
 public:
  /** interleaved stereo at 48 kHz, 3 ms late. Returns the lowest gain it used */
  float process(float* io, int frames) {
    float lowest = 1;
    for (int i = 0; i < frames; i++) {
      float *l = io + 2 * i, *r = l + 1;
      const float peak = std::max(std::fabs(*l), std::fabs(*r)), want = peak > kTop ? kTop / peak : 1;
      if (want <= held_) held_ = want, wait_ = kAhead;
      else if (wait_ > 0) wait_--;
      else held_ += (1 - held_) * kBack;
      // the mean of the last 3 ms of "held": it reaches a peak's gain just as the peak comes out
      sum_ += held_ - gain_[at_];
      gain_[at_] = held_;
      const float g = float(sum_ / kAhead);
      std::swap(*l, wave_[at_][0]), std::swap(*r, wave_[at_][1]);
      *l = std::clamp(*l * g, -1.f, 1.f), *r = std::clamp(*r * g, -1.f, 1.f);
      lowest = std::min(lowest, g);
      if (++at_ == kAhead) at_ = 0;
    }
    return lowest;
  }

 private:
  static constexpr int kAhead = 144;                          // samples: 3 ms
  static constexpr float kTop = 0.7f, kBack = 1 / (0.25f * 48000);  // the loudest it lets out, so that the game's music and effects still fit on top; back up in 0.25 s: it hardly moves between two firings
  float wave_[kAhead][2] = {}, gain_[kAhead] = {}, held_ = 1;
  double sum_ = 0;
  int at_ = 0, wait_ = 0;
};
