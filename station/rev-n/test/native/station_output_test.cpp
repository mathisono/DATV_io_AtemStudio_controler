#include <StationOutput.h>
#include <cstdio>
#include <vector>

struct Done {};
int main() {
  StationOutput output;
  Wire.offline = true;
  output.begin();
  assert(!output.status().canArm() && !output.arm(true));
  output.supervise();
  Wire.offline = false;
  tickMs = UINT32_MAX - 65;

  // Each step runs after one 20 ms supervision pass. The driver keeps its
  // local state across passes, including whether P0 was previously driven.
  const std::vector<std::function<void()>> steps{
    [&] {
      assert(output.status().canArm() && output.status().guard.fault && Wire.reg[3] == 0x5b);
      assert(output.arm(true) && !output.arm(false));
      Wire.writes.clear();
    },
    [&] {
      assert((Wire.writes == std::vector<int>{1, 3})); // preload OFF before enabling
      assert(Wire.reg[1] == 0xa4 && Wire.reg[3] == 0x5a);
      assert(output.status().guard.armed && !output.status().applied);
      output.renew(millis(), true, 0);
    },
    [&] {
      assert(output.status().applied && Wire.reg[1] == 0xa5);
      output.stop();
      assert(!output.arm(false)); // no polarity change until release readback
    },
    [&] {
      assert(output.status().canArm() && Wire.reg[3] == 0x5b);
      assert(output.arm(false));
      output.renew(millis(), true, 0);
    },
    [&] {
      assert(output.status().applied && Wire.reg[1] == 0xa4);
      Wire.reg[3] |= 1; // direction changed unexpectedly
      Wire.writes.clear();
    },
    [&] {
      assert(Wire.writes.empty() && !output.status().applied);
      output.stop();
      assert(output.status().guard.fault && !output.arm(true));
    },
    [&] {
      assert(output.status().guard.fault && output.status().canArm());
      assert(output.arm(true) && !output.status().guard.fault);
      output.renew(millis(), true, 0);
    },
    [&] {
      assert(output.status().applied);
      Wire.offline = true;
    },
    [&] {
      assert(output.status().guard.fault && !output.status().released);
      assert(!output.status().available && !output.arm(false));
      assert(!(Wire.reg[3] & 1)); // the bus failure can leave a physical latch driven
      Wire.offline = false;
    },
    [&] {
      assert(output.status().canArm() && output.status().guard.fault);
      assert(Wire.reg[3] & 1);
      assert(output.arm(true));
      output.renew(millis(), true, 0);
      Wire.afterRead = [&] { output.stop(); }; // release during I2C
      Wire.writes.clear();
    },
    [&] {
      Wire.afterRead = {};
      assert(Wire.writes.empty() && output.status().canArm());
      assert(output.arm(true));
      output.stop(); // armed without demand, not yet driven
      assert(!output.arm(false));
    },
    [&] {
      assert(output.arm(false));
      Wire.ignoreWrite = true; // ACK without direction readback
    },
    [&] {
      assert(output.status().guard.fault && !output.status().available);
      Wire.ignoreWrite = false;
    },
    [&] {
      assert(output.arm(true));
      output.renew(millis(), true, 0);
    },
    [&] {
      assert(output.status().applied);
      Wire.reg[1] ^= 1; // latch changed while still configured for output
    },
    [&] {
      assert(output.status().guard.fault && !output.status().applied && (Wire.reg[3] & 1));
    },
    [&] {
      assert(output.arm(true));
      output.renew(millis(), true, 0);
    },
    [&] {
      assert(output.status().applied);
      tickMs += 480; // 500 ms including the task delay
      output.renew(millis(), true, 0);
    },
    [&] {
      assert(output.status().guard.fault && output.status().canArm());
      assert(output.arm(false));
      output.renew(millis(), true, 40);
    },
    [&] {
      assert(output.status().applied);
      output.renew(millis(), true, 40); // a stale value must not extend the deadline
    },
    [&] { assert(output.status().applied); },
    [&] {
      assert(output.status().canArm() && !output.status().guard.fault);
      assert(output.arm(true));
      output.renew(millis(), true, 10);
      Wire.afterRead = [&] { tickMs += 10; }; // deadline while enabling
      Wire.writes.clear();
    },
    [&] {
      assert(Wire.writes.empty() && output.status().canArm());
      assert(!output.status().guard.fault);
    }
  };
  size_t step = 0;
  onDelay = [&] {
    assert((Wire.reg[1] & 0xfe) == 0xa4 && (Wire.reg[3] & 0xfe) == 0x5a);
    steps.at(step++)();
    if (step == steps.size()) throw Done{};
  };
  try { task(); } catch (const Done&) {}
  assert(step == steps.size());
  std::puts("PASS: Waveshare OUT1 register order, both polarities, cancellation, faults and recovery");
}
