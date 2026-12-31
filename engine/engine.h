// A petrol engine, worked out from its sizes: the gas of each cylinder, the waves in every pipe, the crankshaft they turn.
// Everything is in real units (Pa, kg, m, K, s), and all that differs from one car to the next comes from its sheet (sheet.h).
// It gives the pressure 1 m away from each source: the exhaust, the intake and the engine block.
#pragma once
#include <cmath>
#include <cstdint>
#include <string>
#include <vector>

#include "grw/json.h"

namespace engine {

/** what the game asks for */
struct Command {
  double rpm = 800;
  double throttle = 0;  // 0..1
  bool cut = false;     // rev limiter, ignition off: nothing burns any more
};
struct Sound {
  double exhaust = 0, intake = 0, block = 0;
};

/** cheap white noise */
struct Random {
  uint32_t s = 1;
  /** -1..1 */
  float u() {
    s ^= s << 13;
    s ^= s >> 17;
    s ^= s << 5;
    return float(int32_t(s)) * 4.6566129e-10f;
  }
  /** nearly a bell curve, of standard deviation 1 */
  double g() { return (u() + u() + u() + u()) * 0.866; }
};

/** A straight pipe: two waves that cross. The gas rubs on the wall, and the crest of a wave runs faster than its foot. */
struct Pipe {
  static inline thread_local bool fineNext = false;  // the pipes made from now on are fine ones
  bool fine = false;                                 // read between the points along a curve: a straight line eats the high notes
  double kTemp = 0.003, kMean = 0.0006;
  double L = 1, S = 1e-3, c = 343, Z = 1, n = 10, loss = 1, k = 1;  // n: the length in samples. k: what the high notes lose
  double steepness = 0, channel = 0;           // channel: radius of the holes when the pipe is made of small ones (catalytic converter)
  double speed = 0, rub = 0.03, bends = 0;     // speed of the gas, roughness of the wall, loss in the bends per metre
  double Mj = 0, Ma = 0, yj = 0;               // at the junction: the flow, its usual size, the admittance
  double nWant = 10, Zwant = 1, lossWant = 1;  // where n, Z and loss slide to
  bool fresh = true, charged = false;          // charged: before a turbine, under pressure
  std::vector<float> a, b;
  int m = 0, i = 0;
  double la = 0, lb = 0, oa = 0, ob = 0, mean = 0;  // oa: what reaches the end, ob: what comes back to the entry

  void init(double len, double area, double fs, double steep = 0);
  void heat(double T, double fs);
  void read();
  void write(double forward, double backward) {
    i = (i + 1) & m;
    a[size_t(i)] = float(forward);
    b[size_t(i)] = float(backward);
  }

 private:
  double between(const std::vector<float>& t, double d) const {
    const int j = int(d), M = m;
    const double f = d - j;
    const double x0 = t[size_t((i - j) & M)], x1 = t[size_t((i - j - 1) & M)];
    if (!fine) return x0 * (1 - f) + x1 * f;
    const double xm = t[size_t((i - j + 1) & M)], x2 = t[size_t((i - j - 2) & M)], a = f + 1, b = f - 1, c2 = f - 2;
    return -f * b * c2 / 6 * xm + a * b * c2 / 2 * x0 - a * f * c2 / 2 * x1 + a * f * b / 6 * x2;
  }
};

/** A box (silencer, airbox, plenum) with all its resonances, in three dimensions, from its sizes. */
struct Box {
  struct Port {
    double x, y, z, r;  // where the pipe enters, 0..1 along each side, and its radius
    double G = 0, p = 0;
    std::vector<float> f, g;
  };
  double V = 1, c0 = 343, Q = 20;
  int N = 0;
  std::vector<double> w;
  std::vector<float> P, X, cr, ci;
  std::vector<Port> ports;

  void init(double lx, double ly, double lz, double q, double fmax, int most, std::vector<Port> where, double fs);
  void heat(double T, double fs);
  /** one sample of all its modes. The pressure at each port is then in ports[].p */
  void advance();
  void push(int k, double M) {
    Port& q = ports[size_t(k)];
    const float v = float(M);
    float* p = P.data();
    const float* g = q.g.data();
    for (int j = 0; j < N; j++) p[j] += g[j] * v;
  }
};

/** The noise of turbulence, centred where the eddies are as large as the passage (Strouhal). */
struct Breath {
  double lp = 0, bp = 0, f = 0.05, scale = 1, gain = 1;
  Random rnd;
  void tune(double hz, double fs) {
    const double x = hz < 40 ? 40 : hz > 9000 ? 9000 : hz;
    f = 6.2832 * x / fs;
    scale = std::sqrt(fs / 48000);
    if (f > 1.2) f = 1.2;
  }
  /** a jet in the open */
  double tick() {
    const double hp = rnd.u() * 1.73 - lp - 1.6 * bp;
    bp += f * hp;
    lp += f * bp;
    return bp * gain * scale;
  }
  /** The eddies inside a pipe: flat up to the size of the passage, then they break into smaller ones (Kolmogorov, about -6 dB an
   *  octave). The small ones cancel out across the pipe, and only their mean travels (second pole). Same energy at any pitch. */
  double low() {
    lp += f * (rnd.u() * 1.73 - lp);
    const double g = f * 3 > 0.9 ? 0.9 : f * 3;
    bp += g * (lp - bp);
    return bp * std::sqrt((2 - f) / f) * 1.15;
  }
};

class Engine {
 public:
  /** fs, fine and detail: how finely it is worked out, never its character */
  Engine(const grw::json::Value& sheet, double fs, uint32_t seed = 1, bool fine = false, int detail = 1);
  void command(const Command& c) { cmd_ = c; }
  Sound next();
  double rpm() const { return w_ * 30 / 3.141592653589793; }

 private:
  struct Cylinder {
    double th = 0, p = 101325, m = 0, V = 0;       // crank angle (0 = top, firing), pressure, mass and volume of the gas
    double xb = 0, fuel = 0, back = 0;             // share of burnt gas, fuel, burnt gas pushed back into the runner
    double Q = 0, burnt = 0, spark = 0, dur = 50;  // heat of this firing, share burnt so far, spark angle, length of the flame
    double hA = 0, own = 1, film = 1;              // heat lost to the walls, this cylinder's own strength, fuel on the walls of the intake
    double Me = 0, Mi = 0, Ma = 0;                 // wave sent into the exhaust, flows out and in
    double pLast = 0, dp = 0, sideLast = 0, inLast = 0;
    double lost = 0, miss = 0, cutAt = 0.2;  // fuel that did not burn, will it miss its next firing, when the computer cuts it
    double luck = 0, puff = 0;
    bool burning = false;
  };
  /** a piece of the exhaust line */
  struct Piece {
    enum Kind { Tube, Cat, Muffler } kind = Tube;
    Pipe t, t2;
    Box b;
    Breath s;
    double R = 0, S = 1e-3, L = 0.1, T = 500, U = 0;
    // A road car's silencer has a valve. Shut, the gas goes round through the packing, or through two large chambers joined by a small
    // tube: they round off each puff. Open, it is a straight tube
    double valve = 0, valveLog = 0, valveWool = 0, closing = 1, open = 0;
    bool vacuum = false;  // a valve held by the vacuum of the intake: it shuts as soon as the foot is lifted
    double V1 = 0, V2 = 0, Ip = 0, Rp = 0, Rc = 0, p1 = 0, p2 = 0, m12 = 0;
  };
  struct Line {
    std::vector<Piece> pieces;
    double rho = 0.5, rhoEnd = 0.6, M = 0, Mlast = 0, lp = 0, Send = 1e-3;
    Breath jet;
  };
  /** a turbine in the exhaust, a compressor in the intake, and one shaft */
  struct Turbo {
    double w = 2000, phase = 0, Mt = 0, Mc = 0, U = 0, p3 = 0, load = 0;
    Breath s, h;
    double k[8] = {};
  };
  struct Disc {
    double x = 0, v = 0, play = 0.002;
  };

  void slow();
  void boostSlow(double dt);
  double cylinder(int k, double dth);
  void exhaust();
  void induction();

  // the sizes
  double fs_, dt_, step_, half_, blow_;  // step_: 48 kHz samples in one of ours. half_, blow_: smoothing, the same at any rate
  int blockLen_;
  int n_ = 4, np_ = 4, rotors_ = 0;  // chambers, and pipes: the same number, but for a rotary
  double turns_ = 2;                 // turns of the shaft in a cycle
  double bore_, stroke_, rod_, pistonArea_, Vclear_, Vswept_, inertia_, idle_, redline_;
  double idleSpark_, friction_, turb_, jetNoise_ = 1, jetLaw_ = 0.4, blockGain_, variation_ = 1, phi_ = 1, heatLoss_ = 1, burnTime_ = 1;
  std::vector<float> tV_, tdV_, tE_, tI_, tX_;  // every half degree: volume, its slope, exhaust and intake openings, lean of the rod
  Random rnd_;
  std::vector<Cylinder> cyl_;
  std::vector<double> exSum_, inSum_, exNoise_, inFlow_;  // a rotary: what the chambers of one rotor do together

  // the exhaust
  std::vector<Pipe> primary_, collector_, downpipe_;
  std::vector<Breath> jets_;
  std::vector<int> group_, lineOf_;
  int nc_ = 1;  // collectors
  std::vector<Line> lines_;
  std::string dual_;
  double outEnd_[4] = {}, rhoJoin_ = 0.4;
  double pops_ = 0, popForce_ = 0, popEvery_ = 0.05, unburnt_ = 0, popAt_ = 1, popHeat_ = 0, popTime_ = 0;  // unburnt fuel that goes off in the exhaust
  // that pocket: how long the flame takes to cross it, where its two fronts end, how sharply it stops, how long the rest burns
  double popBurn_ = 1, popFront_ = 0, popStop_ = 1, popRest_ = 1, popPeak_ = 0, popRough_[2] = {};
  double popValve_ = 0, valveHold_ = 0;  // the computer keeps the valves of the silencers open while it pops
  double Pop();
  int popGroup_ = 0;

  // the intake
  std::vector<Pipe> runner_;
  Box plenum_, airbox_;
  Pipe duct_, snorkel_;
  Breath throttleNoise_;
  double throttleArea_, throttleWant_ = 0.01, throttleOpen_ = 0.01, Mthrottle_ = 0, Msnorkel_ = 0, idleAir_ = 0.02;
  bool itb_ = false;  // one throttle per cylinder
  double throttleEach_ = 0, idleScale_ = 1;

  // turbos
  std::vector<Turbo> turbos_;
  Turbo second_;                                                // of two turbos that work one after the other
  double seqRpm_ = 0, seqWant_ = 0, seqOpen_ = 0, share2_ = 0;  // when the second one joins, its valve (wanted, real), its share of the gas
  double turbineDamp_ = 4, turbinePower_ = 1;
  double turbineArea_ = 0, motor_ = 0, motorMost_ = 0, motorRpm_ = 0, turboInertia_ = 0, wheelRadius_ = 0, Uref_ = 1, Mpeak_ = 1, AcL_ = 0, boost_ = 0, chargeVolume_ = 0.006, pCharge_ = 0;
  double gate_ = 0, gateOpen_ = 0, gateInt_ = 0, dCharge_ = 0, pChargeLast_ = 0;  // wastegate
  double dump_ = 0, dumpOpen_ = 0, Mdump_ = 0, Mwheels_ = 0, whistle_ = 0;        // dump valve
  bool toAir_ = false, hasValve_ = false;
  Breath dumpNoise_;
  // supercharger
  double blowerVol_ = 0, blowerRatio_ = 2, lobes_ = 3, pBlower_ = 0, blowerPhase_ = 0, blowerGain_ = 0, Mblower_ = 0;

  // the crankshaft, and what holds it at the game's revs
  double w_ = 80, wWant_ = 80, wMean_ = 80, wLast_ = 0, dw_ = 0, hold_ = 0, integ_ = 0;
  Disc discs_[4] = {{0, 0, 0.0021}, {0.001, 0, 0.0029}, {0, 0, 0.0037}, {-0.001, 0, 0.0050}};
  double dryClutch_ = 0, wPrev_ = 0;

  // the computer
  Command cmd_;
  double throttle_ = 0, load_ = 0.3, vvt_ = 0, camShift_ = 0, idleTrim_ = 0, cushion_ = 0, overrunAir_ = 0.3, overrunOpen_ = 0;
  bool cutsFuel_ = true;
  double cutTime_ = 0, overrunTime_ = 0;

  // temperatures and flow
  double Tport_ = 750, Tend_ = 380, Tin_ = 310, Tprimary_ = 0, Tcollector_ = 0, Tdown_ = 600, mFlow_ = 0.005;
  int left_ = 0;
  unsigned blocks_ = 0;

  // the block: its modes, struck by the gas, the pistons, the valves, the injectors and the chain
  int modes_ = 0;
  std::vector<float> hits_, modeRe_, modeIm_, modeCos_, modeSin_, modeOut_;
  std::vector<std::vector<float>> modeIn_;
  std::vector<double> force_, forceSoft_, ticks_;
  double tickGain_ = 0, tickDecay_ = 0.5, chainPhase_ = 0, chainTeeth_ = 23;
  Breath fan_;
  double flameRough_ = 0, flameK_ = 0.1;
  Random flameRnd_;

  double outEx_ = 0, outIn_ = 0;
};

/** two samples into one (half-band): what is above 24 kHz is taken out first, or it would fold back as noise */
struct Halver {
  static constexpr int K = 16;
  float x[3][128] = {};
  int i = 0;
  double h[K];
  Halver() {
    double s = 0;
    for (int k = 0; k < K; k++) {
      const double u = k + 0.5, w = 0.42 + 0.5 * std::cos(3.14159265 * u / K) + 0.08 * std::cos(6.2831853 * u / K);
      h[k] = (k % 2 ? -1 : 1) / (3.14159265 * u) * w;
      s += 2 * h[k];
    }
    for (double& v : h) v *= 0.5 / s;
  }
  void push(const Sound& s) {
    i = (i + 1) & 127;
    x[0][i] = float(s.exhaust);
    x[1][i] = float(s.intake);
    x[2][i] = float(s.block);
  }
  Sound read() const {
    double o[3];
    const int c = i - 2 * K + 1;
    for (int q = 0; q < 3; q++) {
      double y = 0.5 * x[q][c & 127];
      for (int k = 0; k < K; k++) y += h[k] * (double(x[q][(c + 2 * k + 1) & 127]) + x[q][(c - 2 * k - 1) & 127]);
      o[q] = y;
    }
    return {o[0], o[1], o[2]};
  }
};

}  // namespace engine
