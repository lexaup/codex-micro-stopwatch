#include <cassert>

#include "WirelessAudioHandoff.h"

int main() {
  using namespace wireless_audio_handoff;

  Coordinator handoff;
  assert(handoff.state() == State::MicrophoneReady);
  assert(handoff.requestChime(true) == Action::None);
  assert(handoff.state() == State::MicrophoneReady);

  assert(handoff.requestChime(false) ==
         Action::PauseMicrophoneAndStartChime);
  assert(handoff.state() == State::ChimeStarting);
  assert(handoff.chimeStarted(true) == Action::None);
  assert(handoff.state() == State::ChimePlaying);
  assert(handoff.poll(true, 99) == Action::None);
  assert(handoff.poll(false, 100) == Action::None);
  assert(handoff.state() == State::ChimeDraining);
  assert(handoff.poll(false, 147) == Action::None);
  assert(handoff.poll(false, 148) ==
         Action::StopSpeakerAndResumeMicrophone);
  assert(handoff.state() == State::MicrophoneRestoring);
  handoff.microphoneRestored(true);
  assert(handoff.state() == State::MicrophoneReady);

  assert(handoff.requestChime(false) ==
         Action::PauseMicrophoneAndStartChime);
  assert(handoff.chimeStarted(true) == Action::None);
  assert(handoff.requestMicrophone() ==
         Action::StopSpeakerAndResumeMicrophone);
  assert(handoff.state() == State::MicrophoneRestoring);
  handoff.microphoneRestored(true);
  assert(handoff.state() == State::MicrophoneReady);

  assert(handoff.requestChime(false) ==
         Action::PauseMicrophoneAndStartChime);
  assert(handoff.chimeStarted(false) ==
         Action::StopSpeakerAndResumeMicrophone);
  handoff.microphoneRestored(false);
  assert(handoff.state() == State::Failed);
  assert(handoff.requestMicrophone() ==
         Action::StopSpeakerAndResumeMicrophone);
  handoff.microphoneRestored(true);
  assert(handoff.state() == State::MicrophoneReady);
}
