#include "SerialControl.h"
#include <Arbitration.h>
#include <stdio.h>
#include <string.h>

namespace datv {
namespace {
const char* keyStatus(const DownstreamKeyState& key) {
  if (!key.valid) return "?";
  if (key.transitioning) return "MOVING";
  return key.onAir ? "ON" : "OFF";
}

// Only decimal digits; no signs, trailing text or implicit Black from atoi().
bool number(const char*& p, unsigned maximum, uint8_t& value) {
  if (*p < '0' || *p > '9') return false;
  unsigned n = 0;
  do {
    n = 10 * n + (*p++ - '0');
    if (n > maximum) return false;
  } while (*p >= '0' && *p <= '9');
  value = static_cast<uint8_t>(n);
  return true;
}
}  // namespace

void SerialControl::reset() {
  length_ = 0;
  discard_ = false;
}

const char* SerialControl::feed(uint8_t byte, uint32_t now, atem::Session& session,
                                bool automatic, Pause pause, void* context) {
  if (length_ && (now - lastByte_ > 2000 || generation_ != session.state().connectionGeneration))
    discard_ = true;
  lastByte_ = now;
  if (byte == '\r' || byte == '\n') {
    if (discard_) { reset(); return "ERR FRAME"; }
    if (!length_) return nullptr;
    line_[length_] = 0;
    reset();
    return execute(now, session, automatic, pause, context);
  }
  if (!length_) generation_ = session.state().connectionGeneration;
  if (byte < 32 || byte > 126 || length_ == sizeof(line_) - 1) discard_ = true;
  if (!discard_) line_[length_++] = static_cast<char>(byte >= 'a' && byte <= 'z' ? byte - 32 : byte);
  return nullptr;
}

const char* SerialControl::execute(uint32_t now, atem::Session& session,
                                   bool automatic, Pause pause, void* context) {
  const auto& state = session.state();
  if (!session.connected()) return "ERR OFFLINE";
  if (!strcmp(line_, "STATUS")) {
    snprintf(status_, sizeof(status_), "OK PGM %u PVW %u TRANS %s DSK1 %s DSK2 %s MODE %s",
             static_cast<unsigned>(state.program), static_cast<unsigned>(state.preview),
             !state.transitionValid ? "?" : state.inTransition ? "1" : "0",
             keyStatus(state.dsk[0]), keyStatus(state.dsk[1]), automatic ? "AUTO" : "MANUAL");
    return status_;
  }

  const bool pgm = !strncmp(line_, "PGM ", 4);
  const bool pvw = !strncmp(line_, "PVW ", 4);
  const bool mix = !strncmp(line_, "MIX ", 4);
  const bool cut = !strcmp(line_, "CUT");
  uint8_t source = 0, frames = 0, key = 0;
  bool keyAuto = false, keyOn = false;
  if (pgm || pvw || mix) {
    const char* p = line_ + 4;
    if (!number(p, kAtemInputCount, source)) return "ERR SOURCE";
    if (mix && *p == ' ') {
      ++p;
      if (!number(p, 250, frames) || !frames) return "ERR RATE";
    }
    if (*p) return "ERR SYNTAX";
    if (mix) {
      if (!state.transitionValid || !state.dsk[0].tieValid || !state.dsk[1].tieValid)
        return "ERR FEEDBACK";
      if (state.dsk[0].tied || state.dsk[1].tied) return "ERR DSK_TIED";
      if (state.previewTransition) return "ERR PREVIEW_TRANS";
      if (state.inTransition || state.fadeToBlackTransitioning) return "ERR BUSY";
    }
  } else if (!cut) {
    if (strncmp(line_, "DSK1 ", 5) && strncmp(line_, "DSK2 ", 5)) return "ERR SYNTAX";
    key = line_[3] - '1';
    keyOn = !strcmp(line_ + 5, "ON");
    keyAuto = !strcmp(line_ + 5, "AUTO");
    if (!keyAuto && !keyOn && strcmp(line_ + 5, "OFF")) return "ERR SYNTAX";
    if (!state.dsk[key].valid || (keyAuto && !state.version)) return "ERR FEEDBACK";
    if (state.dsk[key].transitioning) return "ERR BUSY";
  }

  if (!pvw && automatic) pause(context, now);
  if (!session.connected()) return "ERR RECONNECT";
  if ((mix || keyAuto) && session.pendingCommands()) return "ERR BUSY";
  bool sent;
  if (pgm) sent = session.setProgram(source, now);
  else if (pvw) sent = session.setPreview(source, now);
  else if (cut) sent = session.cut(now);
  else if (mix) sent = session.mixTo(source, frames, now);
  else if (keyAuto) sent = session.autoDsk(key, now);
  else sent = session.setDsk(key, keyOn, now);
  return sent ? "OK SENT" : "ERR NOT_SENT";
}
}  // namespace datv
