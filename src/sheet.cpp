#include "sheet.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <cstdlib>
#include <set>
#include <vector>

namespace sheet {
namespace {

using grw::json::Value;
using Type = Value::Type;
constexpr double kPi = 3.14159265358979323846;

Value Num(double x) { return Value{.type = Type::Number, .num = x}; }
Value Str(const std::string& s) { return Value{.type = Type::String, .str = s}; }
Value Arr(std::vector<Value> a) { return Value{.type = Type::Array, .arr = std::move(a)}; }
Value Obj(std::vector<std::pair<std::string, Value>> o = {}) { return Value{.type = Type::Object, .obj = std::move(o)}; }

Value& At(Value& o, const std::string& k) {
  if (!o.isObject()) o = Obj();
  for (auto& [name, v] : o.obj)
    if (name == k) return v;
  o.obj.push_back({k, Value{}});
  return o.obj.back().second;
}
void Set(Value& o, const std::string& k, Value v) { At(o, k) = std::move(v); }
void Set(Value& o, const std::string& k, double v) { At(o, k) = Num(v); }
bool Has(const Value& o, const char* k) { return o.find(k) != nullptr; }
double Get(const Value& o, const char* k, double other) { return o[k].number(other); }
bool True(const Value& v) {
  return v.type == Type::Bool ? v.b : v.type == Type::Number ? v.num != 0 : v.type == Type::String ? !v.str.empty() : v.size() > 0;
}

/** n decimals: a tenth of a millimetre is more than enough, and the sheets stay readable */
double Round(double x, int n) {
  char b[64];
  snprintf(b, sizeof b, "%.*f", n, x);
  return atof(b);
}
double Whole(double x) { return std::nearbyint(x); }

double Cam(const Value& acoustics, const char* which) {
  const Value& v = acoustics[which];
  return v.isArray() ? (v.arr.empty() ? 240 : v.arr.back().num) : v.number(240);
}
bool IsBike(const std::string& engine) { return engine.find("-b-") != std::string::npos; }
bool IsPiece(const Value& piece, const char* kind) { return piece["k"].str == kind; }

}  // namespace

Value Factory(Value car, const std::string& name, const std::string& engine, const Value& tuning) {
  Value& ac = At(car, "acoustics");
  auto& line = At(ac, "line").arr;
  const double undo = Get(tuning, "undoPipeScale", 1);
  for (Value& e : line)
    if (IsPiece(e, "pipe")) Set(e, "len", Round(Get(e, "len", 0), 3)), Set(e, "d", Round(Get(e, "d", 0) / undo, 1));
  // the published length of a cam is measured at some lift: the valve is off its seat a little longer
  const double ex = Cam(ac, "exCam"), in = Cam(ac, "inCam");
  Set(car, "camMargin", Obj({{"exCam", Num(ex < 245 ? 22 : 6)}, {"inCam", Num(in < 245 ? 22 : 6)}}));
  // a car of 1985 or later has a catalytic converter
  int year = atoi(name.substr(name.rfind('_') + 1).c_str());
  year += year > 30 ? 1900 : 2000;
  if (year >= 1985 && !line.empty() && std::none_of(line.begin(), line.end(), [](const Value& e) { return IsPiece(e, "cat"); })) {
    const bool bike = IsBike(engine);
    Set(line[0], "len", Round(line[0]["len"].num / 2, 3));
    const Value half = line[0];
    line.insert(line.begin() + 1, {Obj({{"k", Str("cat")}, {"len", Num(bike ? .12 : .25)}, {"d", Num(bike ? 100 : 120)}}), half});
  }
  return car;
}

/** w of the way from a to b, for each size (0 = a, 1 = b). What only b has stays */
static Value Between(const Value& a, const Value& b, double w) {
  if (a.type == Type::Number && b.type == Type::Number) return Num(Round(a.num + w * (b.num - a.num), 3));
  Value out = b;
  if (a.isObject() && b.isObject()) {
    for (auto& [name, v] : out.obj)
      if (const Value* from = a.find(name)) v = Between(*from, v, w);
  } else if (a.isArray() && b.isArray() && a.size() == b.size())
    for (size_t k = 0; k < out.size(); k++) out.arr[k] = Between(a.arr[k], b.arr[k], w);
  return out;
}

// The parts of the garage open up the exhaust the car left the factory with. They never replace it: a bare pipe rings like a tube at idle
static void FitParts(const Value& stock, const parts::Fit& f, double boost, std::vector<Value>& line, Value& eng, Value& manifold, Value& intake,
                     Value& physics, Value& out) {
  const auto level = [](int l) { return size_t(std::clamp(l, 0, 2)); };
  const size_t ex = level(f.exhaust), hd = level(f.headers), en = level(f.engine);
  static constexpr double kPipe[] = {1, 1.05, 1.1}, kTip[] = {1, 1.12, 1.35}, kCat[] = {1, .75, .5}, kWool[] = {1, .8, .6}, kChambers[] = {1, 1.07, 1.15},
                          kLeak[] = {1, 1.2, 1.5}, kHeader[] = {1, 1.03, 1.07}, kLonger[] = {0, .25, .5}, kUneven[] = {1, 1.1, 1.25};
  // Alone, a part gives all it has. Together, the exhaust leads and the others step back: at full strength, the roar of the intake and the beat of the
  // cams covered it, and the whole sounded confused
  const int parts = (f.exhaust > 0) + (f.headers > 0) + (f.intake > 0) + (f.turbo > 0) + (f.engine > 0) + (f.chip > 0);
  const auto share = [&](double least) { return parts > 2 ? least : parts == 2 ? (1 + least) / 2 : 1; };
  const double air = share(.25), cams = share(.4), pipes = share(.5);
  // a turbo of the garage pushes more gas through: the whole line grows with it, silencer included
  const bool turbo = f.turbo && boost > 0;
  const double more = turbo ? std::max(1.0, std::pow((1 + boost) / (1 + Get(stock["turbo"], "boost", 0)), .4)) : 1;
  line = stock["line"].arr;
  for (size_t k = 0; k < line.size(); k++) {
    Value& e = line[k];
    const std::string type = e["type"].str;
    if (type == "pipe") At(e, "d").num = Round(e["d"].num * more * (k + 1 == line.size() ? std::min(1.5, kTip[ex] * (1 + .1 * f.tail)) : kPipe[ex]), 1);
    else if (type == "cat") At(e, "l").num = Round(e["l"].num * std::min(kCat[ex], 1 - pipes * (1 - kCat[hd])) * (f.turbo == 2 ? .6 : 1), 3);
    else {
      if (ex) Set(e, "wool", Round(Get(e, "wool", 1) * kWool[ex], 2));
      if (Get(e, "volume", 0) > 0) {
        const double leak = e["valve"].num;
        At(e, "volume").num = Round(e["volume"].num * kChambers[ex] * more * more, 1);
        At(e, "valve").num = Round(std::max(leak, std::min(.2, leak * kLeak[ex])), 3);
      }
    }
  }
  if (Has(stock["physics"], "steepness")) Set(physics, "steepness", stock["physics"]["steepness"]);
  Set(physics, "variation", Round(Get(stock["physics"], "variation", 1) * (1 + cams * (kUneven[en] - 1)), 2));
  intake = Between(stock["intake"], intake, air);
  for (const char* k : {"idle", "inertia"}) Set(out, k, Between(stock[k], out[k], cams));
  // race cams, without the extreme ones that leave nothing but the beat of the idle
  for (const char* k : {"exCam", "inCam", "lobeCentre"})
    if (en && Has(eng, k) && Has(stock["engine"], k)) At(eng, k).num = Whole(stock["engine"][k].num + .7 * cams * (eng[k].num - stock["engine"][k].num));
  for (const char* k : {"exPort", "inPort"})
    if (Has(eng, k)) Set(eng, k, Between(stock["engine"][k], eng[k], cams));
  if (!turbo && Has(eng, "compression")) Set(eng, "compression", Between(stock["engine"]["compression"], eng["compression"], cams));
  auto& lens = At(manifold, "primaries").arr;
  if (turbo) {  // it comes with its own manifold, short: the beat of the cylinders must reach the wheel
    double mean = 0;
    for (const Value& l : lens) mean += l.num / double(lens.size());
    for (Value& l : lens) l.num = Round(l.num * std::min(1.0, .25 / mean), 3);
    return;
  }
  const std::vector<Value> longer = lens;
  manifold = stock["manifold"];
  auto& own = At(manifold, "primaries").arr;
  for (size_t k = 0; k < own.size() && own.size() == longer.size(); k++) own[k].num = Round(own[k].num + pipes * kLonger[hd] * (longer[k].num - own[k].num), 3);
  for (const char* d : {"d", "outD"}) At(manifold, d).num = Round(manifold[d].num * (1 + pipes * (kHeader[hd] - 1)), 1);
}

Value Make(const Value& car, const Value& factory, const std::string& engine, const parts::Fit& f, const Value& tuning) {
  const Value &ac = car["acoustics"], &m = ac["manifold"], &in = ac["intake"], &firing = ac["firing"], &tips = ac["tips"];
  const std::string layout = m["layout"].str;
  const int n = int(Get(car, "cylinders", 4));
  const bool turbo = True(car["turbo"]), carb = car["afterfire"]["fuel"].str == "carb", fitted = f != parts::Fit{}, blower = Has(ac, "blower");
  const bool rotary = car["engineType"].str == "rotary", sidePorts = rotary && (layout == "4-1" || engine.ends_with("side-port"));
  const bool plain = tuning["plain"].boolean() && !fitted;  // the car is right with its sizes alone
  const Value& fit = tuning["fit"];                         // the 240SX: its exhaust follows one width
  const bool oneWidth = fit.isObject();

  // which cylinder breathes into which pipe
  std::vector<int> banks(size_t(n), 0);
  if (Has(car, "exhaustBanks"))
    for (int k = 0; k < n; k++) banks[size_t(k)] = int(car["exhaustBanks"][size_t(k)].num);
  const bool twoBanks = std::set<int>(banks.begin(), banks.end()).size() > 1;
  std::vector<double> lens;
  if (True(m["primaryLens"]))
    for (const Value& q : m["primaryLens"].arr) lens.push_back(q.num);
  else lens.assign(size_t(n), m["primary"][0].num);
  auto seat = [&](const char* which) { return Whole(Cam(ac, which) + car["camMargin"][which].num); };

  std::vector<Value> line;
  std::vector<std::string> kind;  // of each silencer: what the pack calls it
  if (layout == "4-2-1" && !oneWidth && Has(m, "dump")) {
    line.push_back(Obj({{"type", Str("pipe")}, {"l", Num(Round(m["dump"][0].num, 3))}, {"d", Num(Round(m["dump"][1].num, 1))}}));
    kind.push_back("");
  }
  for (const Value& e : ac["line"].arr) {
    const bool box = IsPiece(e, "res") || IsPiece(e, "muffler");
    const double d = box ? Whole(e["d"].num * .8) : Round(e["d"].num, 1);
    line.push_back(Obj({{"type", Str(box ? "muffler" : e["k"].str)}, {"l", Num(Round(e["len"].num, 3))}, {"d", Num(d)}}));
    kind.push_back(!box ? "" : Has(e, "type") ? e["type"].str : IsPiece(e, "res") ? "res" : "oem");
  }
  const Value& dual = ac["dual"];
  const int lines = True(dual) && twoBanks ? 2 : 1;
  line.push_back(Obj({{"type", Str("pipe")},
                      {"l", Num(Round(Get(tips, "len", .1), 3))},
                      {"d", Num(Round(Get(tips, "d", 50), 1))},
                      {"n", Num(std::max(1, int(Get(tips, "n", 1)) / lines))}}));
  kind.push_back("");

  const double overlap = (seat("exCam") + seat("inCam")) / 2 - 2 * Get(ac, "lobeSeparation", 110);
  double vvt = Get(ac, "valves", 4) >= 3 && Get(ac, "compression", 10) >= 9.7 ? Whole(std::max(0.0, std::min(30.0, overlap - 14))) : 0;
  if (rotary || IsBike(engine)) vvt = 0;  // no camshaft, or a fixed one
  else if (f.engine || f.turbo) vvt = Make(factory, factory, engine, {}, tuning)["engine"]["vvt"].num;
  std::vector<int> groups = banks;
  if (n == 4 && layout == "4-2-1") groups = {0, 1, 0, 1};
  else if (n == 4 || layout == "4-1-turbo") groups.assign(size_t(n), 0);
  const double dumpL = Has(m, "dump") ? m["dump"][0].num : .4, dumpD = Has(m, "dump") ? m["dump"][1].num : 55;
  double outL = dumpL, outD = dumpD;
  if (layout == "4-2-1") outL = m["secondary"][0].num, outD = m["secondary"][1].num;
  if (turbo) {
    if (True(m["uppipe"])) outL = m["uppipe"][0].num, outD = m["uppipe"][1].num;
    else outL = .08, outD = Round(dumpD * .8, 1);
  }
  const bool vee = n >= 6 && twoBanks && engine.find("-i6-") == std::string::npos;
  std::vector<Value> place, primaries, group;
  for (int k = 0; k < n; k++) {
    const int q = rotary ? k + 1 : int(firing[size_t(k)].num);
    place.push_back(Num(vee ? (q - 1) % (n / 2) * 2 + banks[size_t(k)] : q - 1));
    primaries.push_back(Num(Round(lens[size_t(q - 1)], 3)));
    group.push_back(Num(groups[size_t(k)]));
  }

  const double redline = Get(car, "redlineRpm", 6500), bore = rotary ? 105 : ac["bore"].num,
               stroke = rotary ? 75.53 : ac["stroke"].num;  // (rotary: a chamber of 654 cc)
  const bool itb = in["throttle"].str == "itb";
  // a race cam with a very large overlap: the lobes are set further apart and the idle is higher, or the engine would breathe its own burnt gas
  // and stall
  const double apart = f.engine && overlap > 88 ? std::floor(overlap - 88 + .5) / 2 : 0;
  const double fasterIdle = f.engine == 2 ? (overlap > 88 ? 250 : 100) : f.engine && overlap > 78 ? 100 : 0;
  Value eng = Obj({{"bore", Num(bore)},
                   {"stroke", Num(stroke)},
                   {"compression", Num(Round(Get(ac, "compression", rotary && !engine.ends_with("side-port") ? 9 : 10), 2))},
                   {"rod", Num(Get(ac, "rodRatio", 3.4))},
                   {"valves", Num(Get(ac, "valves", 4))},
                   {"exCam", Num(seat("exCam"))},
                   {"inCam", Num(seat("inCam"))},
                   {"vvt", Num(vvt)},
                   {"lobeCentre", Num(Get(ac, "lobeSeparation", 110) + apart)},
                   {"place", Arr(place)}});
  Value manifold = Obj({{"d", Num(Round(m["primary"][1].num, 1))},
                        {"primaries", Arr(primaries)},
                        {"groups", Arr(group)},
                        {"outL", Num(Round(outL, 3))},
                        {"outD", Num(Round(outD, 1))}});
  const bool duct = Has(in, "duct");
  Value intake = Obj({{"throttle", Num(Round(in["tb"].num, 1))},
                      {"runnerL", Num(Round(in["runner"][0].num, 3))},
                      {"runnerD", Num(Round(in["runner"][1].num, 1))},
                      {"plenumL", Num(Round(in["plenum"][0].num, 3))},
                      {"plenumD", Num(Round(in["plenum"][1].num, 1))},
                      {"ductL", Num(Round(duct ? in["duct"][0].num : .4, 3))},
                      {"ductD", Num(Round(duct  ? in["duct"][1].num
                                          : itb ? in["snorkel"][1].num
                                                : in["tb"].num,
                                          1))},
                      {"airboxL", in["airbox"][0]},
                      {"airboxD", in["airbox"][1]},
                      {"snorkelL", in["snorkel"][0]},
                      {"snorkelD", in["snorkel"][1]}});
  if (itb) Set(intake, "itb", 1), Set(intake, "throttles", n);
  if (in["filter"].str == "cone") {
    Set(intake, "airboxL", .16), Set(intake, "airboxD", 150), Set(intake, "snorkelL", .05);
    Set(intake, "snorkelD", Whole(intake["ductD"].num));
  }
  Value physics = Obj({{"turbulence", Num(1)},
                       {"jetLaw", Num(1.5)},
                       {"variation", Num(1)},
                       {"block", Num(1)},
                       {"steepness", Num(.8)},
                       {"bends", Num(1)},
                       {"friction", Num(1.7)},
                       {"idleSpark", Num(8)}});
  if (carb) Set(physics, "overrunAir", 0), Set(physics, "fuelCut", 0);
  else if (n >= 8 && !plain) Set(physics, "overrunAir", .15);
  if (f.chip) {
    Set(physics, "fuelCut", 1);
    // the best computer is a real pop and bang map, which also keeps the valves of the silencers open while it pops: shut, they would turn the pops
    // into thuds. The first one only leaves a little fuel
    const double pops = Round(std::min(1.0, Get(car["afterfire"], "overrunFuel", 0) / .6), 2);
    Set(physics, "pops", pops);
    if (pops > 0) Set(physics, "popForce", f.chip > 1 ? 8 : 2), Set(physics, "popValve", f.chip > 1 ? 1 : .5);
    // the fuel gathers before it goes off: a few clear pops, as many with twelve cylinders as with four, never a machine gun
    if (pops > 0) Set(physics, "popEvery", Round(std::max(1.2, 2.5 * (rotary ? 6 : n) / 6), 2));
  }
  Value out = Obj({{"cylinders", Num(n)},
                   {"idle", Num(Get(car, "idleRpm", 800) + fasterIdle)},
                   {"redline", Num(redline)},
                   {"inertia", Num(Round(Get(car, "engineInertia", .15), 3))},
                   {"dual", Str(lines == 1                  ? ""
                                : dual.type == Type::String ? dual.str
                                                            : "true")}});
  if (rotary) {
    // the exhaust port of an RX-7 is in the housing and opens all at once; those of an RX-8 are on the sides, slower, without
    // overlap. A tuned engine has larger ports
    const double size = Get(ac, "ports", 1), x = (size - 1) * 100;
    auto port = [&](double area, double opens, double closes, double ramp) {
      return Obj({{"area", Num(Round(area * size, 1))}, {"opens", Num(Whole(opens))}, {"closes", Num(Whole(closes))}, {"ramp", Num(ramp)}});
    };
    eng = Obj({{"bore", Num(bore)},
               {"stroke", Num(stroke)},
               {"compression", eng["compression"]},
               {"place", eng["place"]},
               {"exPort", port(sidePorts ? 12 : 11, (sidePorts ? -50 : -75) - .5 * x, (sidePorts ? -3 : 48) + .3 * x, sidePorts ? 100 : 55)},
               {"inPort", port(sidePorts ? 15 : 14, (sidePorts ? 3 : 35) - x, (sidePorts ? 62 : 50) + .5 * x, sidePorts ? 60 : 50)}});
    Set(out, "cylinders", 6), Set(out, "rotors", 2);
    Set(out, "idle", Get(car, "idleRpm", 800) + (size > 1.3 ? 200 : size > 1.1 ? 100 : 0));
    Set(physics, "heat", 1.5), Set(physics, "burnTime", 1.2);
    const double len = m["primary"][0].num;
    Set(manifold, "primaries", Arr({Num(Round(len, 3)), Num(Round(len * 1.04, 3))}));
    Set(manifold, "groups", Arr({Num(0), Num(0)}));
    groups.assign(size_t(n), 0);
  }

  Value charger, supercharger;
  double boost = 0;
  if (turbo) {
    const Value &spec = car["turboSpec"], &spool = car["turboSpool"];
    const std::string valve = Has(spec, "valve") ? spec["valve"].str : "recirc";
    boost = Round(Get(car, "turboBoost", 0), 2);
    // (the game plays the whistle of a turbo bought in the garage)
    const double whistle = f.turbo || !True(factory["turbo"]) ? 0 : Round(Get(car["soundTone"], "turbo", 1), 2);
    charger = Obj({{"wheel", Num(Round(Get(spec, "inducer", 46), 1))},
                   {"boost", Num(boost)},
                   {"fullAt", Num(Whole(std::min(spool[0].num + spool[1].num, .8 * redline)))},
                   {"volume", Num(Get(spec, "piping", 8))},
                   {"valve", Str(valve == "atmo"   ? "air"
                                 : valve == "none" ? "none"
                                                   : "back")},
                   {"whistle", Num(whistle)},
                   {"downL", Num(Round(dumpL, 3))},
                   {"downD", Num(Round(dumpD, 1))}});
    if (const Value& two = tuning["sequential"]; two.size() == 3 && !f.turbo) {
      Set(charger, "fullAt", two[0]), Set(charger, "sequential", two[1]), Set(charger, "boost", two[2]);
      boost = two[2].num;
    }
  }
  const double cc = kPi * (bore / 2000) * (bore / 2000) * stroke / 1000 * n;
  if (blower) {
    const Value& w = ac["blower"];
    const double bar = .45 + .12 * f.turbo;
    supercharger = Obj({{"ratio", w["ratio"]},
                        {"lobes", w["lobes"]},
                        {"volume", Num(Round(cc * 1000 / 2 * .95 * (1 + bar) / w["ratio"].num / .86, 3))},
                        {"gain", Num(Round(Get(w, "gain", .5) * 1.6, 2))}});
  }
  if (Has(ac, "fireAt")) Set(eng, "fireAt", ac["fireAt"]);

  // ---- the widths
  auto width = [](Value& e) -> double& { return At(e, "d").num; };
  auto isPipe = [](const Value& e) { return e["type"].str == "pipe"; };
  auto isBox = [](const Value& e) { return e["type"].str == "muffler"; };
  const size_t end = line.size() - 1;
  if (Has(tuning, "muffler"))
    for (size_t k = 0; k < line.size(); k++)
      if (kind[k] == "turbo") width(line[k]) = tuning["muffler"].num;
  if (oneWidth) {
    const double d = Get(fit, "pipes", 60);
    if (!turbo) Set(manifold, "outD", fit["collector"][0]);
    for (size_t k = 0; k < end; k++)
      if (isPipe(line[k])) width(line[k]) = Round(d, 1);
    width(line[end]) = d;
  }
  // at full throttle the gas must not go faster than 160 m/s: a pipe that is too thin would whistle, it is made wider
  const double bar = turbo ? boost : blower ? .45 : 0, kg = .92 * cc * (rotary ? 1.6 : 1) * redline / 120 * 1.28 * (1 + bar) / lines;
  auto speed = [&](double d, double share, double T) { return kg / share * 287 * T / (1.013e5 * kPi * d * d / 4e6); };
  const double each = double(std::set<int>(groups.begin(), groups.end()).size()) / lines;  // collectors in one line
  if (!plain) {
    double thin = 1e9;
    for (size_t k = 0; k < end; k++)
      if (isPipe(line[k])) thin = std::min(thin, width(line[k]));
    const double wider = thin < 1e8 ? std::max(1.0, std::sqrt(speed(thin, 1, 950) / 160)) : 1;
    if (wider > 1.01)
      for (size_t k = 0; k < end; k++)
        width(line[k]) = isPipe(line[k]) ? Round(width(line[k]) * wider, 1) : Whole(width(line[k]) * std::min(wider, 1.35));
    double& tip = width(line[end]);
    tip = Round(std::max(tip, tip * std::sqrt(speed(tip, line[end]["n"].num, 900) / 160)), 1);
    double& d = At(manifold, "outD").num;
    d = Round(std::max(d, d * std::sqrt(speed(d, each, 1050) / (1 + (turbo ? bar : 0)) / 185)), 1);
  }
  if (turbo) {
    double& d = At(charger, "downD").num;
    d = Round(std::max(d, d * std::sqrt(speed(d, each, 950) / 170)), 1);
    // a turbo of the garage, like the racing ones with an electric motor on the shaft. Its wide turbine housing keeps the beat of each cylinder: a tight
    // one smooths them, and the engine sounds dull. The motor gives the boost that such a housing does not
    if (f.turbo) {
      const bool race = f.turbo == 2;
      Set(charger, "damp", 0), Set(charger, "power", race ? 2 : 1.4), Set(charger, "housing", race ? 3 : 2.25), Set(charger, "motor", 1.5);
    }
    // (its compressor is a little small, more so on one that blows early: too big, it would surge, and the sound would shake)
    if (f.turbo) Set(charger, "map", Round(.78 * std::min(1.0, 1.4 * charger["fullAt"].num / redline), 2));
  }

  // ---- the silencers. A stock one has a valve: at idle the gas goes through the wool, at full throttle the tube is straight
  auto valve = [](Value& e, double leak, double wool, bool vacuum) {
    Set(e, "valve", leak), Set(e, "valveWool", wool);
    if (vacuum) Set(e, "valveVacuum", 1);
  };
  for (size_t k = 0; k < line.size(); k++) {
    Value& e = line[k];
    if (!isBox(e)) continue;
    if (oneWidth) valve(e, .02, .6, false);
    else if (n <= 6 && (kind[k] == "oem" || kind[k] == "res")) valve(e, 5, 1.5, true);
  }

  // ---- tuning.json
  double lift = 9;
  if (!plain) {
    const Value& t = tuning;
    lift = Get(t, "exhaustLift", 9);
    if (Has(t, "steepness")) Set(physics, "steepness", t["steepness"]);
    if (Has(t, "overrunAir") && !(Has(physics, "fuelCut") && physics["fuelCut"].num == 0)) Set(physics, "overrunAir", t["overrunAir"]);
    if (Has(t, "dryClutch")) Set(physics, "dryClutch", t["dryClutch"]);
    if (lines == 2 && Has(t, "crossover") && !t["crossover"].boolean()) Set(out, "dual", Str("true"));
    At(manifold, "outL").num = Round(manifold["outL"].num * Get(t, "collectorLength", 1), 3);
    if (turbo) At(charger, "downD").num = Round(charger["downD"].num * std::max(1.0, Get(t, "pipeWidth", 1)), 1);
    if (const Value& last = t["lastMuffler"]; last.size() == 2)
      for (size_t k = line.size(); k-- > 0;)
        if (isBox(line[k])) {
          At(line[k], "l").num = Round(line[k]["l"].num * last[0].num, 3);
          width(line[k]) = Whole(width(line[k]) * last[1].num);
          break;
        }
    for (Value& e : line) {
      if (isPipe(e) && !Has(e, "n")) {
        width(e) = Round(width(e) * Get(t, "pipeWidth", 1), 1);
        if (Has(t, "pipeLength")) At(e, "l").num = Round(e["l"].num * t["pipeLength"].num, 3);
      }
      if (isBox(e) && Has(t, "wool")) Set(e, "wool", Round(Get(e, "wool", 1) * t["wool"].num, 2));
    }
    if (!oneWidth) {
      // at idle the engine itself is heard too, not only its pipes; and the shut silencer holds the pipes back
      Set(physics, "block", 1.5), Set(physics, "ticks", 3);
      const double wool = Get(t, "shutWool", 0);
      for (size_t k = 0; k < line.size() && n <= 6 && wool > 0; k++)
        if (isBox(line[k])) valve(line[k], Get(t, "shutLeak", .02), wool, true);
    }
  }
  // At idle: the two chambers of the silencer, its valve shut
  if (const Value& idle = tuning["idle"]; idle.isObject()) {
    Set(physics, "variation", idle["variation"]);
    Set(physics, "block", idle["block"]);
    for (size_t k = line.size(); k-- > 0;) {
      Value& e = line[k];
      if (!isBox(e)) continue;
      Set(e, "volume", Round(Get(idle, "volume", 0) / lines, 1));
      valve(e, Get(idle, "leak", .03), Get(e, "valveWool", 2.5), true);
      Set(e, "linkL", .15), Set(e, "linkR", .2), Set(e, "baffleR", .08), Set(e, "valveClose", 1.5);
      break;
    }
  }
  if (!rotary) Set(eng, "exLift", std::min(lift, eng["exCam"].num >= 280 ? 2.2 : 1.7));

  if (fitted) FitParts(Make(factory, factory, engine, {}, tuning), f, turbo ? boost : 0, line, eng, manifold, intake, physics, out);

  Set(out, "engine", eng);
  Set(out, "manifold", manifold);
  Set(out, "line", Arr(line));
  Set(out, "intake", intake);
  Set(out, "physics", physics);
  if (turbo) Set(out, "turbo", charger);
  if (blower) Set(out, "blower", supercharger);
  return out;
}

}  // namespace sheet
