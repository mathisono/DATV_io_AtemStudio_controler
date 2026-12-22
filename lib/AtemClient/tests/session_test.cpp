#include <AtemProtocol.h>

#include <assert.h>
#include <stdio.h>
#include <string.h>

#include <vector>

using Bytes = std::vector<uint8_t>;

struct Wire {
  std::vector<Bytes> sent;
  bool failSend = false;
  static bool send(void* context, const uint8_t* data, size_t length) {
    auto& self = *static_cast<Wire*>(context);
    if (self.failSend) return false;
    self.sent.emplace_back(data, data + length);
    return true;
  }
};

Bytes packet(uint8_t flags, uint16_t session, uint16_t sequence,
             const Bytes& payload = {}, uint16_t ack = 0, uint16_t resend = 0) {
  Bytes result(atem::kHeaderSize + payload.size(), 0);
  atem::Header h;
  h.flags = flags;
  h.length = static_cast<uint16_t>(result.size());
  h.session = session;
  h.sequence = sequence;
  h.ack = ack;
  h.retransmit = resend;
  atem::encodeHeader(result.data(), h);
  if (!payload.empty()) memcpy(result.data() + atem::kHeaderSize, payload.data(), payload.size());
  return result;
}

Bytes block(const char name[4], const Bytes& body = {}) {
  Bytes result(8 + body.size(), 0);
  atem::write16(result.data(), static_cast<uint16_t>(result.size()));
  memcpy(result.data() + 4, name, 4);
  if (!body.empty()) memcpy(result.data() + 8, body.data(), body.size());
  return result;
}

void append(Bytes& destination, const Bytes& item) {
  destination.insert(destination.end(), item.begin(), item.end());
}

void receive(atem::Session& session, const Bytes& bytes, uint32_t now) {
  session.receive(bytes.data(), bytes.size(), now);
}

void hello(atem::Session& session, uint32_t now = 0, uint16_t baseSequence = 0) {
  session.start(now, 0x53ab);
  receive(session, packet(atem::NewSession, 0x53ab, baseSequence, {2, 0, 0, 0, 0, 0, 0, 0}), now + 1);
  assert(!session.connected());
}

void initialize(atem::Session& session, uint32_t now = 0, uint16_t baseSequence = 0) {
  hello(session, now, baseSequence);
  Bytes payload = block("PrgI", {0, 0, 0, 1});
  append(payload, block("PrvI", {0, 0, 0, 2}));
  append(payload, block("InCm"));
  receive(session, packet(atem::AckRequest, 0x8001, atem::nextSequence(baseSequence), payload), now + 2);
  assert(session.connected());
  assert(session.state().program == 1 && session.state().preview == 2);
  assert(session.sessionId() == 0x8001);
}

void testHandshakeAndStateGate() {
  Wire wire;
  atem::Session session(&Wire::send, &wire);
  assert(!session.cut(0));
  hello(session);
  const Bytes expectedHello = {0x10, 0x14, 0x53, 0xab, 0, 0, 0, 0, 0, 0x3a, 0, 0, 1, 0, 0, 0, 0, 0, 0, 0};
  assert(wire.sent[0] == expectedHello);
  assert(wire.sent[1][0] == 0x80 && wire.sent[1][9] == 3);
  assert(!session.setProgram(6, 2));
  receive(session, packet(atem::AckRequest, 0x8001, 1, block("InCm")), 3);
  assert(!session.connected());
  receive(session, packet(atem::AckRequest, 0x8001, 2, block("PrgI", {0, 0, 0, 3})), 4);
  assert(!session.connected());
  receive(session, packet(atem::AckRequest, 0x8001, 3, block("PrvI", {0, 0, 0, 5})), 5);
  assert(session.connected());
  assert(session.state().program == 3 && session.state().preview == 5);
  assert(session.state().connectionGeneration == 1);

  // A new session invalidates old feedback and never inherits ready state.
  hello(session, 10);
  assert(!session.state().programValid && !session.state().previewValid);
  Bytes payload = block("PrgI", {0, 0, 0, 4});
  append(payload, block("PrvI", {0, 0, 0, 6}));
  receive(session, packet(atem::AckRequest, 0x8002, 1, payload), 12);
  assert(!session.connected());
  receive(session, packet(atem::AckRequest, 0x8002, 2), 13);
  assert(session.connected());  // Older empty-packet initialization marker.
  assert(session.state().connectionGeneration == 2);
}

void testCommandWireFormatAndFeedback() {
  Wire wire;
  atem::Session session(&Wire::send, &wire);
  initialize(session);
  wire.sent.clear();
  assert(session.setProgram(6, 10));
  assert(session.setPreview(1000, 11));
  assert(session.cut(12));
  assert(session.autoTransition(13));
  assert(session.fadeToBlack(14));
  const char* names[] = {"CPgI", "CPvI", "DCut", "DAut", "FtbA"};
  for (size_t i = 0; i < 5; ++i) {
    const auto& p = wire.sent[i];
    assert(p.size() == 24 && p[0] == 0x08 && p[1] == 0x18);
    assert(atem::read16(p.data() + 2) == 0x8001);
    assert(atem::read16(p.data() + 10) == i + 1);
    assert(atem::read16(p.data() + 12) == 12);
    assert(memcmp(p.data() + 16, names[i], 4) == 0);
    assert(p[20] == 0 && p[21] == 0);
  }
  assert(atem::read16(wire.sent[0].data() + 22) == 6);
  assert(atem::read16(wire.sent[1].data() + 22) == 1000);
  assert(session.state().program == 1);  // No optimistic mutation.
  receive(session, packet(atem::AckReply, 0x8001, 0, {}, 5), 20);
  assert(session.pendingCommands() == 0 && session.stats().acknowledgedCommands == 5);
  assert(session.state().program == 1);  // ACK is transport delivery, not tally.
  Bytes payload = block("PrgI", {0, 0, 0, 6});
  append(payload, block("FtbS", {0, 1, 0, 0}));
  append(payload, block("TrPs", {0, 1, 20, 0, 0, 100}));
  append(payload, block("_ver", {0, 2, 0, 28}));
  append(payload, block("_pin", {'A', 'T', 'E', 'M', 0}));
  receive(session, packet(atem::AckRequest, 0x8001, 2, payload), 21);
  assert(session.state().program == 6);
  assert(session.state().fadeToBlackValid && session.state().fadeToBlack);
  assert(session.state().transitionValid && session.state().inTransition);
  assert(session.state().version == 0x0002001c);
  assert(strcmp(session.state().product, "ATEM") == 0);
}

void testOperatorMixAndKeys() {
  Wire wire;
  atem::Session session(&Wire::send, &wire);
  initialize(session);
  assert(!session.mixTo(7, 30, 3));  // Do not assume TIE is off.
  assert(!session.setDsk(1, true, 3));
  Bytes state = block("TrPs", {0, 0, 0, 0, 0, 0});
  append(state, block("DskP", {0, 0, 25, 0}));
  append(state, block("DskP", {1, 1, 25, 0}));
  append(state, block("DskS", {0, 1, 0, 0, 0, 0, 0, 0}));
  append(state, block("DskS", {1, 0, 0, 0, 0, 0, 0, 0}));
  receive(session, packet(atem::AckRequest, 0x8001, 2, state), 4);
  assert(!session.mixTo(7, 30, 5));
  assert(!session.autoDsk(1, 5));  // No protocol version yet.
  state = block("DskP", {1, 0, 25, 0});
  append(state, block("_ver", {0, 2, 0, 28}));
  receive(session, packet(atem::AckRequest, 0x8001, 3, state), 6);
  assert(session.mixTo(7, 30, 7));
  Bytes mix = block("CPvI", {0, 0, 0, 7});
  append(mix, block("CTTp", {3, 0, 0, 1}));
  append(mix, block("CTMx", {0, 30, 0, 0}));
  append(mix, block("DAut", {0, 0, 0, 0}));
  assert(wire.sent.back() == packet(atem::AckRequest, 0x8001, 1, mix));
  assert(session.state().program == 1 && session.state().preview == 2);
  assert(!session.mixTo(6, 20, 8));  // An unresolved mix cannot stack another.
  session.tick(88);
  assert(wire.sent.back() == packet(atem::AckRequest | atem::IsRetransmit, 0x8001, 1, mix));
  receive(session, packet(atem::AckReply, 0x8001, 0, {}, 1), 89);
  assert(session.autoDsk(1, 90));
  assert(wire.sent.back() == packet(atem::AckRequest, 0x8001, 2, block("DDsA", {1, 0, 0, 0})));
  receive(session, packet(atem::AckReply, 0x8001, 0, {}, 2), 91);
  receive(session, packet(atem::AckRequest, 0x8001, 4, block("_ver", {0, 2, 0, 29})), 92);
  assert(session.autoDsk(1, 93));
  assert(wire.sent.back() == packet(atem::AckRequest, 0x8001, 3, block("DDsA", {0, 1, 0, 0})));
  receive(session, packet(atem::AckReply, 0x8001, 0, {}, 3), 94);
  assert(session.setDsk(0, false, 95));
  assert(wire.sent.back() == packet(atem::AckRequest, 0x8001, 4, block("CDsL", {0, 0, 0, 0})));
  assert(session.state().dsk[0].onAir);
  assert(!session.setDsk(2, true, 95));
  state = block("DskS", {0, 0, 0, 0, 0, 0, 0, 0});
  append(state, block("DskS", {1, 1, 1, 1, 1, 3, 0, 0}));
  receive(session, packet(atem::AckRequest, 0x8001, 5, state), 96);
  assert(!session.state().dsk[0].onAir && session.state().dsk[1].transitioning);
  assert(!session.setDsk(1, true, 97));
  assert(!atem::validateCommandBlocks(block("DskS", {0, 1}).data(), 10));
  session.stop();
  assert(!session.state().dsk[0].valid && !session.state().dsk[1].tieValid);
}

void testProductionDatagram() {
  using atem::Result;
  Wire wire;
  atem::Session session(&Wire::send, &wire);
  initialize(session);
  assert(session.adjust("uskX", 4, -500, 3) == Result::Unavailable);
  Bytes dve(60);
  dve[1] = 3;  // M/E 1, key 4
  receive(session, packet(atem::AckRequest, 0x8001, 2, block("KeDV", dve)), 4);
  assert(session.adjust("uskX", 1, -500, 5) == Result::Unavailable);
  assert(session.adjust("uskX", 4, -500, 6) == Result::Accepted);
  Bytes body(64);
  body[3] = 4;
  body[5] = 3;
  body[16] = body[17] = 0xff;
  body[18] = 0xfe;
  body[19] = 0x0c;
  auto expected = packet(atem::AckRequest, 0x8001, 1, block("CKDV", body));
  assert(wire.sent.back() == expected);
  assert(session.adjust("uskY", 4, 1000, 7) == Result::Unavailable);
  session.tick(86);
  expected[0] |= atem::IsRetransmit << 3;
  assert(wire.sent.back() == expected);
  receive(session, packet(atem::AckReply, 0x8001, 0, {}, 1), 87);
  session.tick(5000);
  initialize(session, 5010);
  assert(session.adjust("uskX", 4, 100, 5015) == Result::Unavailable);
}

void testProductionBindings() {
  using atem::Result;
  atem::Production state;
  atem::Command out{};
  uint32_t version = 0x00020010;
  auto feedback = [&](const char* id, const Bytes& bytes) {
    state.receive(reinterpret_cast<const uint8_t*>(id), bytes.data(), bytes.size(), version);
  };
  auto set = [&](const char* name, int target, int value) {
    return state.encode(name, target, value, version, out);
  };
  auto check = [&](const char* id, const Bytes& bytes) {
    assert(!memcmp(out.name, id, 4) && out.size == bytes.size());
    assert(!memcmp(out.data, bytes.data(), bytes.size()));
  };
  feedback("MvPr", {0,1,1,0});
  assert(set("swap", 1, 1) == Result::Accepted);
  check("CMvP", {4,0,0,0,1,0,0,0});
  version = 0x0002001c;
  feedback("MvPr", {0,12,0,0});
  assert(set("layout", 1, 2) == Result::Accepted);
  check("CMvP", {1,0,10,0});
  feedback("MvIn", {0,9,0,1,0,0,0,0});
  assert(set("window", 8, 10011) == Result::Accepted);
  check("CMvI", {0,9,0x27,0x1b});
  assert(set("window", 9, 2) == Result::Invalid);
  assert(set("window", 8, 11) == Result::Invalid);

  feedback("TrSS", {0,0,1,0,1,0,0,0});
  assert(set("layers", 1, 0) == Result::Invalid);
  assert(set("style", 1, 2) == Result::Accepted);
  check("CTTp", {1,0,2,0});
  feedback("TWpP", Bytes(4));
  assert(set("wipeRate", 1, 24) == Result::Unavailable);
  feedback("TWpP", Bytes(20));
  assert(set("wipeReverse", 1, 1) == Result::Accepted);
  Bytes wipe(20);
  wipe[0] = wipe[18] = 1;
  check("CTWp", wipe);
  Bytes effect(20);
  effect[15] = 1;  // Reverse, not the adjacent Invert Key flag
  feedback("TDvP", effect);
  int32_t reverse = -1;
  state.visit([](void* ctx, const char* name, const int32_t* values, size_t) {
    if (!strcmp(name, "dveReverse")) *static_cast<int32_t*>(ctx) = values[0];
  }, &reverse);
  assert(reverse == 1);

  Bytes dsk(20);
  dsk[0] = 1;
  feedback("DskP", dsk);
  assert(set("dskLeft", 2, -16001) == Result::Invalid);
  assert(set("dskLeft", 2, -1000) == Result::Accepted);
  check("CDsM", {8,1,0,0,0,0,0,0,0xfc,0x18,0,0});
  Bytes audio(16);
  audio[0] = 3;
  audio[1] = 233;
  feedback("AMIP", audio);
  assert(set("audioMix", 11, 2) == Result::Invalid);
  assert(set("audioGain", 11, 32768) == Result::Accepted);
  check("CAMI", {2,0,3,233,0,0,128,0,0,0,0,0});
}

void testPlayerAndMacroInterlocks() {
  using atem::Result;
  atem::Production state;
  atem::Command out{};
  auto feedback = [&](const char* id, const Bytes& bytes) {
    state.receive(reinterpret_cast<const uint8_t*>(id), bytes.data(), bytes.size(), 0);
  };
  auto set = [&](const char* name, int value) { return state.encode(name, 1, value, 0, out); };
  feedback("_mpl", {20,2,0,0});
  feedback("MPCE", {0,1,0,0});
  feedback("RCPS", Bytes(8));
  assert(set("playing", 1) == Result::Unavailable);
  assert(set("media", 21) == Result::Unavailable);
  assert(set("media", 102) == Result::Accepted);
  assert(!memcmp(out.name, "MPSS", 4) && out.size == 8 && out.data[0] == 5 &&
         out.data[2] == 2 && out.data[4] == 1);
  assert(set("playing", 1) == Result::Unavailable); // wait for real clip selection
  feedback("MPCE", {0,2,1,0});
  assert(set("playing", 1) == Result::Accepted);
  feedback("_MAC", {4,0,0,0});
  feedback("MRPr", {0,0,0,0});
  feedback("MRcS", {0,0,0,0});
  feedback("MPrp", Bytes(8));
  feedback("MPrp", {0,1,1,0,0,0,0,0});
  feedback("MPrp", {0,2,1,1,0,0,0,0});
  assert(set("macro", 1) == Result::Unavailable);
  assert(set("macro", 3) == Result::Unavailable);
  assert(set("macroRecord", 2) == Result::Unavailable);
  assert(set("macroRecord", 4) == Result::Unavailable);
  assert(set("macroRecord", 1) == Result::Accepted);
  assert(!memcmp(out.name, "MSRc", 4) && out.size == 12 && !memcmp(out.data + 6, "W6CX", 4));
  assert(set("macro", 2) == Result::Accepted);
  assert(!memcmp(out.name, "MAct", 4) && out.data[1] == 1 && out.data[2] == 0);
  feedback("MRPr", {1,0,0,1});
  assert(set("macroRecord", 1) == Result::Unavailable);
  assert(set("macro", -1) == Result::Unavailable);
  feedback("MRPr", {3,0,0,1});
  assert(set("macro", -1) == Result::Accepted);
  assert(out.data[0] == 255 && out.data[1] == 255 && out.data[2] == 4);
}

void testLossRetryAndNoStaleReplay() {
  Wire wire;
  atem::Session session(&Wire::send, &wire);
  initialize(session);
  wire.sent.clear();
  assert(session.fadeToBlack(20));
  const Bytes original = wire.sent.back();
  session.tick(100);
  assert(wire.sent.size() == 2);
  Bytes retransmitted = wire.sent.back();
  assert((retransmitted[0] >> 3) == (atem::AckRequest | atem::IsRetransmit));
  retransmitted[0] &= static_cast<uint8_t>(~(atem::IsRetransmit << 3));
  assert(retransmitted == original);  // Same payload AND sequence for a toggle.
  receive(session, packet(atem::AckReply, 0x8001, 0, {}, 2), 101);
  assert(session.pendingCommands() == 1);  // A future ACK must be ignored.
  receive(session, packet(atem::AckReply, 0x8001, 0, {}, 1), 102);
  assert(session.pendingCommands() == 0);
  assert(session.cut(110));
  session.tick(1010);
  assert(!session.connected() && session.pendingCommands() == 0);
  assert(session.lastError() == atem::Error::CommandTimeout);
  assert(session.stats().droppedCommands == 1);
  assert(!session.cut(1011));
  assert(!session.readyToRestart(2509) && session.readyToRestart(2510));
  wire.sent.clear();
  initialize(session, 2510);
  // Only hello/ACKs were emitted during reconnection. No stale CUT or FTB.
  for (const auto& p : wire.sent) assert(p.size() != 24);
  assert(session.cut(2520));
  assert(atem::read16(wire.sent.back().data() + 10) == 1);
}

void testReorderDuplicatesAndGap() {
  Wire wire;
  atem::Session session(&Wire::send, &wire);
  initialize(session);
  receive(session, packet(atem::AckRequest, 0x8001, 3, block("PrgI", {0, 0, 0, 5})), 10);
  assert(session.state().program == 1);
  assert(!session.connected());
  assert(!session.setProgram(2, 11));  // No commands while feedback has a gap.
  assert(atem::read16(wire.sent.back().data() + 4) == 1);  // Never ACK 3 yet.
  receive(session, packet(atem::AckRequest, 0x8001, 2, block("PrgI", {0, 0, 0, 4})), 12);
  assert(session.connected() && session.state().program == 5);
  assert(atem::read16(wire.sent.back().data() + 4) == 3);
  receive(session, packet(atem::AckRequest | atem::IsRetransmit, 0x8001, 2,
                          block("PrgI", {0, 0, 0, 4})), 13);
  assert(session.state().program == 5);  // Never roll back on old feedback.

  // More out-of-order packets than the fixed window cannot exhaust memory or
  // incorrectly acknowledge a gap. Repeated traffic must not hide a stall.
  for (uint16_t n = 5; n <= 20; ++n) {
    receive(session, packet(atem::AckRequest, 0x8001, n), 20 + n);
  }
  assert(session.stats().outOfOrderDrops > 0);
  receive(session, packet(atem::AckRequest, 0x8001, 20), 3010);
  session.tick(3025);
  assert(session.lastError() == atem::Error::ReceiveGapTimeout);
}

void testSequenceWrapBothDirections() {
  Wire wire;
  atem::Session session(&Wire::send, &wire);
  initialize(session, 0, 32766);
  receive(session, packet(atem::AckRequest, 0x8001, 0, block("PrgI", {0, 0, 0, 3})), 3);
  assert(session.state().program == 3);
  receive(session, packet(atem::AckRequest, 0x8001, 32767, block("PrgI", {0, 0, 0, 2})), 4);
  assert(session.state().program == 3);
  assert(atem::coveredByAck(0, 32767) && !atem::coveredByAck(32767, 0));
  // Exercise an actual full command sequence rollover, including zero.
  for (uint32_t n = 1; n <= 32769; ++n) {
    wire.sent.clear();
    assert(session.setProgram(1, n + 10));
    const uint16_t sequence = static_cast<uint16_t>(n & 0x7fff);
    assert(atem::read16(wire.sent.back().data() + 10) == sequence);
    receive(session, packet(atem::AckReply, 0x8001, 0, {}, sequence), n + 10);
    assert(session.pendingCommands() == 0);
  }
}

void testClockWrapAndSessionIsolation() {
  Wire wire;
  atem::Session session(&Wire::send, &wire);
  const uint32_t start = UINT32_MAX - 100;
  initialize(session, start);
  assert(session.cut(start + 10));
  session.tick(20);  // 111 ms after command despite uint32_t wrap.
  assert(session.stats().retransmissions == 1);
  receive(session, packet(atem::AckReply, 0x8123, 0, {}, 1), 21);
  assert(session.pendingCommands() == 1 && session.stats().foreignPackets == 1);
  receive(session, packet(atem::AckReply, 0x8001, 0, {}, 1), 22);
  assert(session.pendingCommands() == 0);
  receive(session, packet(atem::AckRequest, 0x8123, 2, block("PrgI", {0, 0, 0, 6})), 5000);
  assert(session.state().program == 1);
  session.tick(5022);
  assert(session.lastError() == atem::Error::ReceiveTimeout);
}

void testRetransmitRequestsAndQueueBound() {
  Wire wire;
  atem::Session session(&Wire::send, &wire);
  initialize(session);
  for (size_t n = 0; n < atem::kMaxPendingCommands; ++n) assert(session.setProgram(1, 10));
  assert(!session.setProgram(2, 11));
  assert(session.pendingCommands() == atem::kMaxPendingCommands);
  wire.sent.clear();
  receive(session, packet(atem::RetransmitRequest, 0x8001, 0, {}, 0, 3), 20);
  assert(wire.sent.size() == atem::kMaxPendingCommands - 2);
  assert(atem::read16(wire.sent.front().data() + 10) == 3);
  receive(session, packet(atem::AckReply, 0x8001, 0, {}, 8), 21);
  assert(session.pendingCommands() == 0);
  receive(session, packet(atem::RetransmitRequest, 0x8001, 0, {}, 0, 3), 22);
  assert(session.lastError() == atem::Error::RetransmitUnavailable);
  assert(!session.connected());
}

void testMalformedPacketsAndAtomicParsing() {
  Wire wire;
  atem::Session session(&Wire::send, &wire);
  initialize(session);
  for (size_t size = 0; size < 12; ++size) receive(session, Bytes(size), 10);
  Bytes bad = packet(atem::AckRequest, 0x8001, 2, block("PrgI", {0, 0, 0, 6}));
  bad[1] = static_cast<uint8_t>(bad[1] + 1);
  receive(session, bad, 11);
  Bytes payload = block("PrgI", {0, 0, 0, 6});
  append(payload, {0, 0, 0, 0, 'B', 'A', 'D', '!'});  // Zero-sized next command.
  receive(session, packet(atem::AckRequest, 0x8001, 2, payload), 12);
  assert(session.state().program == 1);  // First block must not apply either.
  receive(session, packet(atem::AckRequest, 0x8001, 2, block("PrgI", {0})), 13);
  assert(session.state().program == 1);
  receive(session, packet(atem::AckRequest, 0x8001, 0x8000), 14);
  receive(session, packet(atem::AckReply, 0x8001, 0, {}, 0x8000), 15);
  assert(session.stats().malformedPackets == 17);
  receive(session, packet(atem::AckRequest, 0x8001, 2, block("PrgI", {0, 0, 0, 3})), 16);
  assert(session.state().program == 3);

  // Exercise all lengths and arbitrary binary data under ASan/UBSan. This is a
  // bounds test, not a claim to validate compatibility against real hardware.
  uint32_t random = 0x51a74913;
  for (size_t size = 0; size < 2200; ++size) {
    Bytes fuzz(size);
    for (auto& byte : fuzz) {
      random = random * 1664525u + 1013904223u;
      byte = static_cast<uint8_t>(random >> 24);
    }
    atem::Header h;
    atem::decodeHeader(fuzz.data(), fuzz.size(), h);
    atem::validateCommandBlocks(fuzz.data(), fuzz.size());
    receive(session, fuzz, 17);
  }
}

void testTimeoutAndSendFailure() {
  Wire wire;
  atem::Session session(&Wire::send, &wire);
  session.start(0, 0x53ab);
  session.tick(1000);
  assert(wire.sent.size() == 2);
  session.tick(5000);
  assert(session.lastError() == atem::Error::HandshakeTimeout);
  hello(session, 10000);
  receive(session, packet(atem::AckRequest, 0x8001, 1), 14000);
  receive(session, packet(atem::AckRequest, 0x8001, 2), 18000);
  session.tick(20000);
  assert(session.lastError() == atem::Error::InitialStateTimeout);
  initialize(session, 21000);
  wire.failSend = true;
  assert(!session.cut(21010));
  assert(!session.connected() && session.pendingCommands() == 0);
  assert(session.lastError() == atem::Error::SendFailed);
  wire.failSend = false;
  hello(session, 22000);
  receive(session, packet(atem::NewSession, 0x53ab, 0, {4, 0, 0, 0, 0, 0, 0, 0}), 22002);
  assert(session.lastError() == atem::Error::PeerRestart);
  session.start(24000, 0x53ab);
  receive(session, packet(atem::NewSession, 0x53ab, 0, {3, 0, 0, 0, 0, 0, 0, 0}), 24001);
  assert(session.lastError() == atem::Error::ConnectionRefused);
}

int main() {
  testHandshakeAndStateGate();
  testCommandWireFormatAndFeedback();
  testOperatorMixAndKeys();
  testProductionDatagram();
  testProductionBindings();
  testPlayerAndMacroInterlocks();
  testLossRetryAndNoStaleReplay();
  testReorderDuplicatesAndGap();
  testSequenceWrapBothDirections();
  testClockWrapAndSessionIsolation();
  testRetransmitRequestsAndQueueBound();
  testMalformedPacketsAndAtomicParsing();
  testTimeoutAndSendFailure();
  puts("ATEM protocol: 13 scenario groups passed (including 32,769 command/ACK cycles).");
}
