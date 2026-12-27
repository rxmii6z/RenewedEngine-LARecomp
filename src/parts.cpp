#include "parts.h"

#include <algorithm>
#include <map>
#include <string>
#include <tuple>

namespace parts {
namespace {

using grw::json::Value;
constexpr size_t kRoom = 2000;  // engines a session can make: every one costs a sheet (a few kB), its synth comes and goes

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

/** "line": what a freer exhaust does to the one there, the fields of a change of the stock line in RenewedEngine's
 *  exhausts.json. Two differences, as a tail pipe comes on top of a system: a muffler never gets more muffled by it,
 *  and "tips": n is at least that many. */
void ChangeLine(Value& sheet, const Value& by) {
  Value& ac = Child(sheet, "acoustics");
  Value& line = Child(ac, "line");
  const auto kind = [](const Value& e) { return e["k"].string(); };
  const auto free = [](const std::string& type) { return type == "straight" ? 2 : type == "turbo" ? 1 : 0; };
  const auto drop = [&](const char* k) {
    return std::any_of(by["drop"].arr.begin(), by["drop"].arr.end(), [&](const Value& d) { return d.string() == k; });
  };
  size_t last = line.arr.size();  // the last muffler stays
  for (size_t i = 0; i < line.arr.size(); i++)
    if (kind(line.arr[i]) == "muffler") last = i;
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
    if (kind(e) == "pipe") Child(e, "d").num *= by["pipeScale"].number(1);
    if (kind(e) != "muffler") continue;
    if (const std::string type = by["mufflerType"].string(); free(type) > free(e["type"].string())) Child(e, "type") = Str(type.c_str());
    if (const Value& k = by["mufflerScale"]; k.size() == 2) Child(e, "len").num *= k[0].num, Child(e, "d").num *= k[1].num;
    closed |= e["type"].string() != "straight";
  }
  Value& tips = Child(ac, "tips");
  for (const char* k : {"n", "d"}) {
    Value& v = Child(tips, k);
    v.num = *k == 'n' ? std::max(v.number(1), by["tips"]["n"].number(1)) : v.number(45) * by["tipScale"].number(1);
    v.type = Value::Type::Number;
  }
  // (a stock line with a silencer comes with the factory's clean fuelling: with a straight-through one it is over)
  if (Value* f = !closed && sheet.find("afterfire") ? &Child(sheet, "afterfire") : nullptr)
    std::erase_if(f->obj, [](const auto& v) { return v.first == "factory"; });
}
void Apply(Value& sheet, const Value& part) {
  if (part["line"].isObject()) ChangeLine(sheet, part["line"]);
  Change(sheet, part["scale"], false);
  Set(sheet, part["set"].isObject() ? part["set"] : Value{.type = Value::Type::Object});
  Change(sheet, part["add"], true);
}

/** the exhaust as an entry of its own in vehicles.json ("<car>+l<level>_t<model>"), -1 if the pack has none */
int WithExhaust(const re::Catalog& cat, const re::CatalogVehicle& veh, int level, int tail) {
  for (const int t : {tail, 0})  // (a model the pack does not know sounds like the stock one)
    if (const auto v = cat.vehicles.find(veh.name + "+l" + std::to_string(level) + "_t" + std::to_string(t)); v != cat.vehicles.end())
      return v->second.stock;
  return -1;
}

/** what a part does on this car: from the car's own list, else from its family's, else from the family that one is based on */
const Value& Levels(const std::string& car, const char* part) {
  static const Value none;
  const Value* from = g_parts.find(car);
  if (!from) from = g_parts["families"].find(g_parts["cars"][car].string());
  for (int i = 0; from && i < 4; i++) {
    if (const Value* p = from->find(part)) return *p;
    from = g_parts["families"].find((*from)["base"].string());
  }
  return none;
}

}  // namespace

void Load(re::Catalog& cat, const std::filesystem::path& file, re::CatalogLog log) {
  g_log = log;
  std::string err;
  g_parts = grw::json::parseFile(file, &err);
  if (!g_parts.isObject()) log("parts.json: %s: only the exhaust changes the sound", err.empty() ? "not found" : err.c_str());
  g_next = cat.profiles.size();
  cat.profiles.resize(g_next + kRoom);
}

int Profile(re::Catalog& cat, const re::CatalogVehicle& veh, const Fit& fit) {
  const int entry = WithExhaust(cat, veh, fit.exhaust, fit.tail), from = entry < 0 ? veh.stock : entry;
  const struct { const char* name; int level; } list[] = {
      {"exhaust", entry < 0 ? fit.exhaust : 0}, {"tail", entry < 0 ? fit.tail : 0}, {"headers", fit.headers},
      {"intake", fit.intake}, {"engine", fit.engine}, {"chip", fit.chip}, {"turbo", fit.turbo}};
  std::string what;
  int sum = 0;
  for (const auto& p : list)
    if (p.level > 0 && Levels(veh.name, p.name).size()) sum += p.name == std::string("tail") ? 1 : p.level, what += std::string(1, '+') + p.name + std::to_string(p.level);
  if (what.empty()) return from;
  auto [it, isNew] = g_made.try_emplace({veh.name, fit}, from);
  if (!isNew) return it->second;
  if (g_next >= cat.profiles.size()) {
    g_log("too many different engines in one session: '%s' of %s is not heard", what.c_str(), veh.name.c_str());
    return from;
  }
  Value sheet = cat.profiles[size_t(from)].raw;
  for (const auto& p : list)
    if (const Value& levels = Levels(veh.name, p.name); p.level > 0 && levels.size()) Apply(sheet, levels[std::min(size_t(p.level), levels.size()) - 1]);
  // a turbo fitted to an engine that had none comes on a manifold of its own: the headers' level says which
  if (const Value& turbo = Levels(veh.name, "turbo"); fit.turbo > 0 && turbo.size()) {
    const Value& manifolds = turbo[std::min(size_t(fit.turbo), turbo.size()) - 1]["headers"];
    if (size_t(fit.headers) < manifolds.size()) Apply(sheet, manifolds[size_t(fit.headers)]);
  }
  // every part is set to be heard alone: a car with all of them would come out far too loud
  const Value& many = Levels(veh.name, "many");
  const double over = std::max(0.0, sum - many["from"].number(0));
  Value& voice = Child(sheet, "voice");
  for (const char* k : {"level", "idleLevel"}) {
    Value& v = Child(voice, k);
    v.num = v.number(0) + over * many[k].number(0), v.type = Value::Type::Number;
  }
  // (the car stays the same car: its own small differences do not change with what is fitted to it)
  Child(sheet, "ownId") = Str(cat.profiles[size_t(veh.stock)].id.c_str());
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
