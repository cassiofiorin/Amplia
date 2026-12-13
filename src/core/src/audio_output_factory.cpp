#include "wamp/audio_output.h"

namespace wamp {

std::unique_ptr<IAudioOutput> makeDefaultAudioOutput() {
#if defined(_WIN32)
  return makeWASAPIOutput();
#else
  return makePipeWireOutput();
#endif
}

}  // namespace wamp
