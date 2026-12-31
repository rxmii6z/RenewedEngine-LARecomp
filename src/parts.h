// The engine as its parts from the garage make it: RenewedEngine's car, with the changes of parts.json put on its sheet.
#pragma once
#include <filesystem>
#include <map>
#include <string>

#include "audio.h"
#include "catalog.h"

namespace parts {

/** levels of the garage's PERFORMANCE page: 0 stock, 1, 2 */
struct Fit {
  int exhaust = 0, headers = 0, intake = 0, turbo = 0, engine = 0, chip = 0;
  int tail = 0;  // the exhaust fitted at the back (the part slot exh_pipe), 0 = stock
  bool pops = true;  // the pops of the chip: the ini's Pops
  auto operator<=>(const Fit&) const = default;
};

/** once, before the sound starts: reads parts.json, tuning.json and leveler.json, and keeps room for the engines to come (the list never moves
 *  afterwards). chosen: the cars whose engine is set in the ini */
void Load(re::Catalog& cat, const std::filesystem::path& file, re::CatalogLog log, const std::map<std::string, std::string>& chosen = {});
/** the profile of this car with these parts, made if it is new; the car's stock one when there is no more room */
int Profile(re::Catalog& cat, const re::CatalogVehicle& veh, const Fit& fit);

/** where the exhaust, the intake and the engine are heard from: right, up and back of the car's middle, in metres */
struct Places { re::V3 at[3] = {{0.45, -0.25, 2.1}, {0, 0.25, -1.8}, {0, 0.1, -1.3}}; };  // a front-engined car
Places Where(const std::string& car);

}  // namespace parts
