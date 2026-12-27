// The engine as its parts from the garage make it: RenewedEngine's car, with the changes of parts.json put on its sheet.
#pragma once
#include <filesystem>

#include "catalog.h"

namespace parts {

/** levels of the garage's PERFORMANCE page: 0 stock, 1, 2 */
struct Fit {
  int exhaust = 0, headers = 0, intake = 0, turbo = 0, engine = 0, chip = 0;
  int tail = 0;  // the exhaust fitted at the back (the part slot exh_pipe), 0 = stock
  auto operator<=>(const Fit&) const = default;
};

/** once, before the sound starts: reads parts.json and keeps room for the engines to come (the list never moves afterwards) */
void Load(re::Catalog& cat, const std::filesystem::path& file, re::CatalogLog log);
/** the profile of this car with these parts, made if it is new; the car's stock one when there is no more room */
int Profile(re::Catalog& cat, const re::CatalogVehicle& veh, const Fit& fit);

}  // namespace parts
