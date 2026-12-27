// What RenewedEngine's sound output calls in place of AudioRender (see CMakeLists.txt): its engines, in the game's reverb.
#include "audio.h"
#include "room.h"

namespace re {

void AudioRenderInRoom(float* out, int blocks) {
  AudioRender(out, blocks);
  room::Process(out, blocks * kAudioBlock);
}

}  // namespace re
