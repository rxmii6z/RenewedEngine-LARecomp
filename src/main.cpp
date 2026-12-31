// RenewedEngine for LARecomp (Midnight Club: Los Angeles): the adapter between the game and RenewedEngine's core.
// The core and the sound output are RenewedEngine's own files, unmodified (external/RenewedEngine).
//
// LARecomp runs the game's code recompiled. Its indirect calls go through a table of functions in guest memory
// (generated/larecomp_pch.h, REX_LOOKUP_FUNC): four entries of that table are pointed at this file, no code is patched.
//   - each car's audio update, once a frame: the revs, the gear, the pedal and the camera are read after it has run;
//   - each car's engine loop mixer: its volume is set to 0 for the cars that have a new sound.
// Guest addresses: Midnight Club: Los Angeles Complete Edition, default.xex (the only one LARecomp supports).
#include <windows.h>

#include <algorithm>
#include <atomic>
#include <bit>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <map>
#include <mutex>
#include <string>
#include <vector>

#include <rex/ppc/context.h>

#include "audio.h"
#include "catalog.h"
#include "leveler.h"
#include "output.h"
#include "parts.h"
#include "room.h"

namespace {

// ---- the log -----------------------------------------------------------------------------------------------------
std::filesystem::path g_dir;  // where the mod is
void Log(const char* fmt, ...) {
  static std::mutex m;
  static FILE* f = _wfopen((g_dir / L"RenewedEngine.log").c_str(), L"w");
  if (!f) return;
  std::lock_guard lk(m);
  SYSTEMTIME t;
  GetLocalTime(&t);
  fprintf(f, "%02d:%02d:%02d.%03d ", t.wHour, t.wMinute, t.wSecond, t.wMilliseconds);
  va_list a;
  va_start(a, fmt);
  vfprintf(f, fmt, a);
  va_end(a);
  fputc('\n', f);
  fflush(f);
}

// ---- the settings ------------------------------------------------------------------------------------------------
struct Settings {
  std::string pack = re::kDefaultPack;
  double volume = 0.45, opponentVolume = 1, reverb = 1;
  bool mute = true, debug = false, opponents = true, pops = true, leveler = true;
  int opponentCars = 4, quality = 4;
  std::map<std::string, std::string> engines;  // [Vehicles]
} g_set;
std::atomic<int> g_quality{4};
std::atomic<bool> g_pops{true};
/** how finely engine.h is worked out (voice.h): the player's car, the others */
int SynthQuality(bool player) {
  const int q = g_quality;
  return player ? std::max(1, q - 1) : q >= 3 ? 2 : 1;
}
std::atomic<double> g_volume{0}, g_opponentVolume{0};  // from the settings (UseLevels), again when the ini changes

std::string Lower(std::string s) {
  for (char& c : s) c = c >= 'A' && c <= 'Z' ? char(c + 32) : c;
  return s;
}
std::string Trim(const std::string& s) {
  const size_t a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r");
  return a == std::string::npos ? "" : s.substr(a, b - a + 1);
}
/** what the file does not say stays as it was in s */
void ReadSettings(Settings& s) {
  std::ifstream in(g_dir / L"RenewedEngine.ini");
  std::string line, section;
  while (std::getline(in, line)) {
    line = Trim(line.substr(0, line.find(';')));
    if (line.empty()) continue;
    if (line[0] == '[') {
      section = Lower(line.substr(1, line.find(']') - 1));
      continue;
    }
    const size_t eq = line.find('=');
    if (eq == std::string::npos) continue;
    const std::string key = Lower(Trim(line.substr(0, eq))), val = Trim(line.substr(eq + 1));
    const double num = atof(val.c_str());
    if (section == "renewedengine") {
      if (key == "pack") s.pack = val;
      if (key == "volume") s.volume = std::clamp(num, 0.0, 2.0);
      if (key == "mutegameengine") s.mute = num != 0;
      if (key == "reverb") s.reverb = std::clamp(num, 0.0, 3.0);
      if (key == "quality") s.quality = std::clamp(int(num), 1, 5);
      if (key == "pops") s.pops = num != 0;
      if (key == "leveler") s.leveler = num != 0;
      if (key == "debug") s.debug = num != 0;
    } else if (section == "opponents") {
      if (key == "enabled") s.opponents = num != 0;
      if (key == "cars") s.opponentCars = std::clamp(int(num), 0, 12);
      if (key == "volume") s.opponentVolume = std::clamp(num, 0.0, 2.0);
    } else if (section == "vehicles") {
      s.engines[key] = Lower(val);
    }
  }
}

/** the volumes and the reverb, which can change at any time */
void UseLevels(const Settings& s) {
  g_volume = s.volume;
  g_quality = s.quality;
  g_pops = s.pops;
  engine::Leveler::on = s.leveler;
  g_opponentVolume = s.opponentVolume;
  room::SetLevel(float(s.reverb));
}
/** the ini saved while the game runs: its volumes are heard within a second */
void WatchSettings() {
  const auto file = g_dir / L"RenewedEngine.ini";
  std::error_code err;
  auto seen = std::filesystem::last_write_time(file, err);
  for (;;) {
    Sleep(500);
    const auto now = std::filesystem::last_write_time(file, err);
    if (err || now == seen) continue;
    seen = now;
    Sleep(100);  // (the editor may still be writing it)
    Settings s = g_set;
    ReadSettings(s);
    UseLevels(s);
    Log("settings read again: quality %d, pops %d, leveler %d, volume %.2f, opponents %.2f, reverb %.2f", s.quality, s.pops, s.leveler, s.volume, s.opponentVolume, s.reverb);
  }
}

// ---- guest memory ------------------------------------------------------------------------------------------------
uint8_t* g_base = nullptr;
uint32_t U32(uint32_t a) {
  uint32_t v;
  std::memcpy(&v, g_base + a, 4);
  return std::byteswap(v);
}
float F32(uint32_t a) { return std::bit_cast<float>(U32(a)); }
/** a guest range that can be read: for the pointers the game has not just used itself */
bool Readable(uint32_t a, uint32_t size) {
  if (a < 0x10000 || a > 0xFFFFFFFFu - size) return false;
  const uint8_t *p = g_base + a, *end = p + size;
  while (p < end) {
    MEMORY_BASIC_INFORMATION mi;
    if (!VirtualQuery(p, &mi, sizeof mi) || mi.State != MEM_COMMIT || (mi.Protect & (PAGE_NOACCESS | PAGE_GUARD))) return false;
    p = static_cast<const uint8_t*>(mi.BaseAddress) + mi.RegionSize;
  }
  return true;
}
re::V3 Vec(uint32_t a) { return {F32(a), F32(a + 4), F32(a + 8)}; }
double Dot(const re::V3& a, const re::V3& b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
double Dist(const re::V3& a, const re::V3& b) {
  const re::V3 d{a.x - b.x, a.y - b.y, a.z - b.z};
  return std::sqrt(Dot(d, d));
}

// functions (their entries in the table are replaced)
constexpr uint32_t kPlayerUpdate = 0x8232A1B0, kOpponentUpdate = 0x823655F0;  // (entity), once a frame
constexpr uint32_t kPlayerLoop = 0x82329010, kOpponentLoop = 0x82365960;      // (entity, loop, volume, pitch)
constexpr uint32_t kPlayerVtable = 0x820458BC, kOpponentVtable = 0x8204859C;
constexpr uint32_t kTableBase = 0x829E0000, kCodeBase = 0x82130000;
// globals
constexpr uint32_t kListener = 0x8286CFC0;     // matrix: rows right, up, back, position
constexpr uint32_t kOptions = 0x8288E920;      // the player's options: volumes from +1240: effects, music, voice, player's car
constexpr uint32_t kRoomAmount = 0x8286CF24, kRoomSize = 0x8286CF28;  // the reverb around the camera, smoothed by the game
constexpr uint32_t kVolEffects = kOptions + 1240, kVolPlayerCar = kOptions + 1252;
// a car's audio entity
constexpr uint32_t A_Position = 80, A_Car = 132, A_Sim = 136, A_View = 1924;  // view: 0 bumper, 1 cockpit, 2.. chase
// its simulation
constexpr uint32_t S_Owner = 4, S_Engine = 16, S_Gearbox = 20, S_Throttle = 136, S_Speed = 224;
constexpr uint32_t E_Tune = 4, E_Omega = 8, E_Torque = 16, E_MaxTorque = 20, E_Throttle = 24, E_MaxOmega = 68, E_IdleOmega = 76;
constexpr uint32_t ET_Hp = 4;  // in the engine's tuning: its power
constexpr uint32_t T_Gear = 20, T_Shifting = 24;  // gear: 0 reverse, 1 neutral, 2 first (the new one from the start of a change); 1 or -1 during a change
constexpr uint32_t O_Matrix = 0x90, O_Config = 132, C_Name = 0x1FAD;
// bytes: the garage's PERFORMANCE levels, 0..2, in the order of its page (the game's own turbo, intake and nitrous sounds
// read theirs at the same places); the part slot exh_pipe, 0..5
constexpr uint32_t C_Exhaust = 28, C_Headers = 29, C_Intake = 30, C_Turbo = 31, C_Engine = 32, C_Chip = 33, C_ExhaustModel = 2144 + 23;
constexpr double kRpm = 9.5492966;  // rad/s -> rpm

// ---- the catalog -------------------------------------------------------------------------------------------------
re::Catalog g_cat;

void LoadPack() {
  g_cat = re::LoadCatalog(g_dir / L"RenewedEngine", g_set.engines, {}, &Log, g_set.pack);
  Log("pack %s: %d engines, %d exhausts, %d cars", g_cat.pack.c_str(), g_cat.engines, g_cat.exhausts, int(g_cat.vehicles.size()));
  parts::Load(g_cat, g_dir / L"RenewedEngine" / g_cat.pack / L"parts.json", &Log, g_set.engines);
}

// ---- the cars ----------------------------------------------------------------------------------------------------
struct Car {
  uint32_t sim = 0;
  std::string name;
  const re::CatalogVehicle* veh = nullptr;
  int prof = -1;
  parts::Places places;
  parts::Fit fit, asked;  // the parts it is heard with, and those seen at the last look
  double seen = -10, checked = -10, dist = 1e9;
  bool voiced = false, light = false;  // opponents: chosen among the nearest
  bool heard = false;                  // the last push found a voice: the game's sound is muted
  int gear = -1;
  double limitFor = 0;
  double logged = -10;
};
std::map<uint32_t, Car> g_cars;  // by audio entity
std::mutex g_mu;                 // (the updates run on the game thread; kept safe if that ever changes)
uint32_t g_updating = 0;         // the entity whose update runs, and what its mixer was asked for
int g_loops = 0;
float g_loopVolume = 0;
std::atomic<double> g_playerSeen{-10};

/** a car's matrix (rows right, up, back, position) at this address? */
bool IsMatrix(uint32_t a, const re::V3& where) {
  const re::V3 r = Vec(a), u = Vec(a + 16), b = Vec(a + 32), p = Vec(a + 48);
  auto unit = [](const re::V3& v) { return std::fabs(Dot(v, v) - 1) < 0.02; };
  return unit(r) && unit(u) && unit(b) && std::fabs(Dot(r, u)) < 0.02 && std::fabs(Dot(u, b)) < 0.02 && std::fabs(Dot(r, b)) < 0.02 &&
         Dist(p, where) < 3;
}
std::string CarName(uint32_t owner) {
  if (!Readable(owner, O_Config + 4)) return {};
  const uint32_t config = U32(owner + O_Config);
  if (!Readable(config, C_Name + 32)) return {};
  std::string s;
  for (int i = 0; i < 31; i++) {
    const char ch = char(g_base[config + C_Name + i]);
    if (ch <= ' ' || ch > 126) break;
    s += ch;
  }
  return Lower(s);
}

const re::CatalogVehicle* FindVehicle(const std::string& name) {
  auto it = g_cat.vehicles.find(name);
  if (it == g_cat.vehicles.end() && name.ends_with("_dub")) it = g_cat.vehicles.find(name.substr(0, name.size() - 4));
  return it == g_cat.vehicles.end() ? nullptr : &it->second;
}

/** the car's engine, with the parts fitted in the garage */
void Identify(Car& c, uint32_t owner, uint32_t engine, bool player) {
  const std::string name = CarName(owner);
  if (name != c.name) {
    c.name = name;
    c.veh = FindVehicle(name);
    if (c.veh) c.places = parts::Where(c.veh->name);
    c.prof = -1;
    Log("car '%s': %s", name.c_str(), c.veh ? c.veh->engine.c_str() : "no engine in the pack, the game's sound stays");
  }
  if (!c.veh) return;
  const uint32_t config = U32(owner + O_Config);
  auto level = [&](uint32_t at) { return std::min<int>(g_base[config + at], 2); };
  parts::Fit fit{level(C_Exhaust), level(C_Headers), level(C_Intake), level(C_Turbo), level(C_Engine), level(C_Chip), g_base[config + C_ExhaustModel]};
  fit.pops = g_pops || !fit.chip;
  const bool settled = fit == c.asked;  // (browsing the garage's list tries them one after the other)
  c.asked = fit;
  if (c.prof >= 0 && (fit == c.fit || !settled)) return;
  c.fit = fit;
  // an engine chosen in the ini stays as it is: the exhausts and parts of the pack are made for the car's own
  const auto chosen = g_set.engines.find(c.veh->name);
  const int prof = chosen != g_set.engines.end() && chosen->second == c.veh->engine ? c.veh->stock : parts::Profile(g_cat, *c.veh, fit);
  if (prof == c.prof) return;
  c.prof = prof;
  Log("%s: %s (exhaust %d, headers %d, intake %d, turbo %d, engine %d, chip %d, tail pipe %d; %.0f hp in the game, idle %.0f, max %.0f rpm)",
      c.name.c_str(), g_cat.profiles[size_t(prof)].id.c_str(), fit.exhaust, fit.headers, fit.intake, fit.turbo, fit.engine, fit.chip, fit.tail,
      F32(U32(engine + E_Tune) + ET_Hp), F32(engine + E_IdleOmega) * kRpm, F32(engine + E_MaxOmega) * kRpm);
  re::AudioPrepare({prof}, SynthQuality(player));
}

/** The game's revs to the engine's: as they are, except around idle (the game idles its cars at 1000), or stretched when
 *  the two engines do not rev alike. */
double MapRpm(double rpm, double idle, double max, const grw::CarSpec& sp) {
  const double top = max / sp.limiterRpm > 0.8 && max / sp.limiterRpm < 1.2 ? max : sp.limiterRpm;
  if (top != max) return sp.idleRpm + (rpm - idle) * (top - sp.idleRpm) / std::max(500.0, max - idle);
  const double k = std::clamp(1 - (rpm - idle) / 1500, 0.0, 1.0);  // 1 at idle, 0 from 1500 rpm above
  return std::max(0.8 * sp.idleRpm, rpm + (sp.idleRpm - idle) * k);
}

/** every 0.2 s: the nearest opponents get a voice, the first ones the full synth, the others the light one */
void SelectOpponents(double now) {
  static double last = -10, capAt = 0;
  static int cap = 100, full = 1;  // opponents heard, and those of them on the full synth
  if (now - last < 0.2) return;
  last = now;
  const int most = g_set.opponentCars ? g_set.opponentCars + 4 : 0;
  // quality 1: two opponents on the full synth, 2: those of the ini, from 3 on: all that are heard
  const int q = g_quality, mostFull = q >= 3 ? most : q == 2 ? g_set.opponentCars : std::min(2, g_set.opponentCars);
  cap = std::min(cap, most), full = std::min(full, mostFull);
  if (now - capAt > 1) {
    capAt = now;
    // (the light synth costs a quarter of the full one: a car goes to it before another one is silenced)
    if (re::AudioCpu() > 50 && cap > 0) {
      full > 0 ? --full : --cap;
      Log("synth at %.0f %% of a core: %d opponents at most, %d in full", re::AudioCpu(), cap, full);
    } else if (cap < most) {
      if (re::AudioCpu() < 42) cap++;
    } else if (full < mostFull && re::AudioCpu() < 38) {  // (the full synth costs up to 15 % of a core a car)
      full++;
    }
  }
  std::vector<std::pair<double, Car*>> close;
  for (auto it = g_cars.begin(); it != g_cars.end();) {
    if (now - it->second.seen > 2) it = g_cars.erase(it);  // (its voice has ended by itself)
    else {
      if (it->second.prof >= 0 && it->second.dist < 150) close.push_back({it->second.dist * (it->second.voiced ? 0.8 : 1), &it->second});
      it->second.voiced = false;
      ++it;
    }
  }
  std::sort(close.begin(), close.end());
  for (size_t i = 0; i < close.size() && int(i) < cap; i++) {
    Car& c = *close[i].second;
    c.voiced = true;
    c.light = int(i) >= full || (q < 3 && c.dist > (c.light ? 38 : 45));
  }
}

/** after the game's own update of this car's audio */
void AfterUpdate(uint32_t ent, bool player) {
  const double now = re::AudioNow();
  if (player) {
    g_playerSeen = now;
    room::Set(F32(kRoomAmount), F32(kRoomSize));
  }
  const uint32_t sim = U32(ent + A_Sim);
  if (!U32(ent + A_Car) || !sim) return;
  const uint32_t owner = U32(sim + S_Owner), eng = U32(sim + S_Engine), box = U32(sim + S_Gearbox);
  if (!owner || !eng || !box) return;
  Car& c = g_cars[ent];
  const double dt = std::clamp(now - c.seen, 0.0, 0.1);
  c.seen = now;
  if (c.sim != sim || now - c.checked > 0.5) {
    c.checked = now;
    if (c.sim != sim) c = Car{.sim = sim, .seen = now, .checked = now};
    Identify(c, owner, eng, player);
  }
  const re::V3 where = Vec(ent + A_Position), ear = Vec(kListener + 48);
  c.dist = Dist(where, ear);
  if (!player) SelectOpponents(now);
  c.heard = false;
  if (c.prof < 0) return;

  const grw::CarSpec& sp = g_cat.profiles[size_t(c.prof)];
  const double idle = F32(eng + E_IdleOmega) * kRpm, max = F32(eng + E_MaxOmega) * kRpm, gameRpm = std::fabs(F32(eng + E_Omega)) * kRpm;
  const double throttle = std::clamp(double(F32(eng + E_Throttle)), 0.0, 1.0), pedal = std::clamp(double(F32(sim + S_Throttle)), 0.0, 1.0);
  const double maxTorque = F32(eng + E_MaxTorque), torque = maxTorque > 0 ? F32(eng + E_Torque) / maxTorque : 0;
  const double speed = F32(sim + S_Speed);
  const int gear = int(U32(box + T_Gear)), view = int(U32(ent + A_View));
  if (!std::isfinite(gameRpm + idle + max + throttle + pedal + torque + speed + c.dist) || max < 1000 || max > 25000 || gear < 0 || gear > 12) return;

  // the gearbox is the game's own, and so are its sounds: only the engine follows it
  const int shifting = int(U32(box + T_Shifting));
  if (g_set.debug && c.gear >= 0 && gear != c.gear)
    Log("%s: gear %d -> %d at %.0f rpm, shifting %d", c.name.c_str(), c.gear, gear, gameRpm, shifting);
  c.gear = gear;

  if (g_set.debug && now - c.logged > 1) {
    c.logged = now;
    Log("%s%s: rpm %.0f (%.0f..%.0f) -> %.0f, gear %d shifting %d, pedal %.2f throttle %.2f torque %+.2f, %.1f m/s, view %d, %.1f m, "
        "%d loops at %.2f, volumes %.2f %.2f, at %.1f %.1f %.1f, ear %.1f %.1f %.1f, reverb %.2f size %.2f, cpu %.0f %%, voices %d",
        player ? "" : "opponent ", c.name.c_str(), gameRpm, idle, max, MapRpm(gameRpm, idle, max, sp), gear, shifting, pedal,
        throttle, torque, speed, view, c.dist, g_loops, g_loopVolume, F32(kVolPlayerCar), F32(kVolEffects), where.x, where.y, where.z, ear.x,
        ear.y, ear.z, F32(kRoomAmount), F32(kRoomSize), re::AudioCpu(), re::AudioVoices());
  }
  if (!g_loops || (!player && !c.voiced)) return;  // the game keeps this engine silent (or it is too far): so do we

  re::EngineFrame f;
  f.key = ent;
  f.active = true;
  f.profile = c.prof;
  f.quality = SynthQuality(player);
  f.rpm = MapRpm(gameRpm, idle, max, sp);
  f.throttle = throttle;
  f.speed = std::fabs(speed);
  f.synthGear = -1;  // no gearbox: neither its whine nor the noises of its gear changes (shiftCount stays 0)
  // the load: the share of the full torque, negative when the car drives the engine. In a gear change, what the game makes of it
  if (shifting) f.load = std::clamp(torque, -0.45, 1.0);
  else if (throttle > 0.05) f.load = std::clamp(torque, 0.05, gear == 1 ? 0.35 + 0.3 * throttle : 1.0);
  else f.load = gear != 1 && f.rpm > sp.idleRpm + 300 ? -0.45 : 0;
  // held at the top of the revs, not just passing by before an up-shift
  c.limitFor = gameRpm > 0.985 * max && pedal > 0.5 && !shifting ? c.limitFor + dt : 0;
  f.limiter = c.limitFor > 0.1;
  f.pedal = pedal;

  const float slider = F32(player ? kVolPlayerCar : kVolEffects);
  f.gain = slider >= 0 && slider <= 1 ? double(slider) * slider : 1;  // squared, as LARecomp does for the music
  if (!player) {
    // as loud beside the camera as at 8 m, no more: at the start of a race they are all around it. (The core makes a near car
    // louder down to 3.75 m, which is what 0.49 stands for)
    f.gain *= std::clamp(c.dist / 8, 0.49, 1.0);
    const double u = std::clamp((c.dist / 150 - 0.65) / 0.35, 0.0, 1.0);
    f.gain *= g_opponentVolume * (1 - u) * (1 - u) * (1 + 2 * u);
    f.soft = true;
    f.light = c.light;
  }

  // the pose: the game's axes are y up, the core only compares directions with each other
  re::Pose& ps = f.pose;
  ps.exterior = !player || (view != 0 && view != 1);
  if (ps.exterior) {
    ps.car = where;
    ps.lis = ear;
    ps.lisRight = Vec(kListener);
    ps.up = {0, 1, 0};
    if (const uint32_t m = owner + O_Matrix; Readable(m, 64) && IsMatrix(m, where)) {
      ps.right = Vec(m), ps.up = Vec(m + 16), ps.back = Vec(m + 32);
    } else {  // not found: as if the car drove away from the camera
      const re::V3 b = Vec(kListener + 32);
      const double l = std::max(1e-6, std::sqrt(b.x * b.x + b.z * b.z));
      ps.back = {b.x / l, 0, b.z / l};
      ps.right = {ps.back.z, 0, -ps.back.x};
    }
    for (int i = 0; i < 3; i++) ps.src[i] = c.places.at[i];  // exhaust, intake, engine
  }
  c.heard = re::AudioPush(f) >= 0 && re::AudioRunning();
}

// ---- the hooks ---------------------------------------------------------------------------------------------------
PPCFunc *g_playerUpdate, *g_opponentUpdate, *g_playerLoop, *g_opponentLoop;

void Update(PPCContext& ctx, uint8_t* base, PPCFunc* game, bool player) {
  const uint32_t ent = ctx.r3.u32;
  g_updating = ent;
  g_loops = 0;
  g_loopVolume = 0;
  game(ctx, base);
  g_updating = 0;
  if (base != g_base || U32(ent) != (player ? kPlayerVtable : kOpponentVtable)) return;
  if (!player && !g_set.opponents) return;
  std::lock_guard lk(g_mu);
  AfterUpdate(ent, player);
}
void Loop(PPCContext& ctx, uint8_t* base, PPCFunc* game) {
  const uint32_t ent = ctx.r3.u32;
  if (ent == g_updating) {
    g_loops++;
    g_loopVolume = std::max(g_loopVolume, float(ctx.f1.f64));
  }
  if (g_set.mute) {
    std::lock_guard lk(g_mu);
    const auto c = g_cars.find(ent);
    if (c != g_cars.end() && c->second.heard && c->second.sim == U32(ent + A_Sim) && re::AudioRunning()) ctx.f1.f64 = 0;
  }
  game(ctx, base);
}
void PlayerUpdate(PPCContext& ctx, uint8_t* base) { Update(ctx, base, g_playerUpdate, true); }
void OpponentUpdate(PPCContext& ctx, uint8_t* base) { Update(ctx, base, g_opponentUpdate, false); }
void PlayerLoop(PPCContext& ctx, uint8_t* base) { Loop(ctx, base, g_playerLoop); }
void OpponentLoop(PPCContext& ctx, uint8_t* base) { Loop(ctx, base, g_opponentLoop); }

struct Hook { const char* what; uint32_t at; PPCFunc* ours; PPCFunc** game; };
const Hook kHooks[] = {{"player's car", kPlayerUpdate, &PlayerUpdate, &g_playerUpdate},
                       {"player's engine loops", kPlayerLoop, &PlayerLoop, &g_playerLoop},
                       {"opponents' cars", kOpponentUpdate, &OpponentUpdate, &g_opponentUpdate},
                       {"opponents' engine loops", kOpponentLoop, &OpponentLoop, &g_opponentLoop}};

std::atomic<PPCFunc*>* Slot(uint32_t at) {
  return reinterpret_cast<std::atomic<PPCFunc*>*>(g_base + kTableBase + uint64_t(at - kCodeBase) * 2);
}

/** a function of larecomp.exe itself (rexppc's ResolveFunction cannot tell: it only answers the game's own threads) */
bool InGameCode(PPCFunc* f) {
  const auto* exe = reinterpret_cast<const uint8_t*>(GetModuleHandleW(nullptr));
  const auto* nt = reinterpret_cast<const IMAGE_NT_HEADERS*>(exe + reinterpret_cast<const IMAGE_DOS_HEADER*>(exe)->e_lfanew);
  const auto at = reinterpret_cast<uintptr_t>(f), base = reinterpret_cast<uintptr_t>(exe);
  if (at < base || at >= base + nt->OptionalHeader.SizeOfImage) return false;
  const IMAGE_SECTION_HEADER* sec = IMAGE_FIRST_SECTION(nt);
  for (int i = 0; i < nt->FileHeader.NumberOfSections; i++)
    if ((sec[i].Characteristics & IMAGE_SCN_MEM_EXECUTE) && at >= base + sec[i].VirtualAddress &&
        at < base + sec[i].VirtualAddress + sec[i].Misc.VirtualSize)
      return true;
  return false;
}

/** the game and its function table are in memory, and are the ones this was written for; if not, why */
const char* NotReady() {
  if (!Readable(kPlayerVtable, 132) || !Readable(kOpponentVtable, 132) || U32(kPlayerVtable + 128) != kPlayerLoop ||
      U32(kOpponentVtable + 128) != kOpponentLoop)
    return "this is not the version of the game the mod knows";
  for (const Hook& h : kHooks) {
    MEMORY_BASIC_INFORMATION mi;
    if (!VirtualQuery(Slot(h.at), &mi, sizeof mi) || mi.State != MEM_COMMIT || (mi.Protect & (PAGE_NOACCESS | PAGE_GUARD)) ||
        !InGameCode(Slot(h.at)->load()))
      return "LARecomp's function table is not where it was, this version is not supported";
  }
  return nullptr;
}

bool Install() {
  for (const Hook& h : kHooks) {
    DWORD old = 0;
    if (!VirtualProtect(Slot(h.at), 8, PAGE_READWRITE, &old)) {
      Log("%s: could not be hooked (error %lu)", h.what, GetLastError());
      return false;
    }
    *h.game = Slot(h.at)->load();
    Slot(h.at)->store(h.ours);
    if (old != PAGE_READWRITE) VirtualProtect(Slot(h.at), 8, old, &old);
    Log("hook %s: on", h.what);
  }
  return true;
}

struct Membase { uint8_t* base; };  // rex::memory::GuestMembase

DWORD WINAPI Start(LPVOID) {
  // (looked up by name: a LARecomp that changes them gets a line in the log, not a program that will not start)
  HMODULE kernel = nullptr;
  for (int i = 0; i < 600 && !kernel; i++, Sleep(50)) kernel = GetModuleHandleW(L"rexkernel.dll");
  if (!kernel) return 0;  // another program that uses MFReadWrite
  ReadSettings(g_set);
  Log("RenewedEngine for LARecomp %s", PORT_VERSION);
  const auto runtime = reinterpret_cast<void* (*)()>(GetProcAddress(kernel, "_ZN3rex6kernel17GetProcessRuntimeEv"));
  const auto membase = reinterpret_cast<Membase (*)(void*)>(GetProcAddress(kernel, "_ZN3rex6kernel12TitleRuntime10GetMembaseEv"));
  if (!runtime || !membase) {
    Log("this version of LARecomp is not supported: nothing changed");
    return 0;
  }
  LoadPack();
  if (g_cat.vehicles.empty()) {
    Log("no car has an engine: nothing changed");
    return 0;
  }
  void* rt;
  while (!(rt = runtime())) Sleep(50);
  g_base = membase(rt).base;
  if (!g_base) return 0;
  // the runtime exists before the game's image and its function table are in memory
  const char* why = NotReady();
  for (int i = 0; why && i < 1200; i++) {
    Sleep(50);
    why = NotReady();
  }
  if (why) {
    Log("%s: nothing changed", why);
    return 0;
  }
  UseLevels(g_set);
  re::AudioHooks hooks;
  hooks.volume = [] { return float(g_volume.load()) * kQuiet; };
  hooks.silent = [] { return re::AudioNow() - g_playerSeen > 0.15; };  // paused, in a menu, loading: the car's audio stands still
  hooks.log = &Log;
  if (!re::AudioStart(&g_cat.profiles, hooks, 1, 48000)) {
    Log("no sound output: nothing changed");
    return 0;
  }
  if (!Install()) return 0;
  Sleep(5000);
  for (const Hook& h : kHooks)
    if (Slot(h.at)->load() != h.ours) Log("hook %s: something else has replaced it", h.what);
  WatchSettings();
  return 0;
}

}  // namespace

BOOL WINAPI DllMain(HINSTANCE self, DWORD reason, LPVOID) {
  if (reason == DLL_PROCESS_ATTACH) {
    DisableThreadLibraryCalls(self);
    std::wstring path(32768, L'\0');
    path.resize(GetModuleFileNameW(self, path.data(), DWORD(path.size())));
    g_dir = std::filesystem::path(path).parent_path();
    if (HANDLE t = CreateThread(nullptr, 0, &Start, nullptr, 0, nullptr)) CloseHandle(t);
  }
  return TRUE;
}
