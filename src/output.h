// RenewedEngine bends what comes near full scale. So the engines are asked for this much quieter, and turned up again after
// it, where src/limiter.h keeps them under full scale without bending them.
#pragma once
constexpr float kQuiet = 0.125f;
// how much they are turned up: to half of what the volume asks, so that they sit with the game's own sounds and a race exhaust has room
constexpr float kUp = 0.5f / kQuiet;
