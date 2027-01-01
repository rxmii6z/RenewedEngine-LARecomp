#include "voice.h"

#include <algorithm>
#include <cmath>

namespace engine {
namespace {

grw::json::Value g_leveler;

// where the ear is: 3 m behind the tail pipes, 6 m from the engine, with the sound that bounces off the road
struct Path {
  double away, height, through;  // through: what the bonnet lets out
  double direct, bounced, late;  // two distances, and the delay between them (s)
  Path(double a, double h, double t)
      : away(a), height(h), through(t), direct(std::hypot(a, h - 1.4)), bounced(std::hypot(a, h + 1.4)), late((bounced - direct) / 343) {}
};
const Path kPaths[3] = {{3, .3, 1}, {6, .7, .7}, {6, .5, .8}};  // the exhaust, the intake, the block
constexpr double kLevel = 1.33;                                 // as loud as 0.2.0 in the game

}  // namespace

void Voice::SetLeveler(const grw::json::Value& j) { g_leveler = j; }

std::unique_ptr<grw::GuestEngine> Voice::Make(const grw::CarSpec& car, double fs, uint32_t seed, int quality) {
  const grw::json::Value* sheet = car.raw.find("live");
  if (!sheet || fs < 40000) return nullptr;
  return std::make_unique<Voice>(*sheet, fs, seed ? seed : 1, quality);
}

Voice::Voice(const grw::json::Value& sheet, double fs, uint32_t seed, int quality)
    : fs_(fs),
      quality_(quality > 3 && sheet["cylinders"].number() >= 10 ? 3 : quality),
      engine_(sheet,
              quality_ > 3   ? 4 * fs
              : quality_ > 2 ? 2 * fs
                             : fs,
              seed, quality_ > 1, quality_ > 2 ? 4 : 1) {
  level_.Set(g_leveler, fs);
  rpm_ = sheet["idle"].number(800);
  engine_.command({rpm_, 0, false});
  for (int i = 0; i < int(2.5 * fs); i++) level_(Ear(Next()));  // it is already running when the car arrives
}

Sound Voice::Next() {
  if (quality_ < 3) return engine_.next();
  out_.push(Half());
  out_.push(Half());
  return out_.read();
}
Sound Voice::Half() {
  if (quality_ < 4) return engine_.next();
  half_.push(engine_.next());
  half_.push(engine_.next());
  return half_.read();
}

double Voice::Ear(const Sound& s) {
  const double x[3] = {s.exhaust, s.intake, s.block};
  double y = 0;
  i_ = (i_ + 1) & 63;
  for (int k = 0; k < 3; k++) {
    const Path& p = kPaths[k];
    past_[k][i_] = float(x[k]);
    const double q = p.late * fs_, u = q - int(q);
    const int j = i_ - int(q);
    y += p.through * (x[k] / p.direct + 0.3 * (past_[k][j & 63] * (1 - u) + past_[k][(j - 1) & 63] * u) / p.bounced);
  }
  return y;
}

void Voice::render(const grw::SynthOut& o, int n, const grw::EngineParams& p) {
  // (during a gear change the game cuts the torque, not the pedal)
  const double rpm = std::max(60.0, p.rpm), throttle = std::clamp(p.throttle, 0.0, 1.0) * std::clamp((p.load + 0.1) / 0.14, 0.0, 1.0);
  // a car that arrives at speed: the engine takes its revs in silence
  if (first_ || std::fabs(rpm - rpm_) > 0.12 * std::max(rpm, rpm_)) {
    first_ = ready_ = false;
    open_ = 0;
    waited_ = 0;
    rpm_ = rpm;
    throttle_ = throttle;
  }
  const double dr = (rpm - rpm_) / n, dt = (throttle - throttle_) / n;
  if (throttle > throttle_ + 0.01) level_.FootDown();
  if (!ready_) {
    waited_ += n;
    ready_ = std::fabs(engine_.rpm() - rpm) < 0.03 * rpm || waited_ > 0.5 * fs_;
  }
  for (int i = 0; i < n; i++) {
    rpm_ += dr;
    throttle_ += dt;
    // the limiter: the ignition skips twelve times a second
    limiter_ = p.limiter ? limiter_ + 1 / fs_ : 0;
    if (limiter_ > 0.085) limiter_ -= 0.085;
    if (cut_ > 0) cut_--;
    engine_.command({rpm_, throttle_, cut_ > 0 || (p.limiter && limiter_ < 0.045)});
    if (ready_) open_ = std::min(1.0, open_ + 1 / (0.04 * fs_));
    const float y = float(level_(Ear(Next())) * open_ * kLevel);
    if (o.mono) o.mono[i] = y;
    if (o.ex) o.ex[i] = y;
    for (float* other : {o.in, o.mech, o.blast, o.blastEx, o.blastIn})
      if (other) other[i] = 0;
  }
  rpm_ = rpm;
  throttle_ = throttle;
}

}  // namespace engine
