#include <cassert>
#include <cstdio>
#include <cstring>
#include <Permit.h>

int main() {
  Permit p;
  auto send = [&](char op, unsigned n, uint32_t now) {
    char wire[16];
    auto len = std::snprintf(wire, sizeof(wire), "P1 %08x %c", n, op);
    return p.frame(wire, len, now);
  };
  assert(!p.enabled() && !send('K', 0, 0));
  assert(send('O', 9, 0) && !send('K', 10, 1));  // no arm
  assert(send('O', 20, 0) && send('A', 21, 1) && !p.enabled());
  assert(send('K', 22, 2) && p.enabled());
  assert(!send('K', 22, 3) && !p.enabled());     // duplicate
  assert(!send('A', 23, 4));                    // needs fresh OFF
  uint32_t start = 0xffffffc0;
  assert(send('O', 30, start) && send('A', 31, start) && send('K', 32, start));
  p.tick(start + 499);
  assert(p.enabled());
  assert(!send('K', 33, start + 500) && !p.enabled()); // expiry before late traffic
  assert(send('O', 40, 0) && send('A', 41, 1));
  for (unsigned i = 0; i < 50; ++i) assert(send('K', 42+i, 10+100*i));
  assert(!send('K', 92, 5010) && !p.enabled()); // cannot extend a stuck request
  assert(send('O', 0xffffffff, 5100) && send('A', 0, 5101) && send('K', 1, 5102));
  assert(!p.frame("P1 00000002 K\0", 14, 5103) && !p.enabled());
  assert(send('O', 8, 5200) && send('A', 9, 5201) && send('K', 10, 5202));
  assert(send('O', 42, 5203) && !p.enabled());
  std::puts("PASS: Arduino permit sequencing, wrap, timeout, hard cap and release");
}
