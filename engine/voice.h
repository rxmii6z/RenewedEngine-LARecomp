// A car on the simulation of engine.h: the engine, the ear behind the car, and the leveler. RenewedEngine plays it in place of its own synth.
#pragma once
#include <cstdint>

#include "engine.h"
#include "grw/engine_synth.h"
#include "leveler.h"

namespace engine {

class Voice : public grw::GuestEngine {
 public:
  /** leveler.json, once, before the first sound */
  static void SetLeveler(const grw::json::Value& j);
  /** for grw::EngineSynth::makeGuest: the cars whose profile has a "live" sheet get this simulation, but for the light synth of the far ones */
  static std::unique_ptr<grw::GuestEngine> Make(const grw::CarSpec& car, double fs, uint32_t seed, int quality);

  /** quality: 1 plain. 2: finer pipes. 3: also a more detailed block, and twice the samples. 4: four times the samples (twice from ten cylinders
   *  up, or one core of the processor would not be enough) */
  Voice(const grw::json::Value& sheet, double fs, uint32_t seed, int quality = 1);
  void render(const grw::SynthOut& o, int n, const grw::EngineParams& p) override;
  void flatShift(double seconds) override { cut_ = int(seconds * fs_); }

 private:
  double Ear(const Sound& s);
  Sound Next();
  Sound Half();

  double fs_;
  int quality_;
  Engine engine_;
  Halver out_, half_;
  Leveler level_;
  float past_[3][64] = {};
  int i_ = 0;
  double rpm_ = 0, throttle_ = 0, open_ = 0, limiter_ = 0;
  int cut_ = 0, waited_ = 0;
  bool ready_ = false, first_ = true;
};

}  // namespace engine
