// What RenewedEngine's sound output calls in place of AudioRender (see CMakeLists.txt): its engines, in the game's reverb.
#include "output.h"

#include "audio.h"
#include "limiter.h"
#include "room.h"
#include "speaker.h"

namespace re {

void AudioRenderInRoom(float* out, int blocks) {
  static Speaker speaker;
  static Limiter last;
  const int frames = blocks * kAudioBlock;
  AudioRender(out, blocks);
  for (int i = 0; i < 2 * frames; i++) out[i] *= kUp;
  room::Process(out, frames);
  speaker.process(out, frames);
  last.process(out, frames);
}

}  // namespace re
