#pragma once

#include <Arbitration.h>
#include <stddef.h>
#include <stdint.h>

namespace datv {

struct ProgramFeedback {
  bool synchronized = false;
  bool valid = false;
  uint16_t program = 0;
  uint32_t generation = 0;
  bool inTransition = false;
  size_t inFlight = 0;
  bool keyValid = false, keyOn = false, keyMoving = false;
  bool clipReady = false, playing = false, cued = false;
  bool keyIdleId = false; // Explicit S3 direct serial profile only.

  template<class State>
  void readStation(const State& state) {
    keyValid = state.version && state.dsk[0].valid;
    keyOn = state.dsk[0].onAir;
    keyMoving = state.dsk[0].transitioning;
    clipReady = state.idClipLoaded && state.idClipValid;
    playing = state.idClipPlaying;
    cued = state.idClipCued;
  }
};

struct ProgramObservation {
  bool changed = false;
  bool external = false;
  uint16_t program = 0;
};

enum class ProgramAction : uint8_t {
  None, Request, RestartSession, PauseUnconfirmed, FadeId, CueClip, PlayClip
};

constexpr uint16_t kStationPlayer = 3020; // ATEM Media Player 2 fill


struct ProgramDecision {
  ProgramAction action = ProgramAction::None;
  uint16_t source = kNoSource;
  const char* reason = "";
};

// Coordinates decisions with actual Program feedback. It never queues an
// obsolete source behind an unresolved automatic request. All timing and state
// are independent of Arduino/networking, allowing loss/override races to be
// reproduced in native tests.
class ProgramCoordinator {
 public:
  // Explicit Pause/Resume/configuration reset the decision budget. The latest
  // observed Program baseline remains useful when control mode changes.
  void reset();
  // A real lost/replaced UDP session drops work but retains the retry budget and
  // one possibly-applied target until fresh state arrives. A feedback packet
  // gap does NOT call this function.
  void sessionLost();
  ProgramObservation observe(const ProgramFeedback& feedback, bool automatic,
                             bool respectExternalControl);
  ProgramDecision decide(const ProgramFeedback& feedback, uint16_t desired,
                         uint32_t now);
  ProgramDecision route(const ProgramFeedback& feedback, const Selection& selection,
                        MultiPolicy policy, uint32_t now);
  const char* idStatus() const;
  const char* idleStatus() const;
  uint32_t idleRemaining(uint32_t now) const;
  bool requestPtt() const { return live_ || idle_; }
  void recordAttempt(uint16_t source, bool accepted, uint32_t now);
  uint8_t attempts() const { return attempts_; }
  uint16_t pendingSource() const { return pending_; }
  uint16_t desiredSource() const { return desired_; }
  static bool mustAbandonOnPause(bool automatic, size_t inFlight) {
    return automatic && inFlight > 0;
  }

 private:
  enum class Id { Ready, FadeIn, Taking, Holding, FadeOut, Shown, IdleFadeIn, IdleOn };
  enum class Clip { Waiting, Cueing, Starting, Playing, Finished };
  Id id_ = Id::Ready;
  Clip clip_ = Clip::Waiting;
  bool live_ = false, idle_ = false, stopClip_ = false;
  uint32_t idSince_ = 0, idleSince_ = 0, clipSince_ = 0, generation_ = 0;
  uint16_t desired_ = kNoSource;
  uint16_t pending_ = kNoSource;
  uint16_t possiblyApplied_ = kNoSource;
  uint16_t lastProgram_ = 0;
  uint32_t lastGeneration_ = 0;
  uint32_t pendingSince_ = 0;
  uint32_t lastAttemptAt_ = 0;
  uint8_t attempts_ = 0;
  bool haveAttempt_ = false;
  bool haveProgram_ = false;
  bool haveGeneration_ = false;
  bool resynchronizing_ = true;
};

}  // namespace datv
