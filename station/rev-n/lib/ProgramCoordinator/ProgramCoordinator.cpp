#include "ProgramCoordinator.h"

namespace datv {
namespace {
constexpr uint32_t kRequestSpacingMs = 500;
constexpr uint32_t kConfirmationTimeoutMs = 2000;
constexpr uint8_t kMaximumAttempts = 3;
}

void ProgramCoordinator::reset() {
  id_ = Id::Ready;
  clip_ = Clip::Waiting;
  live_ = idle_ = stopClip_ = false;
  generation_ = 0;
  desired_ = pending_ = possiblyApplied_ = kNoSource;
  attempts_ = 0;
  haveAttempt_ = false;
}

void ProgramCoordinator::sessionLost() {
  if (pending_ != kNoSource) possiblyApplied_ = pending_;
  pending_ = kNoSource;
  resynchronizing_ = true;
  // Deliberately keep desired_, attempts_ and lastProgram_. Repeated network
  // failure must not give one unconfirmed source an unlimited request budget.
}

ProgramObservation ProgramCoordinator::observe(const ProgramFeedback& feedback,
                                               bool automatic,
                                               bool respectExternalControl) {
  ProgramObservation result;
  if (!feedback.synchronized || !feedback.valid) {
    if (!feedback.valid) sessionLost();
    return result;
  }
  if (haveGeneration_ && feedback.generation != lastGeneration_) sessionLost();
  lastGeneration_ = feedback.generation;
  haveGeneration_ = true;
  const bool expectedOwnChange = feedback.program == pending_ ||
                                (resynchronizing_ && feedback.program == possiblyApplied_);
  result.changed = !haveProgram_ || feedback.program != lastProgram_;
  result.external = result.changed && haveProgram_ && automatic &&
                    respectExternalControl && !expectedOwnChange;
  result.program = feedback.program;
  // Update from the snapshot before the caller possibly resets the transport.
  lastProgram_ = feedback.program;
  haveProgram_ = true;
  if (feedback.program == pending_) pending_ = kNoSource;
  if (feedback.program == desired_) attempts_ = 0;
  possiblyApplied_ = kNoSource;
  resynchronizing_ = false;
  return result;
}

ProgramDecision ProgramCoordinator::decide(const ProgramFeedback& feedback,
                                          uint16_t desired, uint32_t now) {
  ProgramDecision result;
  if (desired != desired_) {
    desired_ = desired;
    attempts_ = 0;
    // Do not discard pending_: its expected feedback can still be on the wire.
    // Do not reset request spacing merely because a different source won.
  }
  // Loss of feedback does not make an obsolete outgoing command safe to keep
  // retransmitting. Cancel it even during a recoverable receive sequence gap.
  if (pending_ != kNoSource && pending_ != desired && feedback.inFlight > 0) {
    result.action = ProgramAction::RestartSession;
    result.reason = "Source decision changed; abandoning an unacknowledged Program request";
    return result;
  }
  if (!feedback.synchronized || !feedback.valid) return result;
  if (pending_ != kNoSource) {
    if (static_cast<uint32_t>(now - pendingSince_) >= kConfirmationTimeoutMs) {
      // ACK without matching Program feedback is not a successful take. Reset
      // rather than stacking another command onto an ambiguous old session.
      result.action = ProgramAction::RestartSession;
      result.reason = "Program confirmation timed out; requesting fresh ATEM state";
    }
    return result;
  }
  if (desired == kNoSource) return result;
  if (feedback.program == desired) {
    attempts_ = 0;
    return result;
  }
  if (feedback.inTransition || feedback.inFlight > 0) return result;
  if (attempts_ >= kMaximumAttempts) {
    result.action = ProgramAction::PauseUnconfirmed;
    result.reason = "Program not confirmed after three requests; automation paused";
    return result;
  }
  if (haveAttempt_ && static_cast<uint32_t>(now - lastAttemptAt_) < kRequestSpacingMs) return result;
  result.action = ProgramAction::Request;
  result.source = desired;
  return result;
}

namespace {
constexpr uint32_t kFadeTimeout = 15000; // supports slow 250-frame fades
constexpr uint32_t kIdHold = 5000;
constexpr uint32_t kLossHold = 10000;
constexpr uint32_t kClipAt = kLossHold + 60000;
constexpr uint32_t kReleaseAt = kLossHold + 240000;
ProgramDecision fault(const char* reason) {
  return {ProgramAction::PauseUnconfirmed, kNoSource, reason};
}
}

const char* ProgramCoordinator::idStatus() const {
  switch (id_) {
    case Id::IdleFadeIn: return "Fading idle DSK 1 on";
    case Id::IdleOn: return "DSK 1 idle ID on air";
    case Id::FadeIn: return "Fading DSK 1 on";
    case Id::Taking: return "Waiting for Program";
    case Id::Holding: return "DSK 1 ID on air";
    case Id::FadeOut: return "Fading DSK 1 off";
    default: return "";
  }
}

const char* ProgramCoordinator::idleStatus() const {
  if (!idle_) return "";
  switch (clip_) {
    case Clip::Waiting: return "No lock";
    case Clip::Cueing: return "Cueing MP2";
    case Clip::Starting: return "Starting MP2";
    case Clip::Playing: return "MP2 ID playing";
    case Clip::Finished: return "MP2 ID finished";
  }
  return "";
}

uint32_t ProgramCoordinator::idleRemaining(uint32_t now) const {
  const uint32_t elapsed = now - idleSince_;
  return idle_ && elapsed < kReleaseAt ? kReleaseAt - elapsed : 0;
}

ProgramDecision ProgramCoordinator::route(const ProgramFeedback& f, const Selection& s,
                                          MultiPolicy policy, uint32_t now) {
  if (policy != MultiPolicy::W6cx) return decide(f, s.source, now);
  // A DSK AUTO is a toggle. Never infer key state or issue a second toggle
  // to recover a lost session. The operator must check the key before resuming.
  if (!f.synchronized || !f.valid || (generation_ && f.generation != generation_))
    return fault("W6CX lost switcher feedback; check DSK 1 before resuming");
  generation_ = f.generation;
  const bool busy = f.inTransition || f.inFlight || pending_ != kNoSource;
  const bool locked = s.eligibleCount != 0;
  if (locked) {
    if (idle_) {
      stopClip_ = clip_ == Clip::Playing || clip_ == Clip::Starting;
      clip_ = Clip::Waiting;
    }
    idle_ = false;
    live_ = true;
  } else if (live_) {
    live_ = false;
    idle_ = true;
    idleSince_ = now;
  }
  const uint32_t elapsed = now - idleSince_;
  if (idle_ && elapsed >= kReleaseAt) {
    idle_ = false;
    stopClip_ = clip_ == Clip::Playing || clip_ == Clip::Starting;
    clip_ = Clip::Waiting;
  }
  uint16_t target = s.source;
  if (idle_ && elapsed < kLossHold) target = kNoSource; // hold the picture
  if (!locked && elapsed >= kLossHold && id_ == Id::Shown) id_ = Id::Ready;

  // Direct S3 GVG100 uses the same preloaded DSK 1 over M/E 1 for
  // both IDs. Keep the fallback on Program and own only our own fade.
  if (f.keyIdleId && idle_ && elapsed >= kClipAt && id_ == Id::Ready) {
    if (!f.keyValid || f.keyOn || f.keyMoving)
      return fault("Check DSK 1 before the idle ID");
    if (busy || f.program != target) return decide(f, target, now);
    id_ = Id::IdleFadeIn;
    idSince_ = now;
    return {ProgramAction::FadeId, kNoSource, "Fade idle DSK 1 on over fallback"};
  }
  if (id_ == Id::IdleFadeIn) {
    if (now - idSince_ >= kFadeTimeout) return fault("Idle ID fade unconfirmed");
    if (!f.keyValid || f.keyMoving || !f.keyOn || f.inFlight) return {};
    id_ = Id::IdleOn;
  }
  if (id_ == Id::IdleOn) {
    if (!f.keyValid || !f.keyOn || f.keyMoving)
      return fault("DSK 1 changed externally during idle ID");
    if (locked) id_ = Id::Taking; // reuse the ID for 5 s from the new live take
    else if (!idle_ && !busy) {
      id_ = Id::FadeOut;
      idSince_ = now;
      return {ProgramAction::FadeId, kNoSource, "Fade idle DSK 1 off"};
    }
  }

  if (locked && id_ == Id::Ready) {
    if (!f.keyValid) return fault("W6CX needs verified DSK 1 feedback");
    if (busy || f.keyMoving) return decide(f, kNoSource, now);
    if (f.keyOn) {
      id_ = Id::Shown; // already on air: do not remove an operator's key
    } else {
      id_ = Id::FadeIn;
      idSince_ = now;
      return {ProgramAction::FadeId, kNoSource, "First lock: fade DSK 1 on"};
    }
  }
  if (id_ == Id::FadeIn || id_ == Id::FadeOut) {
    const bool entering = id_ == Id::FadeIn;
    if (now - idSince_ >= kFadeTimeout)
      return fault("DSK 1 fade unconfirmed; check key and resume manually");
    if (!f.keyValid || f.keyMoving || f.keyOn != entering || f.inFlight) {
      // Only the opening fade gates a take. Changes in the number of locks
      // must still reach Program while the ID fades away.
      if (!entering && locked) return decide(f, target, now);
      return {};
    }
    if (!entering) {
      id_ = locked || elapsed < kLossHold ? Id::Shown : Id::Ready;
    } else {
      id_ = Id::Taking;
    }
  }
  if (id_ == Id::Taking || id_ == Id::Holding) {
    if (!f.keyValid || !f.keyOn || f.keyMoving)
      return fault("DSK 1 changed externally during ID; automation paused");
    if (id_ == Id::Taking && locked && f.program == target && !f.inTransition &&
        pending_ == kNoSource) {
      id_ = Id::Holding;
      idSince_ = now; // five seconds from actual Program feedback, not the UDP ACK
    }
    if ((!locked || (id_ == Id::Holding && now - idSince_ >= kIdHold)) && !busy) {
      id_ = Id::FadeOut;
      idSince_ = now;
      return {ProgramAction::FadeId, kNoSource, "Fade DSK 1 off"};
    }
  }

  if (!f.keyIdleId && idle_ && elapsed >= kClipAt && clip_ != Clip::Finished) {
    if (!f.clipReady) return fault("MP2 clip or playback feedback unavailable");
    if ((clip_ == Clip::Cueing || clip_ == Clip::Starting) &&
        now - clipSince_ >= kConfirmationTimeoutMs)
      return fault("MP2 playback command unconfirmed");
    if (clip_ == Clip::Waiting && !busy) {
      clip_ = Clip::Cueing;
      clipSince_ = now;
      return {ProgramAction::CueClip, kNoSource, "Cue MP2 idle ID"};
    }
    if (clip_ == Clip::Cueing && !busy && f.cued && !f.playing) {
      clip_ = Clip::Starting;
      clipSince_ = now;
      return {ProgramAction::PlayClip, kNoSource, "Play MP2 idle ID"};
    }
    if (clip_ == Clip::Starting && f.playing) clip_ = Clip::Playing;
    if (clip_ == Clip::Playing) {
      if (f.playing) target = kStationPlayer;
      else clip_ = Clip::Finished; // one-shot clip ended; restore fallback
    }
  }
  if (stopClip_ && !busy && f.program != kStationPlayer && f.program == target) {
    stopClip_ = false;
    if (f.playing)
      return {ProgramAction::CueClip, kNoSource, "Stop MP2 after returning to live or fallback"};
  }
  return decide(f, target, now);
}

void ProgramCoordinator::recordAttempt(uint16_t source, bool accepted, uint32_t now) {
  if (source != desired_) {
    desired_ = source;
    attempts_ = 0;
  }
  if (attempts_ < kMaximumAttempts) ++attempts_;
  haveAttempt_ = true;
  lastAttemptAt_ = now;
  if (accepted) {
    pending_ = source;
    pendingSince_ = now;
  }
}

}  // namespace datv
