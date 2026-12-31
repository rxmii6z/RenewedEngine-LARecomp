// The sheet of engine.h, made from the pack: the real sizes of the car, with the parts of the garage already on it, turned into pipes,
// boxes and valves. What a car needs beyond its sizes is in tuning.json, never here (docs/TUNING.md).
#pragma once
#include <string>

#include "grw/json.h"
#include "parts.h"

namespace sheet {

/** RenewedEngine's sheet of a car, as it left the factory and ready for its parts. engine: its name in engines.json */
grw::json::Value Factory(grw::json::Value car, const std::string& name, const std::string& engine, const grw::json::Value& tuning);
/** car: that sheet with its parts on. factory: without them. tuning: the car's entry of tuning.json */
grw::json::Value Make(const grw::json::Value& car, const grw::json::Value& factory, const std::string& engine, const parts::Fit& fit,
                      const grw::json::Value& tuning);

}  // namespace sheet
