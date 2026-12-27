#pragma once

#include "Production.h"
#include <stddef.h>
#include <stdint.h>

// Feedback, not optimistic copies of commands sent by this controller.
struct DownstreamKeyState {
  bool valid = false;
  bool onAir = false;
  bool transitioning = false;
  bool tieValid = false;
  bool tied = false;
};

struct AtemState {
  bool programValid = false;
  bool previewValid = false;
  bool fadeToBlackValid = false;
  bool transitionValid = false;
  uint16_t program = 0;
  uint16_t preview = 0;
  bool fadeToBlack = false;
  bool fadeToBlackTransitioning = false;
  bool inTransition = false;
  bool previewTransition = false;
  int currentStyle = -1, currentLayers = -1;
  DownstreamKeyState dsk[2];
  bool mp1Selected = false;  // MPCE source type only, not proof of content
  bool idClipLoaded = false;  // MP2 reserved for W6CX idle ID
  bool idClipValid = false;
  bool idClipPlaying = false;
  bool idClipCued = false;
  uint32_t version = 0;
  char product[45] = {};
  uint32_t connectionGeneration = 0;
  uint32_t lastRxMs = 0;
};

struct AtemStats {
  uint32_t rxPackets = 0;
  uint32_t txPackets = 0;
  uint32_t malformedPackets = 0;
  uint32_t foreignPackets = 0;
  uint32_t retransmissions = 0;
  uint32_t connectionAttempts = 0;
  uint32_t disconnects = 0;
  uint32_t rejectedCommands = 0;
  uint32_t acknowledgedCommands = 0;
  uint32_t droppedCommands = 0;
  uint32_t sequenceGaps = 0;
  uint32_t outOfOrderDrops = 0;
  uint32_t sendErrors = 0;
};

namespace atem {

constexpr uint16_t kPort = 9910;
constexpr size_t kHeaderSize = 12;
constexpr size_t kMaxPacketSize = 2047;
constexpr uint16_t kSequenceMask = 0x7fff;
constexpr size_t kMaxPendingCommands = 8;
constexpr size_t kReceiveWindow = 8;

enum PacketFlag : uint8_t {
  AckRequest = 0x01,
  NewSession = 0x02,
  IsRetransmit = 0x04,
  RetransmitRequest = 0x08,
  AckReply = 0x10
};

struct Header {
  uint8_t flags = 0;
  uint16_t length = 0;
  uint16_t session = 0;
  uint16_t ack = 0;
  uint16_t retransmit = 0;
  uint16_t auxiliary = 0;
  uint16_t sequence = 0;
};

uint16_t read16(const uint8_t* data);
void write16(uint8_t* data, uint16_t value);
bool decodeHeader(const uint8_t* data, size_t size, Header& result);
void encodeHeader(uint8_t* data, const Header& header);
uint16_t nextSequence(uint16_t sequence);
// True for an equal or earlier sequence within the half-range, including wrap.
bool coveredByAck(uint16_t ack, uint16_t sequence);
bool validateCommandBlocks(const uint8_t* payload, size_t size);

enum class Phase : uint8_t { Stopped, Hello, Synchronizing, Ready, RetryWait };
enum class Error : uint8_t {
  None,
  HandshakeTimeout,
  ConnectionRefused,
  PeerRestart,
  ReceiveTimeout,
  InitialStateTimeout,
  ReceiveGapTimeout,
  CommandTimeout,
  RetransmitUnavailable,
  SendFailed
};

// A single-threaded, no-allocation session engine. The UDP wrapper checks the
// sender's IP/port before delivering a datagram. The injected clock makes loss,
// reconnection and millis()/sequence wrap behavior testable without a switcher.
class Session {
 public:
  using SendFunction = bool (*)(void*, const uint8_t*, size_t);

  Session(SendFunction send, void* context);
  void start(uint32_t now, uint16_t helloSession);
  void stop();
  void tick(uint32_t now);
  void receive(const uint8_t* data, size_t size, uint32_t now);
  bool readyToRestart(uint32_t now) const;
  bool connected() const { return phase_ == Phase::Ready && !hasGap_; }
  Phase phase() const { return phase_; }
  Error lastError() const { return error_; }
  const char* statusText() const;
  const char* errorText() const;
  const AtemState& state() const { return state_; }
  const AtemStats& stats() const { return stats_; }
  // A key-only packet never holds up Program, station ID or a receiver handoff.
  size_t routingPending() const {
    size_t count = 0;
    for (size_t i = 0; i < pendingCount_; ++i) count += !pending_[i].overlay;
    return count;
  }
  size_t pendingCommands() const { return pendingCount_; }
  uint16_t sessionId() const { return sessionId_; }

  bool setProgram(uint16_t input, uint32_t now);
  bool setPreview(uint16_t input, uint32_t now);
  bool cut(uint32_t now);
  bool autoTransition(uint32_t now);
  bool fadeToBlack(uint32_t now);
  // MIX selects background only. Zero frames leaves the switcher's rate alone.
  bool mixTo(uint16_t input, uint8_t frames, uint32_t now);
  // Downstream keyers use zero-based wire IDs (0, 1).
  bool setDsk(uint8_t key, bool onAir, uint32_t now);
  bool autoDsk(uint8_t key, uint32_t now);
  bool stationClip(bool play, uint32_t now);

  const Production& production() const { return production_; }
  Result adjust(const char* control, uint16_t target, int32_t value, uint32_t now);

  void noteForeignPacket() { ++stats_.foreignPackets; }
  void noteMalformedPacket() { ++stats_.malformedPackets; }

 private:
  friend class Upstream;  // scoped composite transition packets
  static constexpr size_t kMaxBlocks = 4;
  struct Pending {
    bool overlay = false;
    uint8_t packet[kHeaderSize + 8 + sizeof(Command::data)] = {};
    uint16_t length = 0;
    uint16_t sequence = 0;
    uint32_t createdAt = 0;
    uint32_t sentAt = 0;
    uint8_t retries = 0;
  };
  struct Buffered {
    bool used = false;
    uint16_t sequence = 0;
    uint16_t length = 0;
    uint8_t flags = 0;
    uint8_t payload[kMaxPacketSize - kHeaderSize] = {};
  };

  SendFunction send_;
  void* context_;
  Phase phase_ = Phase::Stopped;
  Error error_ = Error::None;
  AtemState state_;
  Production production_;
  AtemStats stats_;
  uint16_t sessionId_ = 0;
  uint16_t handshakeSessionId_ = 0;
  uint16_t nextTxSequence_ = 1;
  uint16_t lastRxSequence_ = 0;
  uint16_t highestRxSequence_ = 0;
  bool awaitAssignedSession_ = false;
  bool initComplete_ = false;
  bool havePayload_ = false;
  bool hasGap_ = false;
  uint32_t startedAt_ = 0;
  uint32_t helloSentAt_ = 0;
  uint32_t progressAt_ = 0;
  uint32_t gapRequestAt_ = 0;
  uint32_t failedAt_ = 0;
  Pending pending_[kMaxPendingCommands];
  size_t pendingCount_ = 0;
  Buffered buffered_[kReceiveWindow];

  bool transmit(const uint8_t* packet, size_t size);
  void clearSessionState();
  void fail(Error error, uint32_t now);
  void sendHello(uint32_t now);
  void acknowledge(uint16_t sequence, uint16_t auxiliary = 0);
  void requestMissing(uint32_t now);
  void handleAcknowledgement(uint16_t sequence);
  void retransmitFrom(uint16_t sequence, uint32_t now);
  void retransmit(size_t index, uint32_t now);
  bool commands(const Command* blocks, size_t count, uint32_t now);
  bool command(const char name[4], uint16_t input, uint32_t now);
  void deliver(const uint8_t* payload, size_t size, uint8_t flags, uint32_t now);
  void parseCommands(const uint8_t* payload, size_t size);
  void drainBuffered(uint32_t now);
  void updateReady();
};

}  // namespace atem
