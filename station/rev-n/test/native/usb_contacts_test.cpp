#include "BoardProfile.h"
#include "DeskMode.h"
#include "UsbContacts.h"

#include <cassert>
#include <iostream>
#include <string>

struct Port {
  std::string in, out;
  int available() const { return !in.empty(); }
  int read() {
    const char c = in.front();
    in.erase(0, 1);
    return c;
  }
  void print(const char* s) { out += s; }
  void print(char c) { out += c; }
  void println(uint8_t mask) { out += std::to_string(mask) + "\r\n"; }
};

int main() {
  static_assert(board::modeSwitch==11 && board::spareInput==10);
  for (bool atBoot : {false,true}) {
    datv::ModeSwitch b;
    assert(!b.changed(0,atBoot) && !b.changed(500,atBoot) && b.ready && b.closed==atBoot);
    assert(!b.changed(510,!atBoot) && !b.changed(534,atBoot)); // bounce
    assert(!b.changed(605,!atBoot) && !b.changed(654,!atBoot));
    assert(b.changed(655,!atBoot) && b.closed!=atBoot);
    assert(!b.changed(7000,!atBoot)); // no repeats after a web override
    assert(!b.changed(0xfffffff0u,atBoot) && b.changed(34,atBoot) && b.closed==atBoot);
    assert(!b.changed(1000,atBoot));
  }
  datv::DeskMode m;
  m.boot(false);assert(!m.requested(false));
  m.boot(true);assert(m.pending && m.requested(false));
  auto before=m.revision;
  m.change("IN8");assert(!m.pending && !m.requested(false) && m.revision!=before);
  m.change("Web",true);assert(m.requested(false));
  m.change(m.origin);assert(!m.pending && m.requested(true));

  datv::UsbContacts contacts;
  Port port;
  contacts.sample(0xff, 0);
  port.in = "Q1 0123";
  contacts.serve(port);
  assert(port.out.empty());
  port.in = "abcd\r\n";
  contacts.serve(port);
  assert(port.out == "S1 0123abcd 63\r\n");

  // Each bit must qualify independently, including across millis() rollover.
  contacts.sample(30, 0xfffffff5u);  // contacts 1 and 6 go low
  contacts.sample(31, 0xfffffffau);  // 1 bounces
  contacts.sample(30, 0);
  contacts.sample(30, 8);
  auto poll = [&]() {
    port.out.clear();
    port.in = "Q1 0000000f\n";
    contacts.serve(port);
    return port.out;
  };
  assert(poll() == "S1 0000000f 63\r\n");
  contacts.sample(30, 9);
  assert(poll() == "S1 0000000f 31\r\n");
  contacts.sample(30, 20);
  assert(poll() == "S1 0000000f 30\r\n");

  port.out.clear();
  port.in = "PTT ON\nQ1 ABCD1234\nQ1 00000000x\nQ1 12\r345678\n";
  port.in += std::string("Q1 00000000\0\n", 13) + std::string(200, 'a') +
             "Q1 ffffffff\nQ1 76543210\n";
  contacts.serve(port);
  assert(port.available() && port.out.empty());
  while (port.available()) contacts.serve(port);
  assert(port.out == "S1 76543210 30\r\n");
  std::cout << "Auto pending, IN8 debounce, both maintained positions at boot, wrap, cancellation and legacy parser tests passed\n";
}
