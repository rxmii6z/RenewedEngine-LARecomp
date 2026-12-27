// The game's own reverb, on the engines RenewedEngine renders.
//
// Midnight Club: Los Angeles looks above and below the camera and keeps two values: how much reverb (0.11 in the open,
// 0.5 under a roof, or what the ground says) and how big the place is. Every sound is sent to three reverbs (small,
// medium, large) by size, and its distance does not change its share. Each one is a Freeverb. The amounts, curves,
// settings and constants here are the game's (default.xex: 0x82165588 the sends, 0x8216A938 the settings).
// Not reproduced: a filter the game puts on the three reverbs.
#pragma once

namespace room {

/** game thread: the two values, as the game has them now */
void Set(float amount, float size);
/** [RenewedEngine] Reverb: 1 as the game, 0 off */
void SetLevel(float level);
/** audio thread: adds the reverb to interleaved stereo at 48 kHz */
void Process(float* io, int frames);

}  // namespace room
