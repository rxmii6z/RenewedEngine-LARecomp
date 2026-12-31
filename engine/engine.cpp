#include "engine.h"

#include <algorithm>
#include <cmath>

namespace engine {
namespace {

constexpr double R = 287, P0 = 101325, PI = 3.14159265358979323846;
constexpr double kFuelHeat = 39e6;   // J/kg
constexpr double kWall = 0.028;      // roughness of the exhaust pipes
constexpr double kCushion = 0.35;    // air the computer leaves when the foot is lifted
constexpr double kFlamePuffs = 1.2;  // the flame goes forward in puffs
constexpr double kBlowerRipple = 0.10;
constexpr double kMissed = 0.35, kPop = 0.5;  // cylinders that miss their firing, strength of the pops
constexpr int kAngles = 1440;                 // half degrees in a cycle

double clamp(double x, double a, double b) { return x < a ? a : x > b ? b : x; }
double soundSpeed(double T) { return std::sqrt(1.35 * R * T); }
double circle(double mm) { return PI * mm * mm / 4e6; }

/** The flow (kg/s) through a passage A between two waves: M|M| / (2 rho A^2) + Z M = D. Exact, and always stable. */
double flow(double D, double Z, double rho, double A) {
  const double k = 1 / (2 * rho * A * A);
  return 2 * D / (Z + std::sqrt(Z * Z + 4 * k * std::fabs(D)));
}

/** The same, but the gas cannot go through faster than sound. */
double choked(double D, double Z, double pUp, double T, double A) {
  const double M = flow(D, Z, pUp / (R * T), A), most = 0.685 * std::max(1e4, pUp) * A / std::sqrt(R * T), x2 = (M / most) * (M / most);
  return M / std::sqrt(std::sqrt(1 + x2 * x2));
}

}  // namespace

// ---------------------------------------------------------------- a pipe

void Pipe::init(double len, double area, double fs, double steep) {
  L = std::max(0.02, len);
  S = area;
  steepness = steep;
  fine = fineNext;
  kTemp = 0.003 * 48000 / fs;
  kMean = 0.0006 * 48000 / fs;
  int z = 32;
  while (z < L / 330 * fs * 1.4 + 8) z *= 2;
  a.assign(size_t(z), 0.f);
  b = a;
  m = z - 1;
  heat(600, fs);
  fresh = true;
}

void Pipe::heat(double T, double fs) {
  c = soundSpeed(T);
  Zwant = c / S;
  nWant = clamp(L / c * fs, 1.01, (m - 3) / 1.35);
  // the layer of gas that sticks to the wall (Kirchhoff), and the turbulence of the flow: the loss grows as the square root of the pitch
  const double r = channel > 0 ? channel : std::sqrt(S / PI), al = 3.0e-5 * (channel > 0 ? 1.0 : 1.6) * std::pow(T / 293, 0.35) / r;
  const double g1 = std::exp(-al * std::sqrt(100.0) * L), g2 = std::exp(-al * std::sqrt(3000.0) * L);
  // and the gas that rubs as it goes by (Darcy). In a bend it leaves the wall: that calms the resonances
  lossWant = (channel > 0 ? 1 : g1) * std::exp(-(rub * L / (2 * std::sqrt(S / PI)) + bends * L) * std::fabs(speed) / (2 * c));
  if (fresh) Z = Zwant, n = nWant, loss = lossWant, fresh = false;
  // one pole that is worth q at 3 kHz
  const double q = g2 / g1, w = 2 * PI * 3000 / fs, cw = std::cos(w);
  const double q2 = q * q, B = (1 - q2 * cw) / std::max(1e-9, 1 - q2);
  k = clamp(1 - (B - std::sqrt(std::max(0.0, B * B - 1))), 0.05, 1);
}

void Pipe::read() {
  if (!m) return;
  // the temperature slides: a step is heard as a tick
  n += (nWant - n) * kTemp;
  Z += (Zwant - Z) * kTemp;
  loss += (lossWant - loss) * kTemp;
  double d = n;
  // (before a turbine, what counts is how far the wave is from the mean pressure)
  if (steepness > 0)
    d = std::max(1.01, d * clamp(1 - steepness * 0.86 * (charged ? (la - mean) / std::max(0.5 * P0, P0 + 2 * mean) : la / P0), 0.65, 1.3));
  double x = between(a, d);
  la += (x - la) * k;
  x = between(b, n);
  lb += (x - lb) * k;
  mean += (0.5 * (la + lb) - mean) * kMean;  // (rubbing slows the flow down, it does not eat the mean pressure)
  oa = mean + (la - mean) * loss;
  ob = mean + (lb - mean) * loss;
}

// ---------------------------------------------------------------- a box

void Box::init(double lx, double ly, double lz, double q, double fmax, int most, std::vector<Port> where, double fs) {
  V = lx * ly * lz;
  Q = q;
  ports = std::move(where);
  struct Mode {
    double f;
    int l, m, n;
  };
  std::vector<Mode> v;
  for (int l = 0; l < 40; l++)
    for (int m = 0; m < 20; m++)
      for (int n = 0; n < 20; n++) {
        const double f = 0.5 * std::sqrt((l / lx) * (l / lx) + (m / ly) * (m / ly) + (n / lz) * (n / lz));
        if (f * 500 < fmax) v.push_back({f, l, m, n});
      }
  std::sort(v.begin(), v.end(), [](const Mode& a, const Mode& b) { return a.f < b.f; });
  if (int(v.size()) > most) v.resize(size_t(most));
  N = int(v.size());
  w.clear();
  P.assign(size_t(N), 0.f);
  X = cr = ci = P;
  for (const Mode& x : v) w.push_back(2 * PI * x.f);  // times c
  for (Port& p : ports) {
    p.f.clear();
    p.g.assign(size_t(N), 0.f);
    for (const Mode& x : v) {
      const double kt = 2 * PI * x.f * p.r;  // (a wide pipe does not hear the short waves)
      p.f.push_back(float(std::cos(PI * x.l * p.x) * std::cos(PI * x.m * p.y) * std::cos(PI * x.n * p.z) * std::exp(-kt * kt / 8) *
                          std::sqrt((x.l ? 2.0 : 1.0) * (x.m ? 2 : 1) * (x.n ? 2 : 1))));
    }
  }
  heat(500, fs);
}

void Box::heat(double T, double fs) {
  c0 = soundSpeed(T);
  for (int j = 0; j < N; j++) {
    const double wj = w[size_t(j)] * c0, hz = wj / 2 / PI,
                 qj = 1 / ((1 + hz / 500) / (Q * (1 + 60 / (hz + 20))) + 1 / (70 * std::sqrt(1 + hz / 300)));
    const double r = std::exp(-wj / 2 / qj / fs);
    cr[size_t(j)] = float(r * std::cos(wj / fs));
    ci[size_t(j)] = float(r * std::sin(wj / fs));
  }
  for (Port& p : ports) {
    p.G = 0;
    for (int j = 0; j < N; j++) {
      p.g[size_t(j)] = float(c0 * c0 / V / fs) * p.f[size_t(j)];
      p.G += 0.5 * p.g[size_t(j)] * p.f[size_t(j)];
    }
  }
}

void Box::advance() {
  float *p = P.data(), *x = X.data();
  const float *r = cr.data(), *s = ci.data();
  for (int j = 0; j < N; j++) {
    const float a = p[j] * r[j] - x[j] * s[j];
    x[j] = p[j] * s[j] + x[j] * r[j];
    p[j] = a;
  }
  for (Port& q : ports) {
    float y = 0;
    const float* f = q.f.data();
    for (int j = 0; j < N; j++) y += p[j] * f[j];
    q.p = y;
  }
}

// ---------------------------------------------------------------- from the sheet to the engine

Engine::Engine(const grw::json::Value& sheet, double fs, uint32_t seed, bool fine, int detail)
    : fs_(fs),
      dt_(1 / fs),
      step_(48000 / fs),
      half_(1 - std::pow(0.5, 48000 / fs)),
      blow_(1 - std::pow(0.78, 48000 / fs)),
      blockLen_(int(std::lround(fs / 1500))) {
  Pipe::fineNext = fine;
  rnd_.s = seed * 2654435761u | 1;
  for (int i = 0; i < 20; i++) rnd_.u();
  auto num = [](const grw::json::Value& v, const char* k, double d) { return v[k].number(d); };

  n_ = np_ = int(num(sheet, "cylinders", 4));
  rotors_ = int(num(sheet, "rotors", 0));
  if (rotors_ > 0)
    np_ = rotors_, n_ = 3 * rotors_, turns_ = 3;  // a rotary: each rotor carries three chambers, whose cycle takes three turns of the shaft
  idle_ = num(sheet, "idle", 800);
  redline_ = num(sheet, "redline", 6500);
  inertia_ = num(sheet, "inertia", 0.15);
  const auto& G = sheet["engine"];
  bore_ = num(G, "bore", 86) / 1000;
  stroke_ = num(G, "stroke", 86) / 1000;
  rod_ = num(G, "rod", rotors_ ? 1000 : 3.4) * stroke_ / 2;
  pistonArea_ = PI * bore_ * bore_ / 4;
  Vswept_ = pistonArea_ * stroke_;
  Vclear_ = Vswept_ / (num(G, "compression", 10) - 1);
  const auto& K = sheet["physics"];
  idleSpark_ = num(K, "idleSpark", 12);
  friction_ = num(K, "friction", 1.3);
  turb_ = num(K, "turbulence", 1);
  jetLaw_ = num(K, "jetLaw", 1.4);
  blockGain_ = num(K, "block", 1);
  overrunAir_ = num(K, "overrunAir", 0.3);
  cutsFuel_ = num(K, "fuelCut", 0) > 0;
  heatLoss_ = num(K, "heat", 1);
  burnTime_ = num(K, "burnTime", 1);
  variation_ = num(K, "variation", 1);
  pops_ = num(K, "pops", 0);
  popForce_ = kPop * num(K, "popForce", 1);
  popValve_ = num(K, "popValve", 0);
  popEvery_ = 0.05 * num(K, "popEvery", 1);
  dryClutch_ = num(K, "dryClutch", 0);
  const double steep = num(K, "steepness", 1);

  // the volume of the cylinder and the lift of the valves, every half degree (0 = top, firing)
  tV_.assign(kAngles + 2, 0.f);
  tdV_ = tE_ = tI_ = tX_ = tV_;
  const double rm = stroke_ / 2;
  const int valves = int(num(G, "valves", 4));
  const double ae = pistonArea_ * (valves >= 4   ? 0.155
                                   : valves == 3 ? 0.13
                                                 : 0.12),
               ai = pistonArea_ * (valves >= 4   ? 0.21
                                   : valves == 3 ? 0.19
                                                 : 0.165);
  const double centre = num(G, "lobeCentre", 110), de = num(G, "exCam", 260), di = num(G, "inCam", 260), le = num(G, "exLift", 2.6);
  vvt_ = num(G, "vvt", 0);
  for (int i = 0; i <= kAngles + 1; i++) {
    const double d = (i % kAngles) / 2.0, t = d * PI / 180, s = std::sin(t), q = std::sqrt(rod_ * rod_ - rm * rm * s * s);
    tV_[size_t(i)] = float(Vclear_ + pistonArea_ * (rm + rod_ - rm * std::cos(t) - q));
    tdV_[size_t(i)] = float(pistonArea_ * (rm * s + rm * rm * s * std::cos(t) / q));
    tX_[size_t(i)] = float(rm * s / rod_);
    // a rotary: ports in the housing, that the edge of the rotor uncovers. They open fast and wide. Shaft angles; the chamber goes 1.5 times slower
    if (rotors_) {
      tX_[size_t(i)] = 0;
      const auto port = [&](const char* k, double a, double b, double S0, double ramp) {
        const auto& v = G[k];
        const double A = v["area"].number(S0) * 1e-4, x0 = a + v["opens"].number(0) / 1.5, x1 = b + v["closes"].number(0) / 1.5,
                     w = v["ramp"].number(ramp) / 1.5;
        const double x = std::min((d - x0) / w, (x1 - d) / w);
        return x <= 0 ? 0.0 : A * (x >= 1 ? 1.0 : x * x * (3 - 2 * x));
      };
      tE_[size_t(i)] = float(port("exPort", 180, 360, 11, 40));
      tI_[size_t(i)] = float(port("inPort", 360, 540, 14, 50));
      continue;
    }
    auto lobe = [&](double at, double dur, double A, double shape) {
      const double x = (d - at) / dur + 0.5;
      if (x <= 0 || x >= 1) return 0.0;
      const double y = std::sin(PI * x);
      return A * std::min(1.0, 1.28 * std::pow(y, shape));
    };
    tE_[size_t(i)] = float(lobe(360 - centre, de, ae, le));
    tI_[size_t(i)] = float(lobe(360 + centre, di, ai, 2.6));
  }

  // the cylinders and their exhaust manifold
  cyl_.resize(size_t(n_));
  jets_.resize(size_t(n_));
  primary_.resize(size_t(np_));
  runner_.resize(size_t(np_));
  exSum_.assign(size_t(np_), 0.0);
  inSum_ = exNoise_ = inFlow_ = exSum_;
  const auto &C = sheet["manifold"], &lens = C["primaries"], &groups = C["groups"], &fireAt = G["fireAt"];
  const double Sp = circle(num(C, "d", 40));
  nc_ = 1;
  for (int k = 0; k < n_; k++) {
    Cylinder& c = cyl_[size_t(k)];
    c.th = std::fmod(1440 - (fireAt.isArray() ? fireAt[size_t(k)].number() : 720.0 * k / n_), 720.0);
    c.V = tV_[size_t(c.th * 2)];
    c.m = P0 * c.V / (R * 400);
    c.own = 1 + 0.02 * variation_ * rnd_.g();
    // the computer waits before it cuts the fuel, then cuts one cylinder after the other
    const double wait = pops_ > 0 ? 0.22 : 0.8;
    c.cutAt = wait + (wait > 0.25 ? 0.5 : 0.08) * ((k * 3 + k / 4) % n_) / n_;
    if (k < np_) {
      primary_[size_t(k)].init(lens[size_t(k)].number(0.35), Sp, fs, steep);
      group_.push_back(int(groups[size_t(k)].number(0)));
      nc_ = std::max(nc_, group_.back() + 1);
    }
    jets_[size_t(k)].rnd.s = uint32_t(77 + 991 * k);
    jets_[size_t(k)].gain = 1.6;
  }
  const double Ss = circle(num(C, "outD", 50));
  collector_.resize(size_t(nc_));
  for (int c = 0; c < nc_; c++) collector_[size_t(c)].init(num(C, "outL", 0.4) * (1 + 0.06 * c), Ss, fs, steep);

  // the line, piece by piece, with its real sizes
  const auto& pieces = sheet["line"];
  dual_ = sheet["dual"].string();
  const int nl = nc_ > 1 && dual_ != "" ? 2 : 1;
  for (int c = 0; c < nc_; c++) lineOf_.push_back(nl == 2 ? c : 0);
  lines_.resize(size_t(nl));
  for (int l = 0; l < nl; l++) {
    Line& L = lines_[size_t(l)];
    const double as = 1 + 0.03 * l;  // (the left and the right are never the same)
    double Sprev = Ss;
    for (size_t i = 0; i < pieces.size(); i++) {
      const auto& e = pieces[i];
      const std::string type = e["type"].string();
      const double len = num(e, "l", 0.4) * as, d = num(e, "d", 55);
      Piece x;
      x.L = len;
      x.S = circle(d);
      x.s.rnd.s = uint32_t(1234 + 77 * i + 5 * size_t(l)) * 7919 | 1;
      x.s.gain = 1.6;
      if (type == "pipe") {
        x.t.init(len, circle(d) * num(e, "n", 1), fs, steep);
        x.S = Sprev = x.t.S;
      } else if (type == "cat") {  // thousands of channels, a millimetre wide: the high notes die there
        x.kind = Piece::Cat;
        x.t.init(len / 2, x.S * 0.72, fs);
        x.t2.init(len / 2, x.S * 0.72, fs);
        x.t.channel = x.t2.channel = 1.1 / 2000;
        x.R = 32 * 3.4e-5 * len * 0.6 / (1.1e-3 * 1.1e-3) / (0.5 * x.S * 0.72);
      } else {  // a silencer: a pierced tube in a box full of wool
        x.kind = Piece::Muffler;
        const double Ly = std::sqrt(x.S) * 1.22, Lz = std::sqrt(x.S) / 1.22, Zt = 600 / Sprev;
        x.valve = num(e, "valve", 0);
        x.valveLog = std::log(1000 / std::max(1e-4, x.valve));
        x.valveWool = num(e, "valveWool", 2);
        x.closing = 0.35 / std::max(0.05, num(e, "valveClose", 0.35));
        x.vacuum = num(e, "valveVacuum", 0) > 0;
        std::vector<Box::Port> po{{0.43, 0.5, 0.5, 0.12 * len}};
        if (x.valve > 0) po.push_back({0.85, 0.5, 0.5, 0.08 * len});
        x.b.init(len, Ly, Lz, 4, 5000, 48, po, fs);
        x.t.init(len * 0.43, Sprev, fs);
        x.t2.init(len * 0.57, Sprev, fs);
        x.R = 0.35 * 600 / Sprev / num(e, "wool", 1);
        if (const double vo = num(e, "volume", 0) / 1000; vo > 0 && x.valve > 0) {
          x.V1 = 0.45 * vo;
          x.V2 = 0.55 * vo;
          x.Ip = num(e, "linkL", 0.12) / (Sprev * 0.8);
          x.Rp = num(e, "linkR", 0.3) * Zt;
          x.Rc = num(e, "baffleR", 0.4) * Zt;
        }
      }
      L.pieces.push_back(std::move(x));
    }
    L.Send = Sprev;
    L.jet.rnd.s = 4242 + 17 * uint32_t(l);
    L.jet.gain = 1.6;
  }

  if (const auto& U = sheet["turbo"]; U.isObject()) {
    const double wheel = num(U, "wheel", 44) / 1000, bar = num(U, "boost", 0.8);
    boost_ = bar * 1e5;
    wheelRadius_ = 0.5 * 1.45 * wheel;
    turboInertia_ = 0.8e-4 * std::pow(wheel / 0.046, 5);
    chargeVolume_ = num(U, "volume", 6) / 1000;
    whistle_ = num(U, "whistle", 1);
    turbineDamp_ = num(U, "damp", 4);  // the wheel lets the mean flow through, but slows its beats down
    // what it takes from the gas, against the turbine of a road car
    turbinePower_ = num(U, "power", 1);
    toAir_ = U["valve"].string() == "air";
    hasValve_ = U["valve"].string() != "none";
    seqRpm_ = num(U, "sequential", 0);
    // the map of the compressor: the speed it takes for that pressure, and its flow at best
    const double pr = 1 + bar * 1.12, dh = 1005 * 300 * (std::pow(pr, 0.2857) - 1) / 0.72;
    Uref_ = std::sqrt(dh / 0.62);
    auto air = [&](double rpm) { return 0.92 * n_ * Vswept_ * rpm / (60 * turns_) * P0 * (1 + bar) / (R * 325); };
    Mpeak_ = num(U, "map", 1) * (seqRpm_ > 0 ? 0.3 : 0.5) * (air(redline_) / nc_);
    AcL_ = 0.8 * circle(wheel * 1000) / (1 + 0.01 * wheel * 1000);
    // the turbine: small enough to give that boost at the revs of the sheet, wastegate shut
    const double ma = air(num(U, "fullAt", 4000)) / nc_,
                 x = ma * 1005 * 300 * (std::pow(1 + bar, 0.2857) - 1) / 0.70 / (0.66 * turbinePower_ * ma * 1.07 * 1150 * 1080);
    const double pt = std::pow(std::max(0.2, 1 - x), -4.0), y = (1 / pt - 0.528) / 0.472 > 0 ? (1 / pt - 0.528) / 0.472 : 0;
    turbineArea_ = ma * 1.07 * std::sqrt(R * 1080) / (0.685 * P0 * pt) / std::min(1.0, 1.15 * std::sqrt(std::max(0.05, 1 - std::pow(y, 2)))) *
                   clamp(1.22 - 0.4 * bar, 0.55, 1.1) * num(U, "housing", 1);  // a wider housing lets the beats through
    // an electric motor on the shaft, as on the racing turbos: it gives what a wide turbine does not take from the gas. 1 = all the work of the wheel
    motorMost_ = num(U, "motor", 0) * ma * 1005 * 300 * (std::pow(1 + bar, 0.2857) - 1) / 0.70;
    motorRpm_ = num(U, "fullAt", 4000);
    turbos_.resize(size_t(nc_));
    downpipe_.resize(size_t(nc_));
    Random q;
    q.s = 97531 + uint32_t(wheel * 1e6);
    for (int c = 0; c < nc_; c++) {
      Turbo& t = turbos_[size_t(c)];
      t.w = 0.15 * Uref_ / wheelRadius_;
      t.s.rnd.s = 5511 + 31 * uint32_t(c);
      t.h.rnd.s = 7177 + 13 * uint32_t(c);
      t.s.gain = t.h.gain = 1.6;
      for (double& k : t.k) k = std::exp(0.5 * q.u());
      downpipe_[size_t(c)].init(num(U, "downL", 0.5) * (1 + 0.05 * c), circle(num(U, "downD", 64)), fs, steep);
    }
    if (seqRpm_ > 0) {
      second_ = turbos_[0];
      second_.s.rnd.s = 9973;
      second_.h.rnd.s = 8887;
      for (double& k : second_.k) k = std::exp(0.5 * q.u());
    }
    for (Pipe& t : primary_) t.charged = true;
    for (Pipe& t : collector_) t.charged = true;
    dumpNoise_.rnd.s = 31337;
    dumpNoise_.gain = 1.6;
  }
  if (const auto& U = sheet["blower"]; U.isObject()) {
    blowerVol_ = num(U, "volume", 1.5) / 1000;
    blowerRatio_ = num(U, "ratio", 2.1);
    lobes_ = num(U, "lobes", 3);
    blowerGain_ = num(U, "gain", 1);
    pBlower_ = -0.6 * P0;
  }
  const double bends = num(K, "bends", 0);
  for (auto* v : {&primary_, &collector_, &downpipe_})
    for (Pipe& t : *v) t.rub = kWall, t.bends = bends;
  for (Line& L : lines_)
    for (Piece& x : L.pieces) {
      x.t.rub = x.t2.rub = kWall;
      if (x.kind == Piece::Tube) x.t.bends = bends;
    }

  // the intake: runners, plenum, throttle, airbox, air inlet
  const auto& A = sheet["intake"];
  const double Sr = circle(num(A, "runnerD", 40));
  for (int k = 0; k < np_; k++) {
    runner_[size_t(k)].init(num(A, "runnerL", 0.3) * (1 + 0.02 * ((k * 5) % 3 - 1)), Sr, fs);
    runner_[size_t(k)].heat(315, fs);
  }
  std::vector<Box::Port> pp;
  const auto& place = G["place"];
  for (int k = 0; k < np_; k++)
    pp.push_back({0.08 + 0.86 * ((place.isArray() ? place[size_t(k)].number() : (k * 2) % np_) + 0.5) / np_, 0.5, 0.2, 0.02});
  pp.push_back({0.02, 0.5, 0.55, 0.03});
  const double pl = num(A, "plenumL", 0.35), pd = num(A, "plenumD", 90) / 1000;
  plenum_.init(pl * 1.15, pd * 1.2, pd * 1.05, 14, 3000, 32, pp, fs);
  plenum_.heat(315, fs);
  throttleArea_ = circle(num(A, "throttle", 60)) * num(A, "throttles", 1) * 0.82;
  itb_ = num(A, "itb", 0) > 0;
  throttleEach_ = throttleArea_ / np_;
  if (itb_) {
    idleScale_ = clamp(0.85 * n_ * Vswept_ * 2 / turns_ / throttleArea_, 0.1, 1);
    idleAir_ *= idleScale_;
  }
  duct_.init(num(A, "ductL", 0.5), circle(num(A, "ductD", 65)), fs);
  duct_.heat(300, fs);
  const double al = num(A, "airboxL", 0.28), ad = num(A, "airboxD", 165) / 1000 * 0.886;
  airbox_.init(al, ad * 1.25, ad * 0.8, 9, 4000, 40, {{0.85, 0.5, 0.75, 0.03}, {0.12, 0.3, 0.3, 0.03}}, fs);
  airbox_.heat(300, fs);
  snorkel_.init(num(A, "snorkelL", 0.25), circle(num(A, "snorkelD", 62)), fs);
  snorkel_.heat(300, fs);
  throttleNoise_.rnd.s = 987654321;
  throttleNoise_.gain = 1.6;

  // The block: 56 modes from 300 to 7000 Hz. Each cylinder strikes them from its own place, so it does not sound like the next one.
  // A real block has hundreds of modes: the more of them (detail), the less it sounds like a few bells
  detail = std::max(1, std::min(6, detail));
  modes_ = 56 * detail;
  const double top = detail > 1 ? 12000 : 7000, each = 1 / std::sqrt(double(detail)), f0 = 330 * std::pow(0.0005 / Vswept_, 0.33);
  tickGain_ = num(K, "ticks", 0);
  tickDecay_ = 1 - std::pow(0.4, step_);
  ticks_.assign(size_t(n_ + 1), 0.0);
  force_ = forceSoft_ = ticks_;
  hits_.assign(size_t(modes_), 0.f);
  modeRe_ = modeIm_ = modeCos_ = modeSin_ = modeOut_ = hits_;
  modeIn_.assign(size_t(n_ + 1), hits_);
  Random q;
  q.s = 13579 + uint32_t(Vswept_ * 1e8) * 31u + uint32_t(n_);
  for (int j = 0; j < modes_; j++) {
    const double hz = f0 * std::pow(top / f0, (j + 0.45 * q.u()) / double(modes_ - 1)), Qb = 16 * (1 + 0.4 * q.u());
    const double r = std::exp(-PI * hz / Qb / fs), a = 2 * PI * hz / fs;
    modeCos_[size_t(j)] = float(r * std::cos(a));
    modeSin_[size_t(j)] = float(r * std::sin(a));
    modeOut_[size_t(j)] =
        float(q.u() > 0 ? 1 : -1) * float(std::min(1.0, std::pow(hz / 900, 0.9)) / (1 + std::pow(hz / 4200, 2)) / std::sqrt(Qb) * each);
    for (int k = 0; k <= n_; k++) modeIn_[size_t(k)][size_t(j)] = q.u() * 1.7f;
  }
  chainTeeth_ = 19 + 5 * q.u();
  fan_.rnd.s = 24680;
  fan_.gain = 1.6;
  fan_.tune(700, fs);

  w_ = wWant_ = wMean_ = idle_ * PI / 30;
  plenum_.P[0] = float(itb_ ? 0 : -0.62 * P0);
  slow();
}

// ---------------------------------------------------------------- what changes slowly: the computer, the temperatures, the noises

void Engine::slow() {
  const double dt = blockLen_ * dt_, rpm = wMean_ * 30 / PI;
  wWant_ = cmd_.rpm * PI / 30;
  throttle_ += (cmd_.throttle - throttle_) * std::min(1.0, dt * 40);
  wMean_ += (w_ - wMean_) * std::min(1.0, dt * 6);

  // idle control: the air it takes for the engine to run by itself
  const double er = (wWant_ - w_) / (idle_ * PI / 30), far = 0.3 + 0.7 * clamp((std::fabs(er) - 0.08) / 0.12, 0, 1);
  const bool idling = cmd_.throttle < 0.03 && rpm < idle_ * 1.6;
  dw_ += ((w_ - wLast_) / dt / (idle_ * PI / 30) - dw_) * std::min(1.0, dt * 25);  // how fast the revs change
  wLast_ = w_;
  // the cushion of air: with the foot lifted, the computer leaves some air and takes it away gently, or the engine would dive under its idle
  {
    const double most =
        idleAir_ / idleScale_ * (kCushion * clamp((rpm / idle_ - 1.05) / 0.6, 0, 1) + 1.5 * clamp((rpm - 2 * idle_) / redline_, 0, 1));
    cushion_ += (most - cushion_) * std::min(1.0, dt * (most > cushion_ ? 30 : 6));
  }
  // foot lifted at high revs: a real computer keeps a little air, or the empty cylinders would suck the exhaust back violently
  {
    const double A = overrunAir_ * 0.9 * n_ * Vswept_ * rpm / (60 * turns_) / std::sqrt(R * 305) / 0.685 / throttleArea_ *
                     (throttle_ < 0.1 && rpm > idle_ * 3 ? clamp((rpm / idle_ - 3) / 2, 0, 1) : 0);
    overrunOpen_ += (A - overrunOpen_) * std::min(1.0, dt * (A > overrunOpen_ ? 30 : 25));
  }
  if (idling) idleAir_ = clamp(idleAir_ + dt * 0.010 * idleScale_ * er, 0.0015 * idleScale_, 0.12);
  const double want = idleAir_ + idleScale_ * (idling ? clamp(0.012 * clamp(er, -0.4, 0.4) - 0.010 * far * clamp(dw_, -1.5, 0.3), -0.006, 0.02) : 0) +
                      std::max(cushion_ * idleScale_, overrunOpen_) + (1 - idleAir_) * std::pow(throttle_, 1.7);
  throttleWant_ += (clamp(want, 0.0015 * idleScale_, 1) - throttleWant_) * std::min(1.0, dt * 40);
  idleTrim_ = idling ? clamp(er * 35 - far * dw_ * 5, -8, 10) : 0;
  camShift_ += (vvt_ * clamp(1 - (rpm - 1.25 * idle_) / 1000, 0, 1) * clamp(1 - throttle_ / 0.15, 0, 1) - camShift_) * std::min(1.0, dt * 6);
  // the fuel is cut and comes back one cylinder after the other, never all at once
  const bool cut = cutsFuel_ && cmd_.throttle < 0.02 && w_ * 30 / PI / idle_ + 0.35 * std::min(0.0, dw_) > 1.7 && cmd_.rpm > idle_ * 1.3;
  cutTime_ = clamp(cutTime_ + (cut ? dt : -10 * dt), 0, 3);
  overrunTime_ = cut ? overrunTime_ + dt : 0;
  valveHold_ = pops_ > 0 && (cut || cmd_.cut) ? popValve_ : 0;
  phi_ = throttle_ > 0.8 ? 1.12 : 1;
  {
    const double ff = 700 + 0.35 * rpm;  // (the size of the puffs follows the revs)
    flameK_ = 1 - std::exp(-2 * PI * ff * dt_);
    flameRough_ = kFlamePuffs / std::sqrt(std::max(1e-3, flameK_ / (2 - flameK_)) / 3);
  }

  // temperatures: the gas cools down along the line. They slide: a jump of even 0.4 % is heard as a click
  const double m1 = std::max(0.0008, mFlow_ / double(lines_.size()));
  double T = Tport_;
  auto cool = [&](double L, double S) {
    const double D = std::sqrt(4 * S / PI), h = 14 + 75 * std::pow(m1 / 0.02, 0.8) * std::pow(0.05 / D, 1.8), Tw = 300 + 0.45 * (T - 300);
    T = Tw + (T - Tw) * std::exp(-PI * D * L * h / (m1 * 1150));
    return T;
  };
  auto speed = [&](double m, double Tg, double S) { return m * R * Tg / (P0 * S); };
  auto slide = [&](double& v, double to) {
    if (v <= 0) v = to;
    v += (to - v) * dt * 4;
  };
  {
    const double m0 = std::max(0.0002, mFlow_ / np_), S = primary_[0].S, D = std::sqrt(4 * S / PI), L = primary_[0].L;
    const double h = 14 + 75 * std::pow(m0 / 0.02 * 3, 0.8) * std::pow(0.05 / D, 1.8), Tw = 300 + 0.5 * (T - 300);
    auto at = [&](double x) { return Tw + (T - Tw) * std::exp(-PI * D * x * h / (m0 * 1150)); };
    slide(Tprimary_, at(0.06 + L / 2));
    for (Pipe& t : primary_) {
      t.speed = speed(std::max(mFlow_ / np_, t.Ma), Tprimary_, t.S);
      t.heat(Tprimary_, fs_);
    }
    T = at(0.06 + L);
  }
  cool(collector_[0].L + 0.1, collector_[0].S);
  slide(Tcollector_, T);
  for (Pipe& t : collector_) {
    t.speed = speed(std::max(mFlow_ / nc_, t.Ma), Tcollector_, t.S);
    t.heat(Tcollector_, fs_);
  }
  const bool starting = blocks_ < 2;
  if (!downpipe_.empty()) {
    T = 300 + (T - 300) * 0.92;
    cool(downpipe_[0].L, downpipe_[0].S);
    for (Pipe& t : downpipe_) {
      t.speed = speed(mFlow_ / nc_, T, t.S);
      if (!starting) Tdown_ += (T - Tdown_) * dt * 4;
      t.heat(starting ? T : Tdown_, fs_);
    }
    if (starting) Tdown_ = T;
    boostSlow(dt);
  }
  double Tl[24];
  size_t i = 0;
  for (Piece& x : lines_[0].pieces)
    if (i < 24) Tl[i++] = cool(x.L * (x.kind == Piece::Tube ? 1 : 0.6), x.S);
  slide(Tend_, T);
  for (Line& L : lines_) {
    i = 0;
    for (Piece& x : L.pieces) {
      const double Tn = i < 24 ? Tl[i] : T;
      if (starting) x.T = Tn;
      else slide(x.T, Tn);
      if (starting || (blocks_ + i) % 6 == 0) {  // (one piece in six each time)
        x.t.speed = x.t2.speed = x.t.channel > 0 ? 0 : speed(std::max(mFlow_ / double(lines_.size()), L.M), x.T, x.t.S > 0 ? x.t.S : 1);
        x.t.heat(x.T, fs_);
        if (x.t2.m) x.t2.heat(x.T, fs_);
        if (x.b.N) x.b.heat(x.T, fs_);
      }
      i++;
      x.s.tune(0.35 * x.U / std::sqrt(4 * x.S / PI) * 2.5 + 150, fs_);
    }
    L.jet.tune(0.35 * std::fabs(L.M) / (P0 / (R * T) * L.Send) / std::sqrt(4 * L.Send / PI) * 2 + 200, fs_);
  }
  for (int k = 0; k < n_; k++) {
    Cylinder& c = cyl_[size_t(k)];
    jets_[size_t(k)].tune(clamp(60 + 30 * mFlow_ / np_ / (0.45 * primary_[0].S), 60, 2000), fs_);
    // heat lost to the walls (Woschni)
    const double Tg = c.p * c.V / (std::max(1e-7, c.m) * R), piston = 2 * stroke_ * w_ / (2 * PI) * 2 / turns_;
    const double swirl = 2.28 * piston + (c.burning ? 0.00324 * Vswept_ / 0.0005 * 300 : 0);
    const double h =
        4.6 * std::pow(bore_, -0.2) * std::pow(c.p / 1000, 0.8) * std::pow(std::max(250.0, Tg), -0.55) * std::pow(std::max(0.5, swirl), 0.8);
    c.hA = heatLoss_ * h * (2.2 * pistonArea_ + 4 * c.V / bore_);
  }
  // the more gas goes by, the smaller the untidy part of the jet is against the puff (a law that was fitted, not proven: its power is on the sheet)
  jetNoise_ = turb_ * std::pow(std::max(1.0, mFlow_ / np_ / (0.45 * primary_[0].S) / 1.4), -jetLaw_);
  throttleNoise_.tune(1200, fs_);
  blocks_++;
}

void Engine::boostSlow(double dt) {
  // The wastegate holds the boost. It also watches how fast the pressure changes: without that it opens too late, shuts too late,
  // and the pressure swings
  const double e = (pCharge_ - boost_ * std::max(0.3, std::min(1.0, throttle_ * 1.3))) / boost_;
  if (motorMost_ > 0) {
    // (no more pressure than the air that goes through allows: at low revs the wheel would surge)
    const double x = clamp(wMean_ * 30 / PI / motorRpm_, 0, 1), miss = x * x - pCharge_ / boost_;
    const double want = motorMost_ * clamp(throttle_ * 1.3 - 0.4, 0, 1) * clamp(0.1 + 8 * miss - 0.4 * dCharge_, 0, 1.5);
    motor_ += (want - motor_) * std::min(1.0, dt * 15);
  }
  dCharge_ += ((pCharge_ - pChargeLast_) / dt / boost_ - dCharge_) * std::min(1.0, dt * 40);
  pChargeLast_ = pCharge_;
  gateInt_ = clamp(gateInt_ + dt * 1.2 * e, 0, 1);
  gate_ += (clamp(gateInt_ + 3 * e + 0.25 * dCharge_, 0, 1) - gate_) * std::min(1.0, dt * 25);
  // The dump valve, held open by the vacuum of the intake (with one throttle per cylinder, that vacuum is behind the throttles). Once open, it
  // shuts at a lower pressure, or it would chatter
  const double pull = pCharge_ - (itb_ ? -0.5 * P0 : plenum_.ports.back().p);
  const bool open = dump_ > 0.5;
  dump_ = hasValve_ && throttle_ < 0.25 && pull > (open ? 0.12e5 : 0.3e5) && pCharge_ > (open ? 0.012e5 : 0.08e5) ? 1 : 0;
  if (seqRpm_ > 0) {
    // the second turbo first gets a little gas to spin up, then its valve opens. It shuts at lower revs than it opened
    const double rpm = wMean_ * 30 / PI;
    seqWant_ = rpm > (seqWant_ > 0.5 ? seqRpm_ - 700 : seqRpm_) && throttle_ > 0.3 ? 1 : 0;
    seqOpen_ += (seqWant_ - seqOpen_) * std::min(1.0, dt * 7);
    share2_ = seqOpen_ + (1 - seqOpen_) * 0.14 * clamp((rpm - seqRpm_ + 1500) / 1000, 0, 1) * clamp(throttle_ * 2, 0, 1);
  }
  Tin_ += (310 + 22 * clamp(pCharge_ / 1e5, 0, 2) - Tin_) * std::min(1.0, dt * 3);
  dumpNoise_.tune(3200, fs_);
  for (Turbo& u : turbos_) {
    u.h.tune(clamp(1800 + 5000 * u.w * wheelRadius_ / Uref_ * 0.6, 1000, 7000), fs_);
    u.s.tune(1500, fs_);
  }
}

// ---------------------------------------------------------------- one cylinder: its gas, its valves, its flame. Returns its torque (N.m)

double Engine::cylinder(int k, double dth) {
  Cylinder& c = cyl_[size_t(k)];
  const double before = c.th;
  double th = before + dth;
  const bool wrapped = th >= 720;
  if (wrapped) th -= 720;
  c.th = th;
  const double u = th * 2;
  const size_t i = size_t(u);
  const double f = u - double(i);
  auto at = [&](const std::vector<float>& t) { return t[i] + (t[i + 1] - t[i]) * f; };
  const double V = at(tV_);
  double p = c.p, m = c.m, T = p * c.V / (m * R);
  const double g = clamp(1.40 - 5.5e-5 * T - 0.02 * c.xb, 1.25, 1.4), x = c.V / V - 1;
  p *= 1 + g * x * (1 + 0.5 * (g - 1) * x);
  c.V = V;

  // The fuel on the walls of the intake: when the computer cuts, it takes a few cycles to dry, and the mixture gets leaner little by little.
  // (With pops the fuel stays: a few cylinders miss their firing, and their mixture goes off in the exhaust)
  if (wrapped) {
    const bool cut = pops_ <= 0 && cutTime_ >= c.cutAt;
    if (pops_ > 0) c.film = cut ? 0 : 1;
    else c.film += ((cut ? 0 : 1) - c.film) * (cut ? 0.2 : 0.5);
  }

  // the spark. Before it, a look at what is in the cylinder
  if (th >= 600 && before < 600) {
    const double rpm = w_ * 30 / PI, load = clamp(m * R * 330 / (Vswept_ * P0), 0.1, 2);
    load_ += (load - load_) * 0.6 / n_;
    // the more burnt gas is left, the slower and the more fickle the flame
    const double stale = std::max(0.0, c.xb - 0.05), sg = variation_ * (0.025 + 0.32 * stale);
    c.dur = clamp((46 + 14 * rpm / redline_) * (1 + 1.6 * stale) * std::exp(sg * rnd_.g()), 32, 130) * std::pow(1 / std::max(0.35, load), 0.12);
    c.dur *= burnTime_;
    // at the best torque (half burnt 8 degrees after the top), later at idle to keep some in reserve
    const double best = 8 - 0.52 * c.dur - 4, idling = clamp((1.7 - rpm / idle_) / 0.5, 0, 1) * clamp(1 - throttle_ / 0.08, 0, 1);
    double s = best + 9 * std::max(0.0, load - 0.85);
    s += (std::max(s, -idleSpark_ - idleTrim_) - s) * idling;
    c.spark = 720 + s;
    if (c.spark >= 720) c.spark = 719.5;
    c.burnt = -1;
    c.luck = rnd_.g();
  }
  if (c.burnt < 0 && th >= c.spark && before < c.spark) {
    const double air = m * (1 - c.xb), fuel = std::min(c.fuel, air / 14.6), rich = fuel / std::max(1e-9, air / 14.6);
    const bool missed = pops_ > 0 && ((cutTime_ >= c.cutAt && c.miss > 0) || cmd_.cut);
    const bool lights = rich > (pops_ > 0 ? 0.584 : 0.25) && c.xb < 0.62 && !missed && !cmd_.cut;
    c.lost = missed ? c.fuel : 0;
    c.miss = pops_ > 0 && rnd_.u() * 0.5 + 0.5 < kMissed * pops_ * clamp(1.5 - overrunTime_ / 1.5, 0.1, 1) ? 1 : 0;
    c.fuel = 0;
    c.burnt = 0;
    if (lights) {
      c.burning = true;
      c.Q =
          fuel * kFuelHeat * 0.96 * clamp((rich - 0.2) / 0.38, 0, 1) * c.own * (1 + variation_ * (0.01 + 0.16 * std::max(0.0, c.xb - 0.08)) * c.luck);
    }
    // (the injector clicks once a cycle)
    force_[size_t(k)] += 0.0016 * (1 + 0.2 * rnd_.u());
    if (tickGain_ > 0) ticks_[size_t(k)] += 0.0022 * tickGain_ * (1 + 0.35 * rnd_.u());
  }
  if (c.burning) {
    double y = th - c.spark;
    if (y < 0) y += 720;
    y /= c.dur;
    const bool last = y >= 1.15;
    const double left = std::max(0.0, (last ? 1 : 1 - std::exp(-5 * y * y * y)) - c.burnt);
    c.puff += (flameRnd_.u() - c.puff) * flameK_;
    // (the flame goes forward in puffs, but everything burns in the end)
    const double d = last ? left : left * std::min(1.0, dth * 0.5 * std::max(0.0, 1 + flameRough_ * c.puff));
    c.burnt += d;
    if (last) {
      c.burning = false;
      c.burnt = 0;
      c.xb = 1;
    }
    p += (g - 1) / V * c.Q * d;
  }
  T = p * V / (m * R);
  p -= (g - 1) / V * c.hA * (T - 430) * dt_;

  // the exhaust valve opens on its pipe (on a rotary, the three chambers of a rotor go past the same port)
  const size_t po = size_t(k % np_);
  Pipe& pr = primary_[po];
  const double ae = at(tE_), b = pr.ob + (rotors_ ? 0.5 * pr.Z * (exSum_[po] - c.Mi) : 0);
  double M = 0, noise = 0;
  if (ae > 1e-8) {
    const double D = p - P0 - 2 * b;
    T = p * V / (m * R);
    M = flow(D, pr.Z, D > 0 ? p / (R * T) : P0 / (R * Tport_), ae);
    const double most = std::min(ae * std::max(p, P0) * 0.0404 / std::sqrt(D > 0 ? T : Tport_), m * 0.15 / dt_);
    M = clamp(M, -most, most);
    if (M > 0) {  // the jet at the valve: its momentum boils
      const double Uj = std::min(soundSpeed(T), M * R * T / (p * ae));
      noise = 0.55 * jetNoise_ * M * Uj / pr.S * jets_[size_t(k)].low();
    }
    const double dm = M * dt_;
    if (M > 0) {
      Tport_ += (clamp(T * 0.93, 400, 1350) - Tport_) * clamp(dm * 0.6 / (n_ * Vswept_), 0, 0.01);
      p -= g * R * T * dm / V;
    } else {
      p -= 1.35 * R * Tport_ * dm / V;
      if (!c.burning) c.xb = (c.xb * m - dm) / (m - dm);
    }
    m -= dm;
  }
  if (c.lost > 0 && ae > 1e-6) {  // the unburnt mixture goes out into the hot exhaust. When there is enough of it, it goes off
    unburnt_ += c.lost;
    c.lost = 0;
    if (unburnt_ > popAt_ * popEvery_ * Vswept_ && (popTime_ <= 0 || popTime_ > popBurn_ + 0.015)) {
      // (the more fuel, the more of it burns as a flame and not at once: one pop never covers the engine)
      const double most = 5e5 * Vswept_;
      popHeat_ = most * std::tanh(unburnt_ * kFuelHeat * 0.065 * popForce_ * (1 + 0.6 * rnd_.u()) / most);
      // the pocket fills a length of the pipe. The flame wrinkles and speeds up along it, faster in hot gas: a long one cracks, a small one ticks
      const double S = collector_[size_t(group_[po])].S, L = clamp(unburnt_ * 15.6 * R * Tcollector_ / P0 / S, 0.01, 2),
                   speed = clamp(30 * std::pow(Tcollector_ / 800, 1.5) * (1 + 5 * std::min(2.0, L / 0.3)) * (1 + 0.25 * rnd_.u()), 10, 350);
      const double from = (0.5 + 0.5 * rnd_.u()) * L;  // where it lights: two fronts, until the nearer end is reached
      popBurn_ = std::max(1.2e-4, std::max(from, L - from) / speed);
      popFront_ = std::min(from, L - from) / speed;
      popStop_ = 0.06 * popBurn_ + 4e-5;
      popRest_ = 0.003 + 0.015 * std::sqrt(std::min(1.0, unburnt_ / (0.05 * Vswept_)));
      const auto burnt = [](double x) { return 0.35 * x + 0.65 * (x < 0.5 ? x * x : x - 0.25); };
      popPeak_ = (0.33 / (1.33 * R * std::max(600.0, Tcollector_))) * popHeat_ / (popBurn_ * (burnt(1) + burnt(popFront_ / popBurn_)) + 0.5 * popStop_);
      popTime_ = dt_;
      popGroup_ = group_[po];
      unburnt_ = 0;
      const double q = 0.5 + 0.5 * rnd_.u();
      popAt_ = 0.5 + 5 * q * q * q;
    }
  }
  c.Me = b + pr.Z * M + noise;  // (written into the pipe by exhaust)
  c.Mi = M;
  if (rotors_) exNoise_[po] += noise;

  // the intake valve
  Pipe& ru = runner_[po];
  double ui = u - 2 * camShift_;
  if (ui < 0) ui += kAngles;
  const size_t ii = size_t(ui);
  const double ai = tI_[ii] + (tI_[ii + 1] - tI_[ii]) * (ui - double(ii)), a = ru.oa - (rotors_ ? 0.5 * ru.Z * (inSum_[po] - c.Ma) : 0);
  double Mi = 0;
  if (ai > 1e-8) {
    T = p * V / (m * R);
    const double D = P0 + 2 * a - p;
    Mi = flow(D, ru.Z, D > 0 ? std::max(2.5e4, P0 + 2 * a) / (R * Tin_) : p / (R * T), ai);
    const double pUp = D > 0 ? std::max(2e4, P0 + 2 * a) : p, most = ai * pUp * 0.0404 / std::sqrt(D > 0 ? Tin_ : T);
    Mi = clamp(Mi, -most, most);
    const double dm = clamp(Mi * dt_, -m * 0.15, m);
    Mi = dm / dt_;
    if (dm > 0) {
      double back = 0;
      if (c.back > 0) {
        back = std::min(dm, c.back);
        c.back -= back;
      }
      c.xb = (c.xb * m + back) / (m + dm);
      if (c.film > 0.02) c.fuel += (dm - back) / 14.6 * phi_ * c.film;
      m += dm;
      p += 1.39 * R * Tin_ * dm / V;
    } else {
      c.back -= dm * c.xb;
      m += dm;
      p += g * R * T * dm / V;
    }
  }
  if (rotors_) c.Ma = Mi, inFlow_[po] += Mi;
  else ru.write(plenum_.ports[size_t(k)].p, a - ru.Z * Mi);  // (the wave that goes down is set right in induction)
  c.m = std::max(m, 1e-7);
  c.p = p = std::max(p, 4000.0);
  c.xb = clamp(c.xb, 0, 1);

  // what strikes the block: the push of the gas, the piston that changes sides, the valves that sit down
  const double side = (p - P0) * pistonArea_ * at(tX_), revs = w_ / 80, size = pistonArea_ / 0.006;
  if (side * c.sideLast < 0 && before > 1) {
    const double slap = 0.0035 * std::sqrt(std::max(p, P0) / 1e6 * w_ / 80) * pistonArea_ / 0.006;
    force_[size_t(k)] += slap * (1 + 0.25 * rnd_.u());
  }
  c.sideLast = side == 0 ? c.sideLast : side;
  if (!rotors_ && tE_[i] <= 0 && tE_[size_t(before * 2)] > 0) {
    const double heavy = 0.0036 * size;
    force_[size_t(k)] += heavy * revs * (1 + 0.3 * rnd_.u());
    if (tickGain_ > 0) ticks_[size_t(k)] += 0.3 * heavy * tickGain_ * revs * (1 + 0.4 * rnd_.u());
  }
  if (!rotors_ && ai <= 0 && c.inLast > 0) {
    force_[size_t(k)] += 0.0030 * size * revs * (1 + 0.3 * rnd_.u());
    if (tickGain_ > 0) ticks_[size_t(k)] += 0.0015 * tickGain_ * size * revs * (1 + 0.4 * rnd_.u());
  }
  c.inLast = ai;
  c.dp = p - c.pLast;
  c.pLast = p;
  return (p - P0) * at(tdV_);
}

// ---------------------------------------------------------------- the pops

// A pocket of mixture burns in the pipe and swells: this is the gas it pushes (kg/s). The flame meets the end of the pocket at once, and that sudden
// stop is the crack. Then the hot gas has swollen too far and draws back a little, and what is left burns out in a rough rumble
double Engine::Pop() {
  const double t = popTime_, after = t - popBurn_ - popStop_, back = 2.5 * popBurn_ + 0.001;
  popTime_ += dt_;
  double y = 0;
  if (after < 0) {
    y = (t < popFront_ ? 2 : 1) * (0.35 + 0.65 * std::min(1.0, t / (0.5 * popBurn_)));
    if (t > popBurn_) y *= 0.5 * (1 + std::cos(PI * (t - popBurn_) / popStop_));
  } else {
    if (after < back) y = -0.15 * 2 * popBurn_ / back * std::pow(std::sin(PI * after / back), 2);
    if (after > 5 * popRest_) popTime_ = 0;
  }
  const double slow = 1 - std::exp(-2 * PI * 1200 * dt_);
  popRough_[0] += slow * (rnd_.u() / std::sqrt(slow) - popRough_[0]);
  popRough_[1] += slow * (popRough_[0] - popRough_[1]);
  if (after < 0) y *= std::max(0.2, 1 + 0.6 * popRough_[1]);  // it flickers: every pop its own
  else y += 0.35 * popRough_[1] * std::exp(-after / popRest_) * std::min(1.0, after / 0.0005);
  return popPeak_ * y;
}

// ---------------------------------------------------------------- the exhaust line

void Engine::exhaust() {
  // where the pipes meet, the pressure is the same for all, but each stream of gas loses its momentum there (Borda, as the square of the flow)
  rhoJoin_ += ((turbos_.empty() ? P0 : std::max(P0, P0 + turbos_[0].p3)) / (R * Tcollector_) - rhoJoin_) * 0.003 * step_;
  double pj[4] = {}, y[4] = {};
  auto borda = [&](double M, double S) { return std::fabs(M) / (2 * rhoJoin_ * S * S); };
  for (int k = 0; k < np_; k++) {
    Pipe& t = primary_[size_t(k)];
    const int c = group_[size_t(k)];
    t.yj = 1 / (t.Z + borda(t.Mj, t.S));
    pj[c] += 2 * t.oa * t.yj;
    y[c] += t.yj;
  }
  if (popTime_ > 0) {  // the unburnt fuel goes off: its gas pushes all at once
    pj[popGroup_] += Pop();
  }
  for (int c = 0; c < nc_; c++) {
    Pipe& t = collector_[size_t(c)];
    t.yj = 1 / (t.Z + 0.5 * borda(t.Mj, t.S));
    pj[c] = (pj[c] + 2 * t.ob * t.yj) / (y[c] + t.yj);
    t.Mj += (((pj[c] - 2 * t.ob) * t.yj) - t.Mj) * half_;
    t.Ma += (std::fabs(t.Mj) - t.Ma) * 3e-4 * step_;
  }
  for (int k = 0; k < np_; k++) {
    Pipe& t = primary_[size_t(k)];
    const double M = (2 * t.oa - pj[group_[size_t(k)]]) * t.yj;
    t.Mj += (M - t.Mj) * half_;
    t.Ma += (std::fabs(M) - t.Ma) * 3e-4 * step_;
    t.write(cyl_[size_t(k)].Me, t.oa - t.Z * M);
  }

  // the turbine: a narrow passage between the manifold and the downpipe. It swallows the beats, takes energy from the gas and gives it to the shaft
  for (size_t c = 0; c < turbos_.size(); c++) {
    Turbo& u = turbos_[c];
    Pipe &t = collector_[c], &d = downpipe_[c];
    const double p3 = std::max(3e4, P0 + 2 * t.oa - t.Z * u.Mt), p4 = std::max(3e4, P0 + 2 * d.ob + d.Z * u.Mt), rho3 = p3 / (R * Tcollector_);
    const double open = 1 + share2_ + 1.3 * gateOpen_, A = turbineArea_ * open, Rt = turbineDamp_ * d.Z;
    const double M = flow(2 * t.oa - 2 * d.ob + Rt * u.U, t.Z + d.Z + Rt, rho3, A), most = 0.685 * p3 * A / std::sqrt(R * Tcollector_),
                 x2 = (M / most) * (M / most);
    u.Mt = M / std::sqrt(std::sqrt(1 + x2 * x2));
    const double Ut = u.Mt / (rho3 * A);
    u.U += (u.Mt - u.U) * 4e-4 * step_;
    u.p3 += (p3 - P0 - u.p3) * 3e-4 * step_;
    const double work = u.Mt / open * 1150 * Tcollector_ * (p3 > p4 ? 1 - std::pow(p4 / p3, 0.25) : 0) * 0.66 * turbinePower_;
    auto spin = [&](Turbo& v, double gas) {
      v.w = clamp(v.w + dt_ * (gas - v.load) / (turboInertia_ * std::max(800.0, v.w)) - dt_ * v.w * 0.12, 300, 1.35 * Uref_ / wheelRadius_);
    };
    spin(u, work + motor_);
    if (seqRpm_ > 0) spin(second_, work * share2_);
    const double noise = 0.0006 * turb_ * rho3 * Ut * std::fabs(Ut) * u.s.low() * A / d.S;
    t.write(t.ob + t.Z * (pj[c] - 2 * t.ob) * t.yj, t.oa - t.Z * u.Mt);
    outEnd_[c] = d.ob + d.Z * u.Mt + noise;
  }

  std::vector<Pipe>& feed = turbos_.empty() ? collector_ : downpipe_;
  for (size_t l = 0; l < lines_.size(); l++) {
    Line& L = lines_[l];
    // the collectors that lead into this line
    double s = 0, q = 0;
    for (int c = 0; c < nc_; c++)
      if (lineOf_[size_t(c)] == int(l)) {
        s += feed[size_t(c)].oa / feed[size_t(c)].Z;
        q += 1 / feed[size_t(c)].Z;
      }
    // a and Z: the wave that arrives at the next joint, and the impedance of the pipe it comes from
    const double a0 = s / q;
    double a = a0, Z = 1 / q, toFeed = 0, Sin = feed[0].S;
    L.rho += (P0 / (R * L.pieces[0].T) - L.rho) * 0.003 * step_;
    const double rho = L.rho;
    Pipe* from = nullptr;
    auto sendBack = [&](double b) {
      if (from) from->b[size_t(from->i)] = float(b);
      else toFeed = b;
    };
    auto follow = [&](Pipe& t) {
      from = &t;
      a = t.oa;
      Z = t.Z;
    };
    // into a pipe: wider or narrower, with its loss and its noise
    auto enter = [&](Pipe& t, double lossK, Piece* noisy) {
      const double D = 2 * a - 2 * t.ob, S = std::min(Sin, t.S), M = flow(D, Z + t.Z, rho, S / std::sqrt(std::max(0.02, lossK))), U = M / (rho * S);
      double noise = 0;
      if (noisy) {
        noise = 0.00015 * turb_ * rho * U * std::fabs(U) * noisy->s.low();
        noisy->U += (std::fabs(U) - noisy->U) * 0.002 * step_;
      }
      sendBack(a - Z * M);
      t.write(t.ob + t.Z * M + noise, 0);
      follow(t);
    };
    for (Piece& x : L.pieces) {
      if (x.kind == Piece::Tube) {
        const bool wider = x.t.S > Sin * 1.3;
        enter(x.t, wider ? 0.5 : 0.05, wider ? &x : nullptr);
        Sin = x.t.S;
      } else if (x.kind == Piece::Cat) {
        enter(x.t, 0.5, &x);
        const double M = (2 * a - 2 * x.t2.ob) / (Z + x.t2.Z + x.R);
        sendBack(a - Z * M);
        x.t2.write(x.t2.ob + x.t2.Z * M, 0);
        follow(x.t2);
      } else {
        x.b.advance();
        enter(x.t, 0.05, nullptr);
        // the pierced tube: a part of the wave goes through the wool around it
        Box::Port& q = x.b.ports[0];
        const double y1 = 1 / Z, y2 = 1 / x.t2.Z;
        double pIn, pOut;
        if (x.valve > 0) {
          // it opens fast and shuts gently
          const double w0 = clamp((mFlow_ / double(lines_.size()) / 0.007 - 1) / 0.4, 0, 1) *
                            (x.vacuum ? clamp((load_ - 0.42) / 0.2, 0, 1) * clamp(throttle_ / 0.06, 0, 1) : 1);
          const double to = std::max(valveHold_, w0 * w0 * (3 - 2 * w0));
          x.open += (to - x.open) * (to > x.open ? 0.0004 : 0.00006 * x.closing) * step_;
          const double w = x.open, gd = y1 * x.valve * std::exp(w * x.valveLog);
          // two points, the entry and the exit, joined by the valve (gd). Only positive resistances: it cannot make energy, whatever the sheet says
          auto solve = [&](double a11, double a22, double b1, double b2) {
            const double det = a11 * a22 - gd * gd;
            pIn = (b1 * a22 + gd * b2) / det;
            pOut = (a11 * b2 + gd * b1) / det;
          };
          if (x.V1 > 0) {
            const double kp = 0.5 * dt_ * 1.35 * 287 * x.T, G1 = kp / x.V1, G2 = kp / x.V2, gA = w / (x.R + q.G), c1 = (1 - w) / (x.Rc + G1),
                         c2 = (1 - w) / (x.Rc + G2);
            solve(y1 + gA + c1 + gd, y2 + c2 + gd, 2 * a * y1 + q.p * gA + x.p1 * c1, 2 * x.t2.ob * y2 + x.p2 * c2);
            x.b.push(0, (pIn - q.p) * gA);
            const double m1 = (pIn - x.p1) * c1, m2 = (x.p2 - pOut) * c2;
            x.m12 = (x.m12 + dt_ / x.Ip * (x.p1 - x.p2)) / (1 + dt_ * x.Rp / x.Ip);
            x.p1 += 2 * G1 * (m1 - x.m12);
            x.p2 += 2 * G2 * (x.m12 - m2);
          } else {
            Box::Port& o = x.b.ports[1];
            const double Rf = x.R * (w + (1 - w) * x.valveWool), g1 = 1 / (Rf + q.G), g2 = (1 - w) / (Rf + o.G);
            solve(y1 + g1 + gd, y2 + g2 + gd, 2 * a * y1 + q.p * g1, 2 * x.t2.ob * y2 + o.p * g2);
            x.b.push(0, (pIn - q.p) * g1);
            x.b.push(1, (pOut - o.p) * g2);
          }
        } else {
          const double y3 = 1 / (x.R + q.G);
          pIn = pOut = (2 * a * y1 + 2 * x.t2.ob * y2 + q.p * y3) / (y1 + y2 + y3);
          x.b.push(0, (pIn - q.p) * y3);
        }
        sendBack(pIn - a);
        const double U = (a - (pIn - a)) * y1 / (rho * x.t.S);
        x.U += (std::fabs(U) - x.U) * 0.002 * step_;
        x.t2.write(pOut - x.t2.ob + 0.0006 * turb_ * rho * U * std::fabs(U) * x.s.low(), 0);
        follow(x.t2);
        Sin = x.t2.S;
      }
    }
    // out in the open: the jet loses its momentum (Bernoulli), the rest bounces back, the less so the higher the note (Levine-Schwinger)
    L.rhoEnd += (P0 / (R * Tend_) - L.rhoEnd) * 0.003 * step_;
    const double rf = L.rhoEnd, M = flow(2 * a, Z, rf, L.Send * (a > 0 ? 1 : 0.8)), r0 = std::sqrt(L.Send / PI);
    L.lp += (a - Z * M - L.lp) * (1 - std::exp(-std::sqrt(1.35 * P0 / rf) / (r0 * 1.1) * dt_));
    sendBack(L.lp);
    const double Mout = (a - L.lp) / Z, U = Mout / (rf * L.Send);
    L.M += (std::fabs(Mout) - L.M) * 0.003 * step_;
    // a small source: p = rho / (4 pi r) dQ/dt. The noise of the jet grows as U^3 (Lighthill, Curle)
    const double dQ = (Mout - L.Mlast) / dt_ / rf;
    L.Mlast = Mout;
    const double jet = 0.0008 * turb_ * rf * std::sqrt(4 * L.Send / PI) * U * U * std::fabs(U) / 340 * L.jet.tick();
    outEx_ += (l == 0 ? 1.0 : 0.72) * (1.2 / (4 * PI) * dQ + jet);  // (the second exit is further from the ear)
    for (int c = 0; c < nc_; c++)
      if (lineOf_[size_t(c)] == int(l)) {
        Pipe& t = feed[size_t(c)];
        t.write(turbos_.empty() ? t.ob + t.Z * (pj[c] - 2 * t.ob) * t.yj : outEnd_[size_t(c)], toFeed + a0 - t.oa);
      }
  }
  // an H or an X pipe: the two lines talk to each other at the end of their first pipe
  if (lines_.size() == 2 && (dual_ == "h" || dual_ == "x")) {
    const float q = float(dual_ == "x" ? 0.3 : 0.15);
    Pipe &t0 = lines_[0].pieces[0].t, &t1 = lines_[1].pieces[0].t;
    float &a0 = t0.a[size_t(t0.i)], &a1 = t1.a[size_t(t1.i)];
    const float m0 = a0;
    a0 += q * (a1 - a0);
    a1 += q * (m0 - a1);
  }
}

// ---------------------------------------------------------------- the intake, with its turbo or its supercharger

void Engine::induction() {
  throttleOpen_ += (throttleWant_ - throttleOpen_) * 0.006 * step_;
  const double Zp = 1;
  auto hiss = [&](double M, double A) {
    const double Uj = std::min(320.0, std::fabs(M) / (1.2 * std::max(A, 1e-7))), Ud = std::fabs(M) / (1.2 * throttleArea_);
    return 0.02 * turb_ * std::fabs(M) * std::max(0.0, Uj - Ud) / duct_.S * throttleNoise_.low();
  };
  for (int k = 0; k < np_; k++) {
    Pipe& r = runner_[size_t(k)];
    Box::Port& q = plenum_.ports[size_t(k)];
    const double D = q.p - 2 * r.ob;
    const double M =
        itb_ ? choked(D, r.Z + q.G, D > 0 ? P0 + q.p : std::max(2e4, P0 + 2 * r.ob), 305, throttleEach_ * throttleOpen_) : D / (r.Z + q.G);
    plenum_.push(k, -M);
    r.a[size_t(r.i)] = float(r.ob + r.Z * M);
  }

  Box::Port& q = plenum_.ports[size_t(np_)];
  const double A = throttleArea_ * (itb_ ? 1 : throttleOpen_);
  double Mduct = 0, noise = 0, extra = 0;  // what is drawn at the end of the duct, the noise there, and what sounds straight under the bonnet
  if (!turbos_.empty()) {
    const double D = pCharge_ - q.p;
    Mthrottle_ = choked(D, q.G + Zp, D > 0 ? P0 + pCharge_ : P0 + q.p, Tin_ + 8, A);
    plenum_.push(np_, Mthrottle_);
    dumpOpen_ += (dump_ - dumpOpen_) * (dump_ > dumpOpen_ ? 0.004 : 0.0012) * step_;
    gateOpen_ += (gate_ - gateOpen_) * 0.0005 * step_;
    // the air that the dump valve gives back raises the pressure in front of the wheel
    const double Ad = 3.4e-4 * dumpOpen_, pa = 2 * duct_.oa - duct_.Z * Mwheels_;
    Mdump_ = dumpOpen_ > 1e-4 ? choked(pCharge_ - (toAir_ ? 0 : pa), Zp + (toAir_ ? 0 : duct_.Z), P0 + std::max(0.0, pCharge_), 330, Ad) : 0;
    const double p1 = std::max(5e4, P0 + 2 * duct_.oa - duct_.Z * (Mwheels_ - (toAir_ ? 0 : Mdump_)));
    double Mc = 0;
    auto wheel = [&](Turbo& u, double open) {  // open: the valve after it (1 = always joined)
      const double U = u.w * wheelRadius_, y = U / Uref_, dh = 0.62 * U * U * 0.72 / (1005 * 300);
      double x = u.Mc / (Mpeak_ * std::max(0.08, y));
      if (x > 1) x = 1 + (x - 1) * 0.25;
      x = clamp(x, -1.2, 2.2);
      // The pressure grows with the speed, and collapses when too little air goes through (surge). With the dump valve open each wheel keeps a
      // free passage: without that they surged, and the weaker of two turbos suddenly blew backwards
      const double z = 2 * x - 1, f0 = 0.45 + 0.275 * (1 + 1.5 * z - 0.5 * z * z * z);
      const double f = x < 1 ? f0 + std::max(dumpOpen_, seqOpen_) * (1 + 0.15 * (1 - x) - f0) : f0, pr = std::pow(1 + dh * std::max(0.0, f), 3.5);
      u.Mc = clamp(u.Mc + dt_ * AcL_ * (p1 * pr - P0 - pCharge_ * open), open < 1 ? 0 : -0.6 * Mpeak_, 4 * Mpeak_);
      Mc += open * u.Mc;
      u.load = 1005 * 300 * std::fabs(u.Mc) * (0.62 * U * U / (1005 * 300)) * clamp(1.12 - 0.12 * x, 0.6, 1.3);
      // the whistle: no two blades are quite the same, so the shaft is heard at its own speed. And the breath of the wheel around it
      u.phase += u.w * dt_ / (2 * PI);
      if (u.phase >= 1) u.phase -= 1;
      if (whistle_ > 0) {
        const double hz = u.w / (2 * PI);
        double t = 0;
        for (int h = 1; h <= 6; h++)
          if (hz * h < 17000) t += u.k[h] / (h * h) * std::sin(2 * PI * h * u.phase);
        extra += whistle_ * (y * y * y) * (0.45 * t + 0.30 * clamp(u.Mc / Mpeak_, 0, 2) * u.h.tick());
      }
    };
    for (Turbo& u : turbos_) wheel(u, 1);
    if (seqRpm_ > 0) wheel(second_, std::min(0.999, seqOpen_));
    pCharge_ = clamp(pCharge_ + dt_ * 1.4 * R * 325 / chargeVolume_ * (Mc - Mthrottle_ - Mdump_), -0.7 * P0, 3.5 * P0);
    Mwheels_ = Mc;
    Mduct = Mc - (toAir_ ? 0 : Mdump_);
    if (Mdump_ > 0 && whistle_ > 0) {
      const double U = std::min(330.0, Mdump_ / (1.1 * std::max(Ad, 1e-6))), j = 26 * Mdump_ * U / 330 * dumpNoise_.tick();
      if (toAir_) extra += whistle_ * j;
      else noise += whistle_ * 0.35 * j * duct_.Z * 1e-3;
    }
  } else if (blowerVol_ > 0) {
    // a supercharger with lobes swallows the same volume at each turn, after the throttle. At idle a bypass lets it turn for nothing
    const double turns = w_ / (2 * PI) * blowerRatio_;
    blowerPhase_ += turns * lobes_ * dt_;
    if (blowerPhase_ >= 1) blowerPhase_ -= std::floor(blowerPhase_);
    auto lobe = [&](int h, double at) { return std::sin(2 * h * PI * blowerPhase_ + at); };
    const double pUp = std::max(5e3, P0 + pBlower_), good = clamp(0.94 - 0.10 * (P0 + q.p) / pUp * 0.35, 0.4, 0.94);
    Mblower_ = pUp / (R * 312) * blowerVol_ * turns * good * (1 + kBlowerRipple * (lobe(1, 0) + 0.6 * lobe(2, 0.7) + 0.25 * lobe(3, 1.9)));
    const double Aby = 9e-4 * std::pow(1 - clamp(throttle_ * 1.4, 0, 1), 1.5) + 1e-7;
    const double Mby = choked(q.p - pBlower_, q.G + Zp, P0 + std::max(q.p, pBlower_), 320, Aby), D = 2 * duct_.oa - pBlower_;
    Mthrottle_ = choked(D, duct_.Z + Zp, D > 0 ? P0 + 2 * duct_.oa : P0 + pBlower_, 305, A);
    noise = hiss(Mthrottle_, A);
    pBlower_ = clamp(pBlower_ + dt_ * 1.4 * R * 305 / chargeVolume_ * 3 * (Mthrottle_ + Mby - Mblower_), -0.95 * P0, P0);
    plenum_.push(np_, Mblower_ - Mby);
    Mduct = Mthrottle_;
    extra += blowerGain_ * 0.8 * std::pow(turns / 200, 1.2) * (0.35 + 0.65 * clamp((P0 + q.p) / pUp - 1, 0, 1)) *
             (0.5 * lobe(1, 0) + lobe(2, 0.7) + 0.4 * lobe(3, 1.9) + 0.2 * lobe(4, 0.3));
  } else if (itb_) {  // the plenum is open to the air, at the end of the duct
    Mduct = Mthrottle_ = choked(2 * duct_.oa - q.p, duct_.Z + q.G, P0, 305, duct_.S);
    plenum_.push(np_, Mthrottle_);
    noise = hiss(mFlow_, throttleArea_ * throttleOpen_) * 0.5;
  } else {  // the throttle, nearly shut at idle: the air goes through at the speed of sound, and no wave comes back up
    const double D = 2 * duct_.oa - q.p, pUp = D > 0 ? P0 + 2 * duct_.oa - duct_.Z * std::max(0.0, Mthrottle_) : P0 + q.p;
    Mduct = Mthrottle_ = choked(D, duct_.Z + q.G, pUp, 305, A);
    noise = hiss(Mthrottle_, A);
    plenum_.push(np_, Mthrottle_);
  }

  // up the duct, through the airbox, and out by the snorkel
  Box::Port &b0 = airbox_.ports[0], &b1 = airbox_.ports[1];
  const double Md = (b0.p - 2 * duct_.ob) / (duct_.Z + b0.G);
  airbox_.push(0, -Md);
  duct_.write(duct_.ob + duct_.Z * Md, duct_.oa - duct_.Z * Mduct + noise);
  const double Ms = (2 * snorkel_.oa - b1.p) / (snorkel_.Z + b1.G);
  airbox_.push(1, Ms);
  const double rb = -0.96 * snorkel_.ob;
  snorkel_.write(rb, snorkel_.oa - snorkel_.Z * Ms);
  const double Mo = (rb - snorkel_.ob) / snorkel_.Z, dq = (Mo - Msnorkel_) / dt_;
  Msnorkel_ = Mo;
  outIn_ = dq + 4 * PI * extra;
}

// ---------------------------------------------------------------- one sample

Sound Engine::next() {
  if (left_-- <= 0) {
    left_ = blockLen_ - 1;
    slow();
  }
  for (auto* v : {&primary_, &collector_, &downpipe_, &runner_})
    for (Pipe& t : *v) t.read();
  duct_.read();
  snorkel_.read();
  for (Line& L : lines_)
    for (Piece& x : L.pieces) {
      x.t.read();
      if (x.t2.m) x.t2.read();
    }
  plenum_.advance();
  airbox_.advance();

  const double dth = w_ * dt_ * 180 / PI * (2 / turns_);
  const auto chambers = [&](size_t p, auto&& f) {
    for (int k = int(p); k < n_; k += np_) f(cyl_[size_t(k)]);
  };
  if (rotors_)
    for (size_t p = 0; p < size_t(np_); p++) {
      exSum_[p] = inSum_[p] = exNoise_[p] = inFlow_[p] = 0;
      chambers(p, [&](Cylinder& c) { exSum_[p] += c.Mi, inSum_[p] += c.Ma; });
    }
  double torque = 0, out = 0;
  for (int k = 0; k < n_; k++) {
    torque += cylinder(k, dth);
    out += std::max(0.0, cyl_[size_t(k)].Mi);
  }
  mFlow_ += (out - mFlow_) * 2e-4 * step_;
  if (rotors_) {
    torque *= 2 / turns_;
    for (size_t p = 0; p < size_t(np_); p++) {
      double M = 0;
      chambers(p, [&](Cylinder& c) { M += c.Mi; });
      Pipe &t = primary_[p], &r = runner_[p];
      cyl_[p].Me = t.ob + t.Z * M + exNoise_[p];
      r.write(plenum_.ports[p].p, r.oa - r.Z * inFlow_[p]);
    }
  }
  outEx_ = 0;
  exhaust();
  induction();

  // The crankshaft turns freely, the game (or the gearbox) only holds it loosely. At idle it breathes within 10 %; beyond that it is held back, and
  // never stalls. Off idle the revs asked for are held closely: a surge of the turbo or a resonance must not make the pitch waver
  const double rpm = w_ * 30 / PI, rub = (friction_ + 0.12 * rpm / 1000 + 0.045 * rpm * rpm / 1e6) * 0.85 * n_ * Vswept_ * 1e5 / (2 * PI * turns_);
  const bool idling = cmd_.throttle < 0.03 && cmd_.rpm < idle_ * 1.15 && rpm < idle_ * 1.4;
  const double net = torque - rub, k = idling ? 2.0 + 10 * clamp((std::fabs(rpm / idle_ - 1) - 0.1) / 0.15, 0, 1) : 40;
  integ_ = idling ? integ_ * (1 - 5e-4 * step_) : integ_ + dt_ * 500 * (wWant_ - w_);
  if (idling) hold_ *= 1 - 5e-4 * step_;
  else hold_ += (net - hold_) * (1.5e-4 * step_);
  w_ += dt_ * ((net - hold_) / inertia_ + k * (wWant_ - w_) + integ_);
  w_ = std::max(w_, 15.0);

  // A dry clutch: its discs have some play in their basket. At a standstill each firing jolts the crankshaft and they rattle from one side to the
  // other; as soon as the engine pulls, the torque holds them
  if (dryClutch_ > 0) {
    const double acc = (w_ - wPrev_) / dt_;
    for (Disc& d : discs_) {
      d.v += dt_ * (-acc - d.v * 6 + 4000 * throttle_);
      d.x += dt_ * d.v;
      if (std::fabs(d.x) > d.play) {
        const double hit = std::fabs(d.v);
        d.x = d.x > 0 ? d.play : -d.play;
        d.v *= -0.35;
        if (hit > 0.4) ticks_[size_t(n_)] += dryClutch_ * 0.012 * hit * (1 + 0.3 * rnd_.u());
      }
    }
  }
  wPrev_ = w_;

  // the block
  chainPhase_ += w_ * dt_ / (2 * PI) * chainTeeth_;
  const auto soften = [&](size_t c) {
    forceSoft_[c] += (force_[c] - forceSoft_[c]) * blow_;
    force_[c] *= 1 - blow_;
  };
  for (int c = 0; c < n_; c++) soften(size_t(c));
  if (chainPhase_ >= 1) {
    chainPhase_ -= 1;
    force_[size_t(n_)] += 0.0009 * w_ / 80 * (1 + 0.5 * rnd_.u());
  }
  soften(size_t(n_));
  std::fill(hits_.begin(), hits_.end(), 0.f);
  float* in = hits_.data();
  for (int c = 0; c <= n_; c++) {
    const size_t i = size_t(c);
    const float e = float((forceSoft_[i] * 40 + ticks_[i] * 40) * step_ + (c < n_ ? cyl_[i].dp * pistonArea_ * 3.5e-4 : 0));
    ticks_[i] *= 1 - tickDecay_;
    const float* to = modeIn_[i].data();
    for (int j = 0; j < modes_; j++) in[j] += to[j] * e;
  }
  float *re = modeRe_.data(), *im = modeIm_.data(), y = 0;
  const float *co = modeCos_.data(), *si = modeSin_.data(), *gain = modeOut_.data();
  for (int j = 0; j < modes_; j++) {
    const float a = re[j] * co[j] - im[j] * si[j] + in[j];
    im[j] = re[j] * si[j] + im[j] * co[j];
    re[j] = a;
    y += a * gain[j];
  }
  const double block = y + fan_.tick() * 0.004 * w_ / 80;  // and the fan, the belt, the air they stir
  return {outEx_, outIn_ / (4 * PI), block * 0.07 * blockGain_};
}

}  // namespace engine
