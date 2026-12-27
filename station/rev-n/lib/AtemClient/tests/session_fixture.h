#pragma once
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
