#include <ProgramCoordinator.h>
#include <W6cxLayout.h>
#include <TxGuard.h>
#include <cassert>
#include <cstdio>
#include <cstring>

using namespace datv;
using A = ProgramAction;

static void firstLockOrder() {
  ArbitrationConfig config;
  config.policy = MultiPolicy::W6cx;
  config.acquireMs = 1000;
  config.releaseMs = 2000;
  config.fallbackSource = 1;
  for (unsigned i = 0; i < kInputCount; ++i) {
    config.inputs[i].source = i + 2;
    config.inputs[i].priority = i + 1;
  }
  config.inputs[3].enabled = false;
  Arbitration a(config);
  const uint32_t start = UINT32_MAX - 1600;
  auto sample = [&](uint32_t t, unsigned mask, uint16_t source, unsigned count) {
    std::array<bool, kInputCount> high{};
    for (unsigned i = 0; i < kInputCount; ++i) high[i] = mask & (1u << i);
    a.sample(high, start + t);
    assert(a.selection().source == source && a.selection().eligibleCount == count);
    assert(a.selection().remainingMs == 0);
    if (count > 1 && a.automatic()) assert(!std::strcmp(a.selection().reason, "first_lock"));
  };
  // RX6 beats lower channel numbers even if several qualify in one poll.
  // RX1's failed acquisition costs its place. RX4 is disabled.
  sample(0, 0b101001, kNoSource, 0);
  sample(150, 0b101100, kNoSource, 0);
  sample(250, 0b101101, kNoSource, 0);
  sample(1300, 0b101101, kNoSource, 3);
  a.setAutomatic(true, start + 1300);
  assert(a.selection().source == 7);
  sample(1400, 0b001101, 7, 3);
  sample(3399, 0b101101, 7, 3);  // short dropout across rollover
  sample(400000, 0b001101, 7, 3); // never rotate
  sample(401999, 0b001101, 7, 3);
  sample(402000, 0b001101, 4, 2); // RX3 arrived ahead of RX1
  sample(402001, 0b100101, 4, 2);
  sample(403001, 0b100101, 4, 3); // RX6 returns at the back
  a.setAutomatic(false, start + 403002);
  sample(403100, 0b100001, kNoSource, 3);
  sample(405100, 0b100001, kNoSource, 2);
  a.setAutomatic(true, start + 405100);
  sample(405101, 0b100001, 2, 2);
  sample(405102, 0b000001, 2, 2);
  sample(407102, 0b000001, 2, 1); // waiting receiver disappeared
  sample(407103, 0, 2, 1);
  sample(409103, 0, 1, 0);

  // All six contacts may arrive together. Break ties in IN1–IN6 order.
  config.inputs[3].enabled = true;
  config.inputs[0].priority = 6;
  config.inputs[5].priority = 1;
  config.acquireMs = config.releaseMs = 0;
  sample(410000, 32, 1, 0);
  sample(411000, 32, 7, 1);
  a.configure(config, start + 412000);
  a.setAutomatic(true, start + 412000);
  for (unsigned i = 0; i < kInputCount; ++i)
    sample(412000 + i, 63u << i, 2 + i, kInputCount - i);
  sample(413000, 1, 2, 1); // simultaneous loss and acquisition
}

static void directSerialId() {
  for (int scenario = 0; scenario != 4; ++scenario) {
    ProgramCoordinator c;
    ProgramFeedback f;
    f.keyIdleId = f.valid = f.synchronized = f.keyValid = true;
    f.generation = 1;
    f.program = 1;
    auto step = [&](uint32_t t, bool lock) {
      const auto now = UINT32_MAX - 81000 + t;
      Selection selection{};
      selection.source = lock ? 4 : 1;
      selection.eligibleCount = lock;
      c.observe(f, true, true);
      auto d = c.route(f, selection, MultiPolicy::W6cx, now);
      if (d.action == A::Request) c.recordAttempt(d.source, true, now);
      assert(d.action != A::PlayClip && d.action != A::CueClip);
      return d;
    };
    assert(step(0, true).action == A::FadeId);
    f.keyOn = true;
    assert(step(100, true).source == 4);
    f.program = 4;
    assert(step(200, true).action == A::None);
    assert(step(5200, true).action == A::FadeId);
    f.keyOn = false;
    step(5300, true);
    step(6000, false);
    assert(step(16000, false).source == 1);
    f.program = 1;
    assert(step(75999, false).action == A::None && c.requestPtt());
    if (scenario == 3) {
      f.keyOn = true; // never toggle an operator's ID off
      assert(step(76000,false).action == A::PauseUnconfirmed);
      continue;
    }
    assert(step(76000, false).action == A::FadeId);
    f.keyMoving = true;
    assert(step(76100, scenario == 2).action == A::None);
    f.keyOn = true;
    f.keyMoving = false;
    if (scenario == 0) {
      assert(step(76400, false).action == A::None);
      assert(step(255999, false).action == A::None && c.requestPtt());
      assert(step(256000, false).action == A::FadeId && !c.requestPtt());
      f.keyOn = false;
      assert(step(256100, false).action == A::None && !c.requestPtt());
    } else {
      if (scenario == 1) step(76400, false);
      assert(step(76900, true).source == 4 && c.requestPtt());
      f.program = 4;
      step(77000, true);
      assert(step(81999, true).action == A::None);
      assert(step(82000, true).action == A::FadeId);
    }
  }
}

static void port7Layout() {
  ArbitrationConfig cfg;
  cfg.policy = MultiPolicy::W6cx;
  cfg.acquireMs = cfg.releaseMs = 0;
  for (unsigned i = 0; i < kInputCount; ++i) {
    cfg.inputs[i].enabled = i < 4;
    cfg.inputs[i].source = i < 4 ? i + 3 : i + 4;
  }
  assert(validStationMap(cfg));
  for (unsigned i = 0; i < kInputCount; ++i) {
    auto bad = cfg;
    bad.inputs[i].enabled = true;
    bad.inputs[i].source = 7;
    assert(!validStationMap(bad));
  }
  for (unsigned mask = 0; mask < 64; ++mask) {
    Arbitration a(cfg);
    a.setAutomatic(true, 0);
    std::array<bool, kInputCount> inputs{};
    for (unsigned i = 0; i < kInputCount; ++i) inputs[i] = mask & (1u << i);
    a.sample(inputs, 1);
    assert(a.selection().source == ((mask & 1) ? 3 : (mask & 2) ? 4 :
                                    (mask & 4) ? 5 : (mask & 8) ? 6 : 0));
  }
  Arbitration a(cfg);
  a.setAutomatic(true, 0);
  a.sample({true,false,false,false,true,true}, 1);
  a.sample({true,true,false,false,true,true}, 2);
  assert(a.selection().source == 3);
  a.sample({false,true,false,false,true,true}, 3);
  assert(a.selection().source == 4);
  a.sample({true,true,false,false,true,true}, 4);
  assert(a.selection().source == 4);
  cfg.fallbackSource = 7; assert(!validStationMap(cfg));
  cfg.fallbackSource = 0; cfg.conflictSource = 7; assert(!validStationMap(cfg));
  cfg.conflictSource = 0; cfg.policy = MultiPolicy::Priority; assert(!validStationMap(cfg));
  std::puts("PASS: SDI 7 reserved, 64 contact masks, first-lock handoff and recovery");
}

int main() {
  port7Layout();
  directSerialId();
  firstLockOrder();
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
  assert(step(1000, 3).source == 2); // RX2 joined during the opening ID
  f.program = 2;
  assert(step(1500, 3).action == A::None);
  assert(step(2000, 2).source == 3 && c.requestPtt());
  assert(c.idleRemaining(origin + 2000) == 0);
  f.program = 3;
  assert(step(6499, 2).action == A::None);
  assert(step(6500, 2).action == A::FadeId);
  f.keyMoving = true;
  assert(step(6625, 3).action == A::None); // RX1 cannot preempt RX2
  assert(step(6700, 1).source == 2); // handoff while DSK 1 fades out
  f.program = 2;
  f.keyMoving = f.keyOn = false;
  assert(step(6800, 3).action == A::None);
  assert(step(7300, 1).action == A::None);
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
  std::puts("PASS: W6CX first lock, FIFO handoff, loss holds, MP2, idle cutoff and heartbeat");
}
