#include "parts.h"

#include <algorithm>
#include <map>
#include <string>
#include <tuple>

namespace parts {
namespace {

using grw::json::Value;
constexpr size_t kRoom = 600;  // engines a session can make: every one costs a sheet (a few kB), its synth comes and goes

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
void Apply(Value& sheet, const Value& part) {
  Change(sheet, part["scale"], false);
  Set(sheet, part["set"].isObject() ? part["set"] : Value{.type = Value::Type::Object});
  Change(sheet, part["add"], true);
}

int WithExhaust(const re::Catalog& cat, const re::CatalogVehicle& veh, int level, int tail) {
  for (const int t : {tail, 0})  // (a model the pack does not know sounds like the stock one)
    if (const auto v = cat.vehicles.find(veh.name + "+l" + std::to_string(level) + "_t" + std::to_string(t)); v != cat.vehicles.end())
      return v->second.stock;
    else if (level == 0 && t == 0) break;
  return veh.stock;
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
  const int from = WithExhaust(cat, veh, fit.exhaust, fit.tail);
  const Value& mine = g_parts[veh.name];
  struct { const char* name; int level; } const list[] = {
      {"headers", fit.headers}, {"intake", fit.intake}, {"engine", fit.engine}, {"chip", fit.chip}, {"turbo", fit.turbo}};
  std::string what;
  int sum = 0;
  for (const auto& p : list)
    if (p.level > 0 && mine[p.name].size()) sum += p.level, what += std::string(1, '+') + p.name + std::to_string(p.level);
  if (what.empty()) return from;
  auto [it, isNew] = g_made.try_emplace({veh.name, fit}, from);
  if (!isNew) return it->second;
  if (g_next >= cat.profiles.size()) {
    g_log("too many different engines in one session: '%s' keeps its exhaust's sound only", what.c_str());
    return from;
  }
  Value sheet = cat.profiles[size_t(from)].raw;
  for (const auto& p : list)
    if (const Value& levels = mine[p.name]; p.level > 0 && levels.size()) Apply(sheet, levels[std::min(size_t(p.level), levels.size()) - 1]);
  // every part is set to be heard alone: a car with all of them would come out far too loud
  const Value& many = mine["many"];
  const double over = std::max(0.0, sum - many["from"].number(0));
  Value& voice = Child(sheet, "voice");
  for (const char* k : {"level", "idleLevel"}) {
    Value& v = Child(voice, k);
    v.num = v.number(0) + over * many[k].number(0), v.type = Value::Type::Number;
  }
  Child(sheet, "id").str += what;
  // (the slot is filled before anything can name it: the sound's threads only read the ones they were given)
  cat.profiles[g_next] = grw::carFromJson(sheet);
  return it->second = int(g_next++);
}

}  // namespace parts
