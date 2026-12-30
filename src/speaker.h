// What no loudspeaker plays, under 30 Hz, is left out: it only moves the cone back and forth, and a small one then rattles
// on all the rest. Nothing is added and nothing is bent: a car that sounds wrong is cured in the simulation
// (docs/FIX_A_SOUND.md).
#pragma once
#include <cmath>

class Speaker {
 public:
  /** interleaved stereo at 48 kHz */
  void process(float* io, int frames) {
    static const Pass one(30, 0.5412), two(30, 1.3066);
    for (int i = 0; i < 2 * frames; i++) io[i] = float(two(one(io[i] + 1e-20, z_[i & 1][0]), z_[i & 1][1]));
  }

 private:
  struct Pass {
    double b, a1, a2;
    Pass(double hz, double q) {
      const double w = 6.283185307 * hz / 48000, a = std::sin(w) / (2 * q), c = std::cos(w);
      b = (1 + c) / 2 / (1 + a), a1 = -2 * c / (1 + a), a2 = (1 - a) / (1 + a);
    }
    double operator()(double x, double (&z)[2]) const {
      const double y = b * x + z[0];
      z[0] = -2 * b * x - a1 * y + z[1];
      z[1] = b * x - a2 * y;
      return y;
    }
  };
  double z_[2][2][2] = {};
};
