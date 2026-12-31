#include "parts.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <map>
#include <string>
#include <tuple>

#include "sheet.h"
#include "voice.h"

namespace parts {
namespace {

using grw::json::Value;
constexpr size_t kRoom = 2100;  // engines a session can make: every one costs a sheet (a few kB), its synth comes and goes

Value g_parts;
size_t g_next = 0;
std::map<std::tuple<std::string, Fit>, int> g_made;
re::CatalogLog g_log = nullptr;

Value& Child(Value& o, const std::string& k) {
  if (!o.isObject()) o = Value{}, o.type = Value::Type::Object;
  for (auto& [name, v] : o.obj)
    if (name == k) return v;
  o.obj.push_back({k, Value{}});
  return o.obj.back().second;
}

/** "set": objects are merged, the rest is replaced */
void Set(Value& to, const Value& by) {
  if (!by.isObject()) to = by;
  else for (const auto& [k, v] : by.obj) Set(Child(to, k), v);
}
/** "scale" and "add": numbers, and arrays number by number. What the sheet does not have stays out of it for a scale */
void Change(Value& to, const Value& by, bool add) {
  if (by.isObject()) {
    for (const auto& [k, v] : by.obj)
      if (add || to.find(k)) Change(Child(to, k), v, add);
  } else if (by.isArray()) {
    if (add && !to.isArray()) to = by;
    else for (size_t i = 0; i < std::min(to.arr.size(), by.arr.size()); i++) Change(to.arr[i], by.arr[i], add);
  } else if (by.isNumber()) {
    if (add) to.num = to.number(0) + by.num, to.type = Value::Type::Number;
    else if (to.isNumber()) to.num *= by.num;
  }
}
Value Str(const char* s) { return Value{.type = Value::Type::String, .str = s}; }

/** how far from stock the parts fitted so far have taken the exhaust. A part takes the place of what is there: of two that
 *  change the same size, the one that goes further from stock counts, not both */
struct Fitted {
  double pipe = 1, tip = 1, cat[2] = {1, 1}, res[2] = {1, 1}, muffler[2] = {1, 1};
  static double More(double& had, double want) {
    const double was = had;
    if (want > 0 && std::fabs(std::log(want)) > std::fabs(std::log(had))) had = want;
    return had / was;
  }
};

/** "line": what a freer exhaust does to the one there, the fields of a change of the stock line in RenewedEngine's
 *  exhausts.json. Two differences, as a tail pipe comes on top of a system: a muffler never gets more muffled by it,
 *  and "tips": n is at least that many. */
void ChangeLine(Value& sheet, const Value& by, Fitted& on) {
  Value& ac = Child(sheet, "acoustics");
  Value& line = Child(ac, "line");
  const auto kind = [](const Value& e) { return e["k"].string(); };
  const auto free = [](const std::string& type) { return type == "straight" ? 3 : type == "turbo" ? 2 : type == "chambered" ? 1 : 0; };
  size_t last = line.arr.size();  // the last muffler stays
  for (size_t i = 0; i < line.arr.size(); i++)
    if (kind(line.arr[i]) == "muffler") last = i;
  const auto drop = [&](const char* k) {
    return std::any_of(by["drop"].arr.begin(), by["drop"].arr.end(), [&](const Value& d) { return d.string() == k; });
  };
  const auto pair = [&](const char* k, double (&had)[2]) {
    const Value& v = by[k];
    return v.size() == 2 ? std::pair{Fitted::More(had[0], v[0].num), Fitted::More(had[1], v[1].num)} : std::pair{1.0, 1.0};
  };
  const double pipes = Fitted::More(on.pipe, by["pipeScale"].number(1)), tipD = Fitted::More(on.tip, by["tipScale"].number(1));
  const auto cat = pair("catScale", on.cat), res = pair("resScale", on.res), muffler = pair("mufflerScale", on.muffler);
  double bore = 0;  // of the pipe in front of the part, or of the first one after it
  for (const Value& e : line.arr)
    if (kind(e) == "pipe") { bore = e["d"].number(); break; }
  bool closed = false;
  for (size_t i = 0; i < line.arr.size(); i++) {
    Value& e = line.arr[i];
    if (kind(e) == "pipe") bore = e["d"].number();
    else if (bore > 0 && ((kind(e) == "cat" && drop("cat")) || (kind(e) == "res" && drop("res")) ||
                          (kind(e) == "muffler" && i != last && drop("premuffler")))) {
      Child(e, "k") = Str("pipe");
      Child(e, "d").num = bore;
      std::erase_if(e.obj, [](const auto& f) { return f.first == "type"; });
    }
    if (kind(e) == "pipe") Child(e, "d").num *= pipes;
    if (kind(e) == "cat") Child(e, "len").num *= cat.first, Child(e, "d").num *= cat.second;
    if (kind(e) == "res") Child(e, "len").num *= res.first, Child(e, "d").num *= res.second;
    if (kind(e) != "muffler") continue;
    if (const std::string type = by["mufflerType"].string(); free(type) > free(e["type"].string())) Child(e, "type") = Str(type.c_str());
    Child(e, "len").num *= muffler.first, Child(e, "d").num *= muffler.second;
    if (const Value& k = by["wool"]; k.isNumber() && e["type"].string() == "straight") Child(e, "wool") = k;
    closed |= e["type"].string() != "straight";
  }
  Value& tips = Child(ac, "tips");
  for (const char* k : {"n", "d"}) {
    Value& v = Child(tips, k);
    v.num = *k == 'n' ? std::max(v.number(1), by["tips"]["n"].number(1)) : v.number(45) * tipD;
    v.type = Value::Type::Number;
  }
  // (a stock line with a silencer comes with the factory's clean fuelling: with a straight-through one it is over)
  if (Value* f = !closed && sheet.find("afterfire") ? &Child(sheet, "afterfire") : nullptr)
    std::erase_if(f->obj, [](const auto& v) { return v.first == "factory"; });
}
void Apply(Value& sheet, const Value& part, Fitted& on) {
  if (part["line"].isObject()) ChangeLine(sheet, part["line"], on);
  Change(sheet, part["scale"], false);
  Set(sheet, part["set"].isObject() ? part["set"] : Value{.type = Value::Type::Object});
  Change(sheet, part["add"], true);
}

/** what a part does on this car: from the car's own list, else from its family's, else from the family that one is based on */
const Value& Levels(const std::string& car, const char* part) {
  static const Value none;
  const Value* from = g_parts.find(car);
  if (!from) from = g_parts["families"].find(g_parts["cars"][car].string());
  for (int i = 0; from && i < 9; i++) {
    if (const Value* p = from->find(part)) return *p;
    from = g_parts["families"].find((*from)["base"].string());
  }
  return none;
}

/** the parts, in the order they go on */
struct Part {
  const char* name;
  int level;
};
std::array<Part, 7> Listed(const Fit& f) {
  return {{{"exhaust", f.exhaust}, {"tail", f.tail}, {"headers", f.headers}, {"intake", f.intake}, {"engine", f.engine}, {"turbo", f.turbo}, {"chip", f.chip}}};
}

/** the cars that play on engine.h: their sheet as they left the factory, and their entry of tuning.json */
struct Live {
  std::string engine;
  Value factory, tuning;
};
std::map<std::string, Live> g_live;

/** the parts of the garage, put on a sheet one after the other */
void Fitting(Value& sheet, const std::string& car, const Fit& fit) {
  Fitted on;
  for (const auto& p : Listed(fit))
    if (const Value& levels = Levels(car, p.name); p.level > 0 && levels.size()) Apply(sheet, levels[std::min(size_t(p.level), levels.size()) - 1], on);
  // a turbo fitted to an engine that had none comes on a manifold of its own: the headers' level says which
  if (const Value& turbo = Levels(car, "turbo"); fit.turbo > 0 && turbo.size()) {
    const Value& manifolds = turbo[std::min(size_t(fit.turbo), turbo.size()) - 1]["headers"];
    if (size_t(fit.headers) < manifolds.size()) Apply(sheet, manifolds[size_t(fit.headers)], on);
  }
  if (!fit.pops) Child(Child(sheet, "afterfire"), "overrunFuel") = Value{.type = Value::Type::Number, .num = 0};
}

/** the sheet of engine.h for this car with these parts, put in its profile */
void PutLive(Value& profile, const std::string& car, const Live& live, const Fit& fit) {
  Value fitted = live.factory;
  Fitting(fitted, car, fit);
  const Value made = sheet::Make(fitted, live.factory, live.engine, fit, live.tuning);
  Child(profile, "idleRpm") = made["idle"];
  Child(profile, "live") = made;
}

/** every petrol car of the pack gets a profile of its own (two cars may share one), with a sheet for engine.h */
void LoadLive(re::Catalog& cat, const std::filesystem::path& dir, const std::map<std::string, std::string>& chosen) {
  std::string err;
  const Value leveler = grw::json::parseFile(dir / L"leveler.json", &err);
  if (!leveler.isObject()) return g_log("leveler.json: %s: the cars keep RenewedEngine's own synth", err.empty() ? "not found" : err.c_str());
  const Value tuning = grw::json::parseFile(dir / L"tuning.json", &err);
  if (!tuning.isObject()) return g_log("tuning.json: %s: the cars keep RenewedEngine's own synth", err.empty() ? "not found" : err.c_str());
  engine::Voice::SetLeveler(leveler);
  grw::EngineSynth::makeGuest = &engine::Voice::Make;
  for (auto& [name, veh] : cat.vehicles) {
    if (veh.stock < 0 || chosen.count(name)) continue;  // (an engine chosen in the ini keeps RenewedEngine's synth)
    const grw::CarSpec& stock = cat.profiles[size_t(veh.stock)];
    if (stock.engineType == grw::EngineType::Diesel) continue;
    Value profile = stock.raw;
    if (!profile.find("ownId")) Child(profile, "ownId") = Str(stock.id.c_str());
    Child(profile, "id") = Str(("live:" + name).c_str());
    const Live& live = g_live[name] = {veh.engine, sheet::Factory(stock.raw, name, veh.engine, tuning[name]), tuning[name]};
    PutLive(profile, name, live, {});
    cat.profiles[g_next] = grw::carFromJson(profile);
    veh.stock = int(g_next++);
  }
  g_log("live engines: %d cars", int(g_live.size()));
}

}  // namespace

void Load(re::Catalog& cat, const std::filesystem::path& file, re::CatalogLog log, const std::map<std::string, std::string>& chosen) {
  g_log = log;
  std::string err;
  g_parts = grw::json::parseFile(file, &err);
  if (!g_parts.isObject()) log("parts.json: %s: the parts of the garage do not change the sound", err.empty() ? "not found" : err.c_str());
  g_next = cat.profiles.size();
  cat.profiles.resize(g_next + kRoom);
  LoadLive(cat, file.parent_path(), chosen);
}

int Profile(re::Catalog& cat, const re::CatalogVehicle& veh, const Fit& fit) {
  std::string what;
  for (const auto& p : Listed(fit))
    if (p.level > 0 && Levels(veh.name, p.name).size()) what += std::string(1, '+') + p.name + std::to_string(p.level);
  if (what.empty()) return veh.stock;
  auto [it, isNew] = g_made.try_emplace({veh.name, fit}, veh.stock);
  if (!isNew) return it->second;
  if (g_next >= cat.profiles.size()) {
    g_log("too many different engines in one session: '%s' of %s is not heard", what.c_str(), veh.name.c_str());
    return veh.stock;
  }
  Value sheet = cat.profiles[size_t(veh.stock)].raw;
  Fitting(sheet, veh.name, fit);
  // (the car stays the same car: its own small differences do not change with what is fitted to it)
  const auto live = g_live.find(veh.name);
  if (live == g_live.end()) Child(sheet, "ownId") = Str(cat.profiles[size_t(veh.stock)].id.c_str());
  else PutLive(sheet, veh.name, live->second, fit);
  Child(sheet, "id").str += what;
  // (the slot is filled before anything can name it: the sound's threads only read the ones they were given)
  cat.profiles[g_next] = grw::carFromJson(sheet);
  return it->second = int(g_next++);
}

Places Where(const std::string& car) {
  Places p;
  for (const auto& [kind, place] : g_parts["places"].obj) {
    const Value& cars = place["cars"];
    if (std::none_of(cars.arr.begin(), cars.arr.end(), [&](const Value& c) { return c.string() == car; })) continue;
    int i = 0;
    for (const char* what : {"exhaust", "intake", "engine"}) {
      if (const Value& at = place[what]; at.size() == 3) p.at[i] = {at[0].num, at[1].num, at[2].num};
      i++;
    }
  }
  return p;
}

}  // namespace parts
