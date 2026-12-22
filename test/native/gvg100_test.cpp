#include "Gvg100.h"
#include <cassert>
#include <cstdio>
#include <vector>

// This peer verifies byte counts, M/E, opcodes and lamp addresses. All bus
// and key changes originate at the simulated panel, independently of ACK.
struct Peer {
  bool open = false, ack = true, moving = false, key = false, tied = false, busy = false;
  bool fail = false, wrong = false, reject = false;
  uint8_t pgm = 1, pvw = 2;
  uint32_t ms = UINT32_MAX - 95;
  unsigned selects = 0, reads = 0;
  std::vector<std::vector<uint8_t>> writes;
  uint32_t now() const { return ms; }
  void close() { open = false; }
  bool openAndSelect() { ++selects; return open = ack; }
  bool transfer(const uint8_t* data, size_t n, uint8_t* reply, size_t count) {
    assert(open && data[0]+1u == n && data[1] == 1);
    ms += 3;
    if (data[2] >= 0x80) {
      assert(n == 4 && count == 2);
      writes.emplace_back(data,data+n);
      reply[0] = 1;
      reply[1] = reject ? 0x90 : 0x80;
      return !fail;
    }
    ++reads;
    assert(count == 4);
    reply[0] = 3;
    reply[1] = 1;
    reply[2] = data[2] | 0x80;
    if (data[2] == 0x46) {
      assert(n == 4);
      const uint8_t id = data[3];
      assert(id == 11 || id == 12 || id == 13 || id == 30);
      const bool lamp = id == 11 ? busy : id == 12 ? moving : id == 13 ? key : tied;
      reply[2] = lamp ? 0xc6 : 0xc7;
      reply[3] = wrong ? id+1 : id;
    } else {
      assert(n == 3 && (data[2] == 0x41 || data[2] == 0x42));
      reply[3] = data[2] == 0x41 ? pgm : pvw;
    }
    return !fail;
  }
};

using Remote = datv::Gvg100<Peer>;
int main() {
  Peer p;
  Remote r(p);
  auto scan = [&]() { for (int i=0; i<6; ++i) r.tick(); };
  auto next = [&]() { p.ms += 82; scan(); };
  auto retry = [&]() { p.ms += 1500; r.tick(); scan(); };
  r.begin();
  assert(!r.connected() && !r.setProgram(1));
  p.ack = false;
  r.tick();
  assert(!p.open && !p.reads);
  p.ack = true;
  p.ms += 1499;
  r.tick();
  assert(p.selects == 1);
  ++p.ms;
  r.tick();
  for (int i=0; i<5; ++i) r.tick();
  assert(!r.connected() && !r.state().programValid);
  r.tick();
  assert(r.connected() && r.state().program == 1 && r.state().preview == 2);
  assert(!r.state().version && !r.state().idClipValid && !r.state().dsk[1].valid);
  assert(!r.setProgram(9) && !r.setPreview(10) && !r.setProgram(3020) && !r.autoDsk(1));
  assert(r.setProgram(2) && r.pendingCommands() == 1 && r.state().program == 1);
  assert(p.writes.back() == std::vector<uint8_t>({3,1,0xc1,2}));
  assert(!r.setProgram(3));
  next();
  assert(r.pendingCommands() && r.state().program == 1);
  p.pgm = 2;
  next();
  assert(!r.pendingCommands() && r.state().program == 2);
  assert(r.setPreview(0) && p.writes.back() == std::vector<uint8_t>({3,1,0xc2,0}));
  p.pvw = 0;
  next();
  assert(r.autoDsk(0) && p.writes.back() == std::vector<uint8_t>({3,1,0xfb,12}));
  p.moving = true; next();
  assert(r.pendingCommands() && !r.autoDsk(0));
  p.key = true; p.moving = false; next();
  assert(!r.pendingCommands() && r.state().dsk[0].onAir);
  assert(r.setDsk(0,false) && p.writes.back() == std::vector<uint8_t>({3,1,0xc7,13}));
  p.key = false; p.tied = true; next();
  assert(!r.autoDsk(0) && !r.setDsk(0,true));
  p.tied = false; p.busy = true; next();
  assert(!r.setProgram(8) && !r.setPreview(5));
  p.busy = false; p.wrong = true;
  next();
  assert(!p.open && !r.connected() && !r.state().programValid);
  p.wrong = false;
  retry();
  assert(r.connected() && r.state().connectionGeneration == 2);
  p.reject = true;
  assert(!r.setProgram(4) && !r.connected());
  p.reject = false;
  retry();
  p.fail = true;
  assert(!r.autoDsk(0) && !r.connected());
  const auto count = p.writes.size();
  p.fail = false;
  retry();
  assert(r.connected() && p.writes.size() == count);
  p.ms += 350;
  assert(!r.connected() && !r.setProgram(5));
  r.tick();
  assert(!p.open);
  retry();
  assert(r.setProgram(7));
  for (int i=0;i<17;++i) next();
  assert(!r.connected() && p.writes.size() == count+1);
  p.pgm = 9;
  retry();
  assert(!r.connected() && !p.open);
  p.pgm = 2;
  retry();
  p.fail = true;
  next();
  assert(!r.connected());
  r.disconnect();
  retry();
  assert(!p.open);
  puts("PASS: S3 GVG100 polling, replies, interlocks, rollover and no replay");
}
