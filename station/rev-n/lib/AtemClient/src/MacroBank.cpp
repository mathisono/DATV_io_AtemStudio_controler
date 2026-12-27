#include "MacroBank.h"
namespace atem {
bool Overlay::snapshot(uint8_t mask, uint8_t& on) const {
  on=0;
  for (unsigned i=0; i<4; ++i) {
    if (!(mask & (1u << i))) continue;
    const int value=keys_.air(i+1);
    if (value!=0 && value!=1) return false;
    on |= uint8_t(value << i);
  }
  return true;
}

bool Overlay::start(const Pad& pad, unsigned button, uint32_t now) {
  uint8_t was=0;
  if (busy() || !button || button>8 || !pad.valid() || !pad.keys() || pad.slot ||
      !keys_.ready(now) || !snapshot(pad.keys(),was)) return false;
  wanted_=pad.show | pad.pulse;
  touched_=pad.keys();
  const uint8_t change=(was ^ wanted_) & touched_;
  if (!change) { detail_="Already in requested state"; return true; }
  if (!keys_.overlay(change, wanted_ & change, now)) return false;
  owned_=pad.pulse & change;
  hold_=1000u*pad.seconds;
  stopping_=false;
  active_=button;
  if (++token_==0) ++token_;
  generation_=keys_.generation();
  phase_=Taking;
  since_=now;
  detail_="Checking key tally";
  return true;
}

bool Overlay::stop(uint32_t token) {
  if (!busy() || token!=token_ || !owned_) return false;
  stopping_=true;
  return true;
}

void Overlay::tick(uint32_t now, bool canEdit, bool nativeActive) {
  if (!busy()) return;
  if (!keys_.live(now) || generation_!=keys_.generation() || nativeActive)
    return finish("Interrupted. Verify key tally");
  uint8_t on=0;
  if (!snapshot(touched_,on)) return finish("Missing tally. Check keys");
  if (phase_==Taking || phase_==Removing) {
    if (on!=wanted_ || !keys_.idleWire()) {
      if (now-since_>=1500) finish("Unconfirmed. Check key tally");
      return;
    }
    if (phase_==Removing || !owned_) return finish(stopping_ ? "Timed keys stopped" : "Confirmed");
    phase_=Hold;
    since_=now;
    detail_="Holding overlay";
  }
  // Relinquish a key as soon as another operator takes it off.
  owned_ &= on;
  if (!owned_) return finish("Timed keys already off");
  const uint32_t elapsed=now-since_;
  if (!stopping_ && elapsed<hold_) return;
  if (!canEdit || !keys_.ready(now)) {
    if (elapsed>=hold_+1500u) finish("Removal blocked. Check keys");
    return;
  }
  if (!keys_.overlay(owned_,0,now)) return finish("Removal failed. Check keys");
  touched_=owned_;
  wanted_=0;
  phase_=Removing;
  since_=now;
  detail_="Verifying off air";
}
}  // namespace atem
