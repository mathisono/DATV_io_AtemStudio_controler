#include "ReceiverDesk.h"
#include "PcReady.h"
#include <cassert>
#include <cstdio>
using namespace datv;
int main(){
  PcReady pc;
  ReceiverDesk d;
  RxStart rx;
  auto tick=[&](uint32_t t,bool lock){
    Locks l;
    if(lock) l.add(3);
    if(pc.active(t,true,d.first!=0)) l.add(2);
    d.tick(t,l,rx.sample(l));
  };
  assert(!pc.pulse(0,true,false));
  tick(1,false);
  assert(!d.request(1) && !d.first);
  tick(10,true);
  assert(d.target.pgm==3 && d.target.dsk);
  assert(pc.pulse(11,true,d.first!=0));
  tick(61,true);
  assert(d.target.pgm==7 && d.target.pvw==2 && d.target.keys==1 && !d.target.dsk);
  assert(pc.pulse(1000,true,true));
  tick(3999,true);
  assert(d.mode==d.Multi);
  tick(4000,true);
  assert(d.target.keys==9 && d.returnLeft(4000)==60000);
  assert(pc.pulse(4500,true,true));
  tick(4600,true);
  assert(d.mode==d.Multi && !d.returnLeft(4600));
  pc.clear(); tick(4700,true);
  tick(64700,true); assert(d.target.pgm==3 && d.target.dsk);
  assert(pc.pulse(64800,true,true)); tick(64900,true);
  tick(65000,false);
  assert(d.target.pgm==2 && d.target.dsk);
  tick(67800,false);
  assert(d.target.pgm==3010 && d.txLeft(67800)==120000);
  assert(!pc.pulse(68000,true,d.first!=0));
  tick(187800,false); assert(!d.request(187800));
  assert(!pc.pulse(187900,false,true));
  pc.pulse(188000,true,true);
  assert(!pc.active(188001,false,true));
  assert(!pc.active(188002,true,true));
  pc.pulse(188003,true,true);assert(!pc.active(188004,true,false));
  pc.pulse(0xfffffff0u,true,true);
  assert(pc.active(2983,true,true) && !pc.active(2984,true,true));
  puts("PC2 heartbeat, RX1 gate, Multi View, KEY 4, cancel, direct return, survivor, timeout, pause and wrap OK");
}
