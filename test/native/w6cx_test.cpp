#include <ProgramCoordinator.h>
#include <TxGuard.h>
#include <cassert>
#include <cstdio>

using namespace datv;
using A = ProgramAction;

int main() {
  ArbitrationConfig config;
  config.policy = MultiPolicy::W6cx;
  config.acquireMs = config.releaseMs = 0;
  config.fallbackSource = 1;
  for (unsigned i = 0; i < kInputCount; ++i) config.inputs[i].source = i + 2;
  Arbitration inputs(config);
  inputs.setAutomatic(true, 0);
  ProgramCoordinator c;
  ProgramFeedback f;
  f.program = 1;
  f.keyValid = f.clipReady = f.synchronized = f.valid = true;
  f.generation = 1;
  uint32_t origin = UINT32_MAX - 45000;
  auto step = [&](uint32_t t, int mask) {
    const uint32_t now = origin + t;
    inputs.sample({bool(mask & 1), bool(mask & 2)}, now);
    c.observe(f, true, true);
    auto d = c.route(f, inputs.selection(), config.policy, now);
    if (d.action == A::Request) c.recordAttempt(d.source, true, now);
    return d;
  };
  assert(step(0, 0).action == A::None && !c.requestPtt());
  assert(step(1, 1).action == A::FadeId && c.requestPtt());
  f.keyMoving = true;
  assert(step(500, 3).action == A::None);
  f.keyMoving = false;
  f.keyOn = true;
  assert(step(1000, 3).source == 10); // no obsolete receiver take
  f.program = 10;
  assert(step(1500, 3).action == A::None);
  assert(step(2000, 2).source == 3);
  f.program = 3;
  assert(step(6499, 2).action == A::None);
  assert(step(6500, 2).action == A::FadeId);
  f.keyMoving = true;
  assert(step(6625, 3).source == 10);
  f.program = 10;
  f.keyMoving = f.keyOn = false;
  assert(step(6800, 3).action == A::None);
  assert(step(7300, 1).source == 2);
  f.program = 2;
  assert(step(7400, 0).action == A::None);
  assert(step(17399, 1).action == A::None); // no second ID during grace
  assert(c.idleRemaining(origin + 17399) == 0 && c.requestPtt());
  assert(step(18000, 0).action == A::None);
  assert(step(27999, 0).action == A::None);
  assert(step(28000, 0).source == 1);
  f.program = 1;
  assert(step(87999, 0).action == A::None);
  assert(step(88000, 0).action == A::CueClip);
  assert(step(88001, 0).action == A::None);
  f.cued = true;
  assert(step(88010, 0).action == A::PlayClip);
  assert(step(88020, 0).action == A::None); // no PrgI until RCPS
  f.playing = true;
  assert(step(88100, 0).source == kStationPlayer);
  f.program = kStationPlayer;
  assert(step(267999, 0).action == A::None && c.requestPtt());
  assert(c.idleRemaining(origin + 267999) == 1);
  assert(step(268000, 0).source == 1 && !c.requestPtt());
  f.program = 1;
  assert(step(268100, 0).action == A::CueClip);
  assert(step(269000, 2).action == A::FadeId);
  assert(step(284000, 2).action == A::PauseUnconfirmed); // no repeat toggle
  c.reset();
  f.keyOn = true;
  assert(step(285000, 1).source == 2); // preserve operator's DSK 1
  f.program = 2;
  assert(step(295000, 1).action == A::None);
  f.synchronized = false;
  assert(step(295001, 1).action == A::PauseUnconfirmed);

  TxGuard guard;
  assert(!TxGuard::staleInputs(48, UINT32_MAX - 50));
  assert(TxGuard::staleInputs(49, UINT32_MAX - 50));
  guard.renew(0, true, 0);
  assert(!guard.requested);
  guard.arm(UINT32_MAX - 50);
  guard.renew(UINT32_MAX - 30, true, 0);
  guard.check(468);
  assert(guard.requested);
  guard.renew(469, true, 0);
  assert(guard.fault && !guard.armed && !guard.requested);
  guard.stop();
  assert(guard.fault);
  guard.arm(1000);
  assert(!guard.fault);
  guard.renew(1010, true, 0);
  guard.renew(1100, true, 150);
  guard.check(1249);
  assert(guard.requested);
  guard.check(1250);
  assert(!guard.requested && !guard.armed && !guard.fault);
  // Renew the real 4:10 duration across millis() wrap. A qualified return
  // just before expiry cancels the countdown, but cannot revive an expired arm.
  for (bool returns : {false, true}) {
    const uint32_t start = UINT32_MAX - 100000;
    guard.arm(start);
    for (uint32_t elapsed = 0; elapsed < 250000; elapsed += 10) {
      guard.renew(start + elapsed, true, 250000 - elapsed);
      assert(guard.requested && guard.armed);
    }
    if (returns) guard.renew(start + 249999, true, 0);
    guard.renew(start + 250000, true, 0);
    assert(guard.armed == returns && guard.requested == returns && !guard.fault);
    guard.stop();
  }
  std::puts("PASS: W6CX first take, multiview, loss holds, MP2, idle cutoff and heartbeat");
}
