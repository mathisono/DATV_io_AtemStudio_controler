#pragma once
#include <stdint.h>
namespace datv {
// These values are ATEM crosspoints and a bit per M/E 1 upstream key.
// Zero preview leaves the preview bus alone. Zero program means no cut.
struct Picture {
  uint16_t pgm = 0, pvw = 0;
  uint8_t keys = 0;
  bool dsk = false;
};
// Source numbers here are the ATEM inputs, independent of the order of the
// screw terminals. No source or lock is encoded as zero.
struct Locks {
  uint8_t src[6]{}, count=0, mask=0;
  void add(uint8_t source) {
    if (source>=1 && source<=6 && count<6 && !has(source)) {
      src[count++]=source;
      mask|=1u<<(source-1);
    }
  }
  uint8_t first() const { return count ? src[0] : 0; }
  uint8_t last() const { return count ? src[count-1] : 0; }
  bool has(uint8_t n) const {
    return n>=1 && n<=6 && (mask & (1u<<(n-1)));
  }
};
// A starter must qualify alone. A prior or simultaneous lock cannot confer
// eligibility by dropping later. A joined source can carry a running session.
struct RxStart {
  uint8_t previous=0, opener=0;
  bool qualified=false;
  bool sample(const Locks& locks) {
    if (!locks.has(opener)) opener=0;
    const auto lead=locks.first();
    if (locks.count==1 && (lead==1 || lead==3) && !(previous & (1u<<(lead-1)))) opener=lead;
    previous=locks.mask;
    return qualified=opener!=0;
  }
};
struct ReceiverDesk {
  static constexpr uint32_t returnMs=60000, timeoutMs=120000;
  static constexpr uint16_t mp1=3010;
  static constexpr uint8_t rx1=3;
  Picture target{};
  uint32_t lostAt=0, returnAt=0;
  uint8_t first=0, previousCount=0, previousMask=0;
  bool initialized=false, seen=false, elapsed=false;
  enum Mode { Idle, Waiting, Single, Multi, Countdown };
  Mode mode=Idle;
  uint32_t returnLeft(uint32_t now) const {
    return mode==Countdown && now-returnAt<returnMs ? returnMs-(now-returnAt) : 0;
  }
  uint32_t txLeft(uint32_t now) const {
    return !first && seen && !elapsed && now-lostAt<timeoutMs ? timeoutMs-(now-lostAt) : 0;
  }
  bool request(uint32_t now) const {return first || txLeft(now);}
  const char* phase() const {
    if (!initialized) return "paused";
    switch (mode) {
      case Waiting: return "waiting";
      case Single: return "single";
      case Multi: return "multi";
      case Countdown: return "countdown";
      default: return elapsed && seen ? "expired" : "idle";
    }
  }
  // RX1 or PC1 can open a session. Once a qualified
  // source leads, other contacts can carry the session until the last drops.
  void tick(uint32_t now, const Locks& locks, bool rxStarted) {
    const uint8_t lead=locks.first();
    initialized=true;
    const bool continuing=(locks.mask & previousMask)!=0;
    if (!lead || (!continuing && (!rxStarted || (lead!=rx1 && lead!=1)))) {
      if (first) lostAt=now;
      if (seen && now-lostAt>=timeoutMs) elapsed=true;
      first=previousCount=previousMask=0;
      mode=lead ? Waiting : Idle;
      target={mp1,0,0,false};
      return;
    }
    first=lead;
    seen=true; elapsed=false;
    if (locks.count>1) {
      // RX1 has priority on KEY 1. PC1 fills KEY 3 only when RX1 is absent.
      // With both present the Pi is pinned to Preview, even with later joiners.
      mode=Multi;
      const bool rx=locks.has(rx1), pi=locks.has(1);
      target={7,uint16_t(rx && pi ? 1 : locks.last()),uint8_t(rx ? 1 : pi ? 4 : 0),false};
    } else {
      if (lead==rx1 && previousCount>1) {
        mode=Countdown;
        returnAt=now;
      }
      if (lead==rx1 && mode==Countdown && returnLeft(now)) {
        // KEY 1 remains RX1. KEY 4 covers the missing second position.
        target={7,rx1,9,false};
      } else {
        mode=Single;
        target={lead,0,0,true};
      }
    }
    previousCount=locks.count;
    previousMask=locks.mask;
  }
};

// Serialize outputs, waiting for an independent tally and an empty reliable
// command queue. Recompute the next action from the latest contacts every pass.
struct DeskDrive {
  enum Action { Wait, Done, Dsk, Keys, Pvw, Pgm, Failed, External };
  Picture sent{};
  uint32_t at=0, generation=0;
  uint16_t expected=0;
  bool waiting=false, running=false, hasRoute=false;
  // Initial assertion requires a confirmed receiver route. Once keyed, a
  // handover or a pending change may not interrupt the no-lock lease.
  void confirmed(const ReceiverDesk& desk) {
    if (desk.first) hasRoute=true;
  }
  bool permit(const ReceiverDesk& desk, uint32_t now) const {
    return hasRoute && desk.request(now);
  }
  Action pending=Wait;
  bool matches(const Picture& v) const {
    switch (pending) {
      case Pgm: return v.pgm==sent.pgm;
      case Pvw: return v.pvw==sent.pvw;
      case Keys: return v.keys==sent.keys;
      case Dsk: return v.dsk==sent.dsk;
      default: return true;
    }
  }
  Action next(uint32_t now, uint32_t gen, bool ready, bool externalPause,
              const Picture& v, const Picture& t) {
    if (!running) {generation=gen; expected=v.pgm; running=true;}
    if (generation!=gen || (waiting && now-at>=1500)) return Failed;
    if (!ready || !matches(v)) {
      if (!waiting) {waiting=true; at=now;}
      return Wait;
    }
    if (pending==Pgm) expected=sent.pgm;
    if (externalPause && v.pgm!=expected) return External;
    expected=v.pgm;
    waiting=false; pending=Wait; sent=t;
    if (v.dsk && !t.dsk) pending=Dsk;
    else if (v.keys && !t.keys) pending=Keys;
    else if (t.pvw && v.pvw!=t.pvw) pending=Pvw;
    else if (t.pgm && v.pgm!=t.pgm) pending=Pgm;
    else if (v.keys!=t.keys) pending=Keys;
    // Never enable the ID over the outgoing Multi View or MP1 picture.
    else if (!v.dsk && t.dsk) pending=Dsk;
    else return Done;
    waiting=true; at=now;
    return pending;
  }
};
}  // namespace datv
