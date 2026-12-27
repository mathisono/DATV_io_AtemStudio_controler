#include "Production.h"
#include "AtemProtocol.h"
#include <string.h>

namespace atem {
namespace {
// Wire offsets are relative to the body, not the 8-byte command header.
// https://atem.julusian.dev/commands (also see docs/production.md)
constexpr uint32_t v8 = 0x0002001c;
enum Bus { ME, AUX, COLOR, USK, DSK, PLAYER, AUDIO, MASTER, WINDOW, VIEW };
constexpr uint16_t audioIds[] = {1,2,3,4,5,6,7,8,9,10,1001,1101,2001,2002};
constexpr uint8_t counts[] = {1,3,2,4,2,2,sizeof(audioIds)/sizeof(*audioIds),1,8,1};
enum Source { Scalar, Video, Route };
struct Binding {
  const char* name;
  Bus bus;
  const char* set;
  uint8_t length, maskBytes, maskBit, writeAt;
  const char* report;
  uint8_t readAt, width;
  int32_t low, high;
  Source source = Scalar;
};

constexpr Binding fields[] = {
  // name, bank, setter, bytes, mask width/bit, write offset, feedback,
  // read offset, value width, minimum, maximum. Only the named bit changes.
  {"aux", AUX, "CAuS",4,1,0,2, "AuxS",2,2,0,10011,Route},
  {"colorHue", COLOR, "CClV",8,1,0,2, "ColV",2,2,0,3599},
  {"colorSat", COLOR, "CClV",8,1,1,4, "ColV",4,2,0,1000},
  {"colorLuma", COLOR, "CClV",8,1,2,6, "ColV",6,2,0,1000},
  {"style", ME, "CTTp",4,1,0,2, "TrSS",3,1,0,4},
  {"layers", ME, "CTTp",4,1,1,3, "TrSS",4,1,1,31},
  {"position", ME, "CTPs",4,0,0,2, "TrPs",4,2,0,9999},
  {"rehearse", ME, "CTPr",4,0,0,1, "TrPr",1,1,0,1},
  {"mixRate", ME, "CTMx",4,0,0,1, "TMxP",1,1,1,250},
  {"ftbRate", ME, "FtbC",4,1,0,2, "FtbP",1,1,1,250},
  {"dipRate", ME, "CTDp",8,1,0,2, "TDpP",1,1,1,250},
  {"dipSource", ME, "CTDp",8,1,1,4, "TDpP",2,2,0,3021,Video},
  {"wipeRate", ME, "CTWp",20,2,0,3, "TWpP",1,1,1,250},
  {"wipePattern", ME, "CTWp",20,2,1,4, "TWpP",2,1,0,17},
  {"wipeWidth", ME, "CTWp",20,2,2,6, "TWpP",4,2,0,10000},
  {"wipeSource", ME, "CTWp",20,2,3,8, "TWpP",6,2,0,3021,Video},
  {"wipeSoft", ME, "CTWp",20,2,5,12, "TWpP",10,2,0,10000},
  {"wipeReverse", ME, "CTWp",20,2,8,18, "TWpP",16,1,0,1},
  {"dveRate", ME, "CTDv",20,2,0,3, "TDvP",1,1,1,250},
  {"dveStyle", ME, "CTDv",20,2,2,5, "TDvP",3,1,0,34},
  {"dveFill", ME, "CTDv",20,2,3,6, "TDvP",4,2,0,3021,Video},
  {"dveKey", ME, "CTDv",20,2,4,8, "TDvP",6,2,0,3021,Video},
  {"dveKeyEnable", ME, "CTDv",20,2,5,10, "TDvP",8,1,0,1},
  {"dveReverse", ME, "CTDv",20,2,10,17, "TDvP",15,1,0,1},
  {"stingerPlayer", ME, "CTSt",20,2,0,3, "TStP",1,1,0,2},
  {"stingerPreroll", ME, "CTSt",20,2,5,12, "TStP",10,2,0,65535},
  {"stingerDuration", ME, "CTSt",20,2,6,14, "TStP",12,2,1,65535},
  {"stingerTrigger", ME, "CTSt",20,2,7,16, "TStP",14,2,0,65535},
  {"stingerRate", ME, "CTSt",20,2,8,18, "TStP",16,2,1,250},

  {"uskAir", USK, "CKOn",4,0,0,2, "KeOn",2,1,0,1},
  {"uskType", USK, "CKTp",8,1,0,3, "KeBP",2,1,0,3},
  {"uskFly", USK, "CKTp",8,1,1,4, "KeBP",5,1,0,1},
  {"uskFill", USK, "CKeF",4,0,0,2, "KeBP",6,2,0,3021,Video},
  {"uskKey", USK, "CKeC",4,0,0,2, "KeBP",8,2,0,3021,Video},
  {"uskMask", USK, "CKMs",12,1,0,3, "KeBP",10,1,0,1},
  {"uskTop", USK, "CKMs",12,1,1,4, "KeBP",12,2,-9000,9000},
  {"uskBottom", USK, "CKMs",12,1,2,6, "KeBP",14,2,-9000,9000},
  {"uskLeft", USK, "CKMs",12,1,3,8, "KeBP",16,2,-16000,16000},
  {"uskRight", USK, "CKMs",12,1,4,10, "KeBP",18,2,-16000,16000},
  {"uskPremult", USK, "CKLm",12,1,0,3, "KeLm",2,1,0,1},
  {"uskClip", USK, "CKLm",12,1,1,4, "KeLm",4,2,0,1000},
  {"uskGain", USK, "CKLm",12,1,2,6, "KeLm",6,2,0,1000},
  {"uskInvert", USK, "CKLm",12,1,3,8, "KeLm",8,1,0,1},
  {"chromaHue", USK, "CKCk",16,1,0,4, "KeCk",2,2,0,3599},
  {"chromaGain", USK, "CKCk",16,1,1,6, "KeCk",4,2,0,1000},
  {"uskPattern", USK, "CKPt",16,1,0,3, "KePt",2,1,0,17},
  {"patternSize", USK, "CKPt",16,1,1,4, "KePt",4,2,0,10000},
  {"uskWidth", USK, "CKDV",64,4,0,8, "KeDV",4,4,0,99990},
  {"uskHeight", USK, "CKDV",64,4,1,12, "KeDV",8,4,0,99990},
  {"uskX", USK, "CKDV",64,4,2,16, "KeDV",12,4,-1000000,1000000},
  {"uskY", USK, "CKDV",64,4,3,20, "KeDV",16,4,-1000000,1000000},

  {"dskTie", DSK, "CDsT",4,0,0,1, "DskP",1,1,0,1},
  {"dskRate", DSK, "CDsR",4,0,0,1, "DskP",2,1,1,250},
  {"dskFill", DSK, "CDsF",4,0,0,2, "DskB",2,2,0,3021,Video},
  {"dskKey", DSK, "CDsC",4,0,0,2, "DskB",4,2,0,3021,Video},
  {"dskPremult", DSK, "CDsG",12,1,0,2, "DskP",3,1,0,1},
  {"dskClip", DSK, "CDsG",12,1,1,4, "DskP",4,2,0,1000},
  {"dskGain", DSK, "CDsG",12,1,2,6, "DskP",6,2,0,1000},
  {"dskInvert", DSK, "CDsG",12,1,3,8, "DskP",8,1,0,1},
  {"dskMask", DSK, "CDsM",12,1,0,2, "DskP",9,1,0,1},
  {"dskTop", DSK, "CDsM",12,1,1,4, "DskP",10,2,-9000,9000},
  {"dskBottom", DSK, "CDsM",12,1,2,6, "DskP",12,2,-9000,9000},
  {"dskLeft", DSK, "CDsM",12,1,3,8, "DskP",14,2,-16000,16000},
  {"dskRight", DSK, "CDsM",12,1,4,10, "DskP",16,2,-16000,16000},

  {"playing", PLAYER, "SCPS",8,1,0,2, "RCPS",1,1,0,1},
  {"loop", PLAYER, "SCPS",8,1,1,3, "RCPS",2,1,0,1},
  {"rewind", PLAYER, "SCPS",8,1,2,4, "RCPS",3,1,1,1},
  {"audioMix", AUDIO, "CAMI",12,1,0,4, "AMIP",8,1,0,2},
  {"audioGain", AUDIO, "CAMI",12,1,1,6, "AMIP",10,2,0,65535},
  {"audioPan", AUDIO, "CAMI",12,1,2,8, "AMIP",12,2,-10000,10000},
  {"masterGain", MASTER, "CAMM",8,1,0,2, "AMMO",0,2,0,65535},
  {"masterPan", MASTER, "CAMM",8,1,1,4, "AMMO",2,2,-10000,10000},
  {"window", WINDOW, "CMvI",4,0,0,2, "MvIn",2,2,0,10011,Route},
  {"layout", VIEW, "CMvP",4,1,0,2, "MvPr",1,1,0,3},
  {"swap", VIEW, "CMvP",4,1,1,3, "MvPr",2,1,0,1}
};

// Legacy multiview codes 0-3 identify the side of the large panes. As
// of protocol 2.28 each bit instead selects a quadrant of small panes.
constexpr uint8_t layouts[] = {12,3,10,5};

constexpr bool saneTable() {
  size_t total = 0;
  for (const auto& f : fields) {
    if (f.writeAt + f.width > f.length || f.length > sizeof(Command::data) ||
        f.length % 4 || (f.maskBytes && f.maskBit >= 8 * f.maskBytes)) return false;
    total += counts[f.bus];
  }
  return total <= Production::capacity;
}
static_assert(saneTable(), "Invalid production command or insufficient state space");

bool validSource(int32_t v, bool outputs) {
  return (v >= 0 && v <= 10) || v == 1000 || v == 2001 || v == 2002 ||
      v == 3010 || v == 3011 || v == 3020 || v == 3021 ||
      (outputs && (v == 10010 || v == 10011));
}

// The host never supplies offsets, command IDs, masks or byte strings.
void put(uint8_t* data, uint8_t width, uint32_t value) {
  while (width) {
    data[--width] = static_cast<uint8_t>(value);
    value >>= 8;
  }
}
int32_t get(const uint8_t* data, uint8_t width, bool sign) {
  uint32_t value = sign && (data[0] & 0x80) ? UINT32_MAX : 0;
  while (width--) value = (value << 8) | *data++;
  return static_cast<int32_t>(value);
}

int slot(Bus bus, const uint8_t* data) {
  switch (bus) {
    case USK: return data[0] == 0 ? data[1] : -1;
    case AUDIO:
      for (uint8_t i = 0; i < counts[AUDIO]; ++i)
        if (audioIds[i] == read16(data)) return i;
      return -1;
    case MASTER: return 0;
    case WINDOW: return data[0] == 0 ? data[1] - 2 : -1; // two large panes first
    default: return data[0];
  }
}

void address(const Binding& f, unsigned i, uint8_t* data) {
  switch (f.bus) {
    case USK: data[f.maskBytes + 1] = i; break;  // M/E index 0 precedes USK
    case WINDOW: data[1] = i + 2; break;
    case AUDIO: write16(data + 2, audioIds[i]); break;
    case MASTER: break;
    default: data[f.maskBytes] = i; break;
  }
}
}  // namespace

int32_t Production::value(const char* control, unsigned target) const {
  size_t offset = 0;
  for (const auto& f : fields) {
    if (!strcmp(f.name, control)) {
      if (!target || target > counts[f.bus]) return unknown;
      return values_[offset + target - 1];
    }
    offset += counts[f.bus];
  }
  return unknown;
}

bool Production::isUpstream(const char* control) {
  for (const auto& f : fields)
    if (f.bus == USK && !strcmp(control, f.name)) return true;
  return !strcmp(control, "flyTo");
}

void Production::reset() {
  for (auto& v : values_) v = unknown;
  for (auto& v : media_) v = unknown;
  for (auto& v : pool_) v = unknown;
  macroCount_ = running_ = waiting_ = recording_ = unknown;
  memset(macros_, 0, sizeof(macros_));
  memset(names_, 0, sizeof(names_));
  nativeReports_[0] = nativeReports_[1] = 0;
}

void Production::receive(const uint8_t* id, const uint8_t* data, size_t n, uint32_t version) {
  if (n < 4) return;
  // A truncated multi-field report must not unlock even its first field.
  // Require the last byte we consume, not version-specific trailing padding.
  for (const auto& f : fields)
    if (f.readAt + f.width > n && !memcmp(f.report, id, 4)) return;

  if (!memcmp(id, "_mpl", 4)) {
    pool_[0] = data[0]; pool_[1] = data[1];
  } else if (!memcmp(id, "MPCE", 4) && data[0] < 2) {
    // The API uses 1..32 for stills and 101..102 for clips.
    media_[data[0]] = data[1] == 1 ? data[2] + 1 : data[1] == 2 ? data[2] + 101 : 0;
  } else if (!memcmp(id, "_MAC", 4)) {
    macroCount_ = data[0] <= sizeof(macros_) ? data[0] : sizeof(macros_);
  } else if (!memcmp(id, "MPrp", 4) && n >= 8 && read16(data) < sizeof(macros_)) {
    const unsigned slot = read16(data);
    const size_t length = read16(data+4);
    names_[slot][0] = 0;
    macros_[slot] = 0;
    if (length + size_t(read16(data+6)) > n-8) return;
    macros_[slot] = !data[2] ? 1 : data[3] ? 3 : 2;
    if (data[2]) {
      size_t keep = length > 32 ? 32 : length;
      while (keep && keep < length && (data[8+keep] & 0xc0) == 0x80) --keep;
      memcpy(names_[slot], data+8, keep);
      names_[slot][keep] = 0;
    }
  } else if (!memcmp(id, "MRPr", 4)) {
    ++nativeReports_[0];
    waiting_ = (data[0] >> 1) & 1;
    running_ = (data[0] & 3) ? read16(data + 2) + 1 : 0;
  } else if (!memcmp(id, "MRcS", 4)) {
    ++nativeReports_[1];
    recording_ = data[0] ? read16(data + 2) + 1 : 0;
  }

  size_t base = 0;
  for (const auto& f : fields) {
    const auto offset = base;
    base += counts[f.bus];
    if (memcmp(f.report, id, 4)) continue;
    const int i = slot(f.bus, data);
    if (i < 0 || i >= counts[f.bus]) continue;
    auto at = f.readAt;
    if (f.bus == VIEW) {
      if (!version) continue;
      if (version < v8 && at == 2) at = 3;
    }
    auto value = get(data + at, f.width, f.low < 0);
    if (f.bus == VIEW && at == 1 && version >= v8) {
      value = unknown;
      for (int j = 0; j < 4; ++j) if (layouts[j] == data[1]) value = j;
    }
    values_[offset + i] = value;
  }
}

void Production::visit(Visitor emit, void* context) const {
  size_t base = 0;
  for (const auto& f : fields) {
    const size_t n = counts[f.bus];
    emit(context, f.name, values_ + base, n);
    base += n;
  }
  emit(context, "media", media_, 2);
  emit(context, "pool", pool_, 2);
  emit(context, "macro", &running_, 1);
  emit(context, "macroWaiting", &waiting_, 1);
  emit(context, "macroRecord", &recording_, 1);
  if (macroCount_ > 0) {
    int32_t slots[100];
    for (int i = 0; i < macroCount_; ++i) slots[i] = macros_[i];
    emit(context, "macroSlots", slots, macroCount_);
  }
}

Result Production::encode(const char* control, uint16_t target, int32_t value,
                          uint32_t version, Command& out) const {
  if (!control || !target) return Result::Invalid;
  const unsigned i = target - 1;
  if (!strcmp(control, "media")) {
    const bool clip = value > 100;
    if (target > 2 || value < 1 || (clip ? value > 102 : value > 32)) return Result::Invalid;
    const auto number = value - (clip ? 100 : 0);
    if (media_[i] == unknown || number > pool_[clip]) return Result::Unavailable;
    out = Command{"MPSS", {}, 8};
    out.data[0] = clip ? 5 : 3;
    out.data[1] = i;
    out.data[2] = clip ? 2 : 1;
    out.data[clip ? 4 : 3] = number - 1;
    return Result::Accepted;
  }
  const bool record = !strcmp(control, "macroRecord");
  if (record || !strcmp(control, "macro")) {
    if (target != 1 || value < (record ? 0 : -1) || value > 100) return Result::Invalid;
    if (value <= 0) {
      if ((record ? recording_ : running_) <= 0 || (value == -1 && waiting_ != 1))
        return Result::Unavailable;
      out = Command{"MAct", {0xff, 0xff}, 4};
      out.data[2] = record ? 2 : value == -1 ? 4 : 1;
    } else {
      // Only run populated supported macros; never record over an existing slot.
      if (value > macroCount_ || macros_[value - 1] != (record ? 1 : 2) ||
          running_ != 0 || recording_ != 0) return Result::Unavailable;
      out = record ? Command{"MSRc", {}, 12} : Command{"MAct", {}, 4};
      write16(out.data, value - 1);
      if (record) {
        write16(out.data + 2, 4);
        memcpy(out.data + 6, "W6CX", 4);
      }
    }
    return Result::Accepted;
  }
  if (!strcmp(control, "flyTo")) {
    if (target > 4 || value < 1 || value > 3) return Result::Invalid;
    size_t offset = 0;
    for (const auto& f : fields) {
      if (!strcmp(f.name, "uskFly") && values_[offset + i] == 1) {
        out = Command{"RFlK", {}, 8};
        out.data[2] = i;
        out.data[4] = value;
        return Result::Accepted;
      }
      offset += counts[f.bus];
    }
    return Result::Unavailable;
  }

  size_t base = 0;
  for (const auto& f : fields) {
    if (strcmp(control, f.name)) {
      base += counts[f.bus];
      continue;
    }
    if (target > counts[f.bus] || value < f.low || value > f.high) return Result::Invalid;
    if (f.source != Scalar && !validSource(value, f.source == Route))
      return Result::Invalid;
    if (f.bus == AUDIO && i >= 10 && !strcmp(control, "audioMix") && value == 2)
      return Result::Invalid;  // AFV only on the embedded video inputs
    if (values_[base + i] == unknown || (f.bus == VIEW && !version) ||
        (f.bus == PLAYER && media_[i] <= 100)) return Result::Unavailable;
    out = Command{f.set, {}, f.length};
    address(f, i, out.data);
    auto bit = f.maskBit;
    auto at = f.writeAt;
    if (f.bus == VIEW) {
      if (version < v8) {
        out.size = 8;
        if (bit == 1) { bit = 2; at = 4; }
      } else if (bit == 0) {
        value = layouts[value];
      }
    }
    if (f.maskBytes) put(out.data, f.maskBytes, 1u << bit);
    put(out.data + at, f.width, value);
    return Result::Accepted;
  }
  return Result::Invalid;
}

}  // namespace atem
