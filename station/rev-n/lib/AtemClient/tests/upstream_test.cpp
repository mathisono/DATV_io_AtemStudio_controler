#include "session_fixture.h"
#include <Upstream.h>
#include <MacroBank.h>
#include <ProgramCoordinator.h>
#include <TxGuard.h>
using namespace atem;
using Op = Upstream::Op;

Bytes tally(int key, int value) { return block("KeOn", {0,uint8_t(key-1),uint8_t(value),0}); }
Bytes source(int key, uint16_t id) {
  Bytes data(20); data[1]=key-1; write16(data.data()+6,id);
  return block("KeBP",data);
}
Bytes transition(uint8_t style, uint8_t layers, uint8_t rate) {
  auto p=block("TrSS",{0,style,layers,style,layers,0,0,0});
  append(p,block("TMxP",{0,rate,0,0}));
  return p;
}
struct Rig {
  Wire w;
  Session udp{Wire::send,&w};
  Upstream k{udp};
  uint16_t seq=1;
  uint32_t now=3;
  void update(const Bytes& data) { receive(udp,packet(AckRequest,0x8001,++seq,data),++now); }
  void ack(unsigned id) { receive(udp,packet(AckReply,0x8001,0,{},id),++now); }
  void expect(const Bytes& expected) {
    assert(udp.pendingCommands()==1);
    const auto& p=w.sent.back();
    assert(p.size()==12+expected.size());
    assert(!memcmp(p.data()+12,expected.data(),expected.size()));
  }
  Rig() {
    initialize(udp);
    auto b=transition(2,1,25);
    for (unsigned j=1;j<=4;++j) {
      append(b,tally(j,0)); append(b,source(j,j+1));
    }
    append(b,block("TrPs",Bytes(8)));
    append(b,block("TrPr",Bytes(4)));
    append(b,block("FtbS",Bytes(4)));
    for(uint8_t j:{0,1}){
      append(b,block("DskS",{j,0,0,0,0,0,0,0}));
      append(b,block("DskP",{j,0,0,0}));
    }
    update(b);
    assert(k.live(now) && k.canFade());
  }
  Result ask(Op op,unsigned key,int desired,int expected,unsigned frames=8) {
    return k.start(op,key,desired,expected,frames,k.generation(),now,true);
  }
  void prepare(unsigned key,int target=1) {
    assert(ask(Op::Fade,key,target,1-target)==Result::Accepted);
    auto b=block("CTTp",{3,0,0,uint8_t(1<<key)});
    append(b,block("CTMx",{0,8,0,0}));
    expect(b);
    ack(1);
    k.tick(now,true);
    assert(k.busy() && !udp.pendingCommands()); // ACK is not setup readback
    update(transition(0,1<<key,8));
  }
  void run(unsigned key) {
    k.tick(now,true);
    auto b=block("CTTp",{3,0,0,uint8_t(1<<key)});
    append(b,block("DAut",{0,0,0,0})); expect(b);
    ack(2);
    update(block("TrPs",{0,1,1,0,0,1,0,0}));
    k.tick(now,true);assert(k.busy()&&!udp.pendingCommands());
  }
  void restored(int txid) {
    auto b=block("CTTp",{3,0,2,1});append(b,block("CTMx",{0,25,0,0}));
    expect(b);ack(txid);
    update(transition(2,1,25));k.tick(now,true);assert(!k.busy());
  }
};
void testOverlays() {
  for (int value : {-1,1,55,100}) {
    assert(!nativeAllowed(value,false,false,false));
    assert(!nativeAllowed(value,true,true,false));
    assert(!nativeAllowed(value,true,false,true));
    assert(nativeAllowed(value,true,false,false));
  }
  assert(nativeAllowed(0,false,true,false));
  Pad p{"W6CX test",4,2,9,1,0,0};
  assert(p.valid());
  Pad bad=p;
  bad.slot=1; assert(!bad.valid());
  bad=p;bad.trigger=9;assert(!bad.valid());
  bad=p;bad.hide=1;assert(!bad.valid());
  bad=p;bad.seconds=0;assert(!bad.valid());
  bad=p;bad.seconds=61;assert(!bad.valid());
  bad=p;bad.show=16;assert(!bad.valid());
  Bank b;b.pads[0]=p;b.pads[0].trigger=3;
  b.pads[3]=b.pads[0];assert(!b.valid());
  b.pads[3].trigger=0;assert(b.valid());
  Triggers trigger;
  assert(trigger.sample(true,1,2)==0);
  assert(trigger.sample(true,1,2)==0);
  assert(trigger.sample(true,1,4)==4);
  assert(trigger.sample(true,2,2)==0);
  assert(trigger.sample(false,2,0)==0);
  assert(trigger.sample(true,2,8)==0);
  assert(trigger.sample(true,2,0)==0);
  assert(trigger.sample(true,2,8)==8);

  // KEY 1 already on. Set 2 off, 3 on and 4 temporarily on in one packet.
  Rig r;
  r.update(tally(1,1));r.update(tally(2,1));
  Overlay overlay(r.k);
  Pad native{"Switcher",0,0,0,0,5,0};
  assert(native.valid() && !overlay.start(native,1,r.now));
  assert(!overlay.start(p,9,r.now));
  assert(overlay.start(p,8,r.now) && !overlay.start(p,1,r.now));
  auto writes=block("CKOn",{0,1,0,0});
  append(writes,block("CKOn",{0,2,1,0}));
  append(writes,block("CKOn",{0,3,1,0}));
  r.expect(writes);assert(!r.k.routingPending());
  r.ack(1);overlay.tick(r.now,true,false);
  assert(overlay.busy() && !overlay.remaining(r.now)); // ACK is not tally.
  r.update(tally(2,0));r.update(tally(3,1));r.update(tally(4,1));
  overlay.tick(r.now,true,false);assert(overlay.remaining(r.now)==1000);
  r.now+=500;r.update(tally(4,1));overlay.tick(r.now,false,false);
  assert(!r.udp.pendingCommands());
  r.now+=500;r.update(tally(4,1));overlay.tick(r.now,true,false);
  r.expect(block("CKOn",{0,3,0,0}));
  r.ack(2);r.update(tally(4,0));overlay.tick(r.now,true,false);
  assert(!overlay.busy() && r.k.air(1)==1 && r.k.air(3)==1 && r.k.air(4)==0);
  assert(r.udp.state().program==1 && r.udp.state().preview==2);
  Pad pulse{"Timed",0,0,2,5,0,0};
  assert(overlay.start(pulse,1,r.now));assert(!overlay.stop(1)); // old token
  r.ack(3);r.update(tally(2,1));overlay.tick(r.now,true,false);
  assert(overlay.stop(overlay.token()));overlay.tick(r.now,true,false);
  r.expect(block("CKOn",{0,1,0,0}));
  r.ack(4);r.update(tally(2,0));overlay.tick(r.now,true,false);
  assert(!overlay.busy());
  for (int failure=0;failure<4;++failure) {
    Rig f;Overlay o(f.k);
    assert(o.start(pulse,1,f.now));f.ack(1);f.update(tally(2,1));o.tick(f.now,true,false);
    if(failure==0)f.now+=1001;
    if(failure==1)initialize(f.udp,++f.now);
    if(failure==2)f.update(tally(2,0));
    o.tick(f.now+4,true,failure==3);
    assert(!o.busy() && !f.udp.pendingCommands());
  }

  // Simultaneous first-lock handoff and an unacknowledged Ethernet overlay.
  using namespace datv;
  for (bool serial : {false,true}) {
    ArbitrationConfig cfg;cfg.policy=MultiPolicy::W6cx;cfg.acquireMs=cfg.releaseMs=0;
    for(unsigned i=0;i<6;i++){cfg.inputs[i].enabled=i<4;cfg.inputs[i].source=i+3;}
    Arbitration rx(cfg);rx.setAutomatic(true,0);
    ProgramCoordinator co;ProgramFeedback f{};
    f.program=3;f.synchronized=f.valid=f.keyValid=f.keyOn=true;f.keyIdleId=serial;f.generation=1;
    f.clipReady=true;
    TxGuard guard;guard.arm(0);Rig rig;Overlay job(rig.k);
    rig.update(block("PrgI",{0,0,0,3}));
    for(unsigned now=0;now<=600;now+=20){
      rx.sample({now<100||now>=300,now>=40,false,false,false,false},now);
      if(now==80) {assert(job.start(pulse,1,now));rig.expect(block("CKOn",{0,1,1,0}));}
      if(now==120){
        rig.now=115;rig.ack(1);rig.update(tally(2,1));
        if(!serial)rig.ack(2);
        rig.update(block("PrgI",{0,0,0,4}));f.program=4;
      }
      f.inFlight=serial?0:rig.k.routingPending();
      assert(!co.observe(f,rx.automatic(),true).external);
      auto decision=co.route(f,rx.selection(),cfg.policy,now);
      if(now==100){
        assert(job.busy() && rig.udp.pendingCommands()==1 && !f.inFlight);
        assert(decision.action==ProgramAction::Request && decision.source==4);
        if(!serial)assert(rig.udp.setProgram(4,now));
        co.recordAttempt(4,true,now);
      } else assert(decision.action==ProgramAction::None);
      guard.renew(now,co.requestPtt(),co.idleRemaining(now));
      job.tick(now,true,false);
      assert(rx.automatic() && guard.requested && guard.armed && !guard.fault);
      if(now>=100)assert(rx.selection().source==4);
    }
    assert(job.busy() && f.program==4);
    guard.check(1100);assert(!guard.armed && guard.fault);
  }
  puts("PASS: overlay-only packets, 8 pads, mask validation, triggers, timeout, session loss, end timer, Ethernet and Hybrid RX handoff with pending overlay, watchdog");
}

int main(){
  testOverlays();
  for (uint8_t id=1;id<=4;++id){
    Rig cut;
    assert(cut.ask(Op::Cut,id,1,0)==Result::Accepted);
    cut.expect(block("CKOn",{0,uint8_t(id-1),1,0}));
    cut.ack(1);cut.k.tick(cut.now,true);
    assert(cut.k.air(id)==0 && cut.k.busy());
    cut.update(tally(id,1));cut.k.tick(cut.now,true);
    assert(cut.k.air(id)==1&&!cut.k.busy());
    for(uint8_t n=1;n<=4;++n) assert(cut.k.air(n)==(n==id));
    assert(cut.ask(Op::Fill,id,3010,id+1)==Result::Accepted);
    cut.expect(block("CKeF",{0,uint8_t(id-1),11,194}));
    cut.ack(2);cut.update(source(id,3010));cut.k.tick(cut.now,true);
    assert(cut.k.fill(id)==3010 && !cut.k.busy());
    for (int desired:{0,1}) {
      Rig r;
      r.update(tally(id,1-desired)); r.prepare(id,desired); r.run(id);
      r.update(tally(id,desired)); r.k.tick(r.now,true);assert(!r.udp.pendingCommands());
      r.update(block("TrPs",Bytes(8)));r.k.tick(r.now,true);r.restored(3);
      assert(!*r.k.error() && r.k.air(id)==desired);
      assert(r.udp.state().program==1&&r.udp.state().preview==2);
    }
  }
  Rig a;
  auto mainBus=a.udp.state();
  assert(a.k.sameBuses(mainBus));
  mainBus.preview++;
  assert(!a.k.sameBuses(mainBus));
  mainBus=a.udp.state();mainBus.program++;
  assert(!a.k.sameBuses(mainBus));
  mainBus=a.udp.state();mainBus.previewValid=false;
  assert(!a.k.sameBuses(mainBus));
  for(unsigned id:{0,5,255}) assert(a.ask(Op::Fade,id,1,0)==Result::Invalid);
  assert(a.ask(Op::Fade,1,1,0,13)==Result::Invalid);
  assert(a.ask(Op::Fill,1,10010,2)==Result::Invalid);
  assert(a.ask(Op::Fade,1,0,1)==Result::Unavailable);
  assert(a.k.start(Op::Fade,1,1,0,8,10,a.now,true)==Result::Unavailable);
  assert(a.k.start(Op::Fade,1,1,0,8,1,a.now,false)==Result::Unavailable);
  assert(!a.udp.pendingCommands());
  for (auto bad : {block("TrPr",{0,1,0,0}),block("DskP",{1,1,0,0}),block("DskP",{0,1,0,0}),
                   block("TrPs",{0,1,0,0,0,0,0,0}),block("FtbS",{0,1,0,0}),
                   block("DskS",{0,1,1,0,0,0,0,0})}) {
    Rig r;r.update(bad);assert(r.ask(Op::Fade,1,1,0)==Result::Unavailable);
  }
  Rig changed;changed.prepare(3);changed.update(transition(0,1,8));
  changed.k.tick(changed.now+905,true);assert(!changed.k.busy()&&*changed.k.error()&&!changed.udp.pendingCommands());
  Rig cancel;cancel.prepare(2);cancel.k.tick(cancel.now,false);cancel.restored(2);
  assert(*cancel.k.error());
  Rig lost;lost.prepare(4);lost.k.tick(lost.now+1000,true);
  assert(!lost.k.live(lost.now+1000)&&!lost.k.busy()&&!lost.udp.pendingCommands());
  Rig restart;restart.prepare(1);initialize(restart.udp,20);
  restart.k.tick(25,true);assert(!restart.k.busy()&&!restart.udp.pendingCommands());
  assert(restart.k.air(1)==Production::unknown);
  restart.update(source(1,2)); // A fill alone does not establish tally.
  assert(restart.ask(Op::Fill,1,3,2)==Result::Unavailable);
  Rig skip;skip.prepare(1);skip.update(tally(1,1));skip.k.tick(skip.now,true);skip.restored(2);
  assert(*skip.k.error());
  for(auto field:{"uskAir","uskFill","uskKey","chromaHue","patternSize","flyTo"}) assert(Production::isUpstream(field));
  for(auto field:{"uskFake","dskFill","macro","layers","style","position","aux"}) assert(!Production::isUpstream(field));

  // The independent GVG feedback may show a busy M/E during the short MIX.
  // Receiver priority changes at once. Program takes the waiting lock on
  // the first available pass. The watchdog lease never drops or restarts.
  using namespace datv;
  ArbitrationConfig cfg;
  cfg.policy=MultiPolicy::W6cx;cfg.acquireMs=cfg.releaseMs=0;
  for(unsigned i=0;i<6;i++){cfg.inputs[i].enabled=i<4;cfg.inputs[i].source=i+3;}
  Arbitration rx(cfg);rx.setAutomatic(true,0);
  ProgramCoordinator co;
  ProgramFeedback f{};
  f.program=3;f.synchronized=f.valid=f.keyValid=f.keyOn=f.keyIdleId=true;f.generation=1;
  TxGuard tx;tx.arm(0);
  Rig mix;
  for(unsigned now=0;now<=400;now+=20){
    rx.sample({now<100||now>=320,now>=40,false,false,false,false},now);
    if(now==60){mix.prepare(4);mix.run(4);}
    f.inTransition=now>=80&&now<280;
    if(now==280){mix.update(tally(4,1));mix.update(block("TrPs",Bytes(8)));mix.k.tick(mix.now,false);mix.restored(3);}
    if(now==300)f.program=4;
    auto observation=co.observe(f,rx.automatic(),true);assert(!observation.external);
    auto decision=co.route(f,rx.selection(),cfg.policy,now);
    if(now==280){assert(decision.action==ProgramAction::Request&&decision.source==4);co.recordAttempt(4,true,now);}
    else assert(decision.action==ProgramAction::None);
    tx.renew(now,co.requestPtt(),co.idleRemaining(now));
    assert(rx.automatic()&&tx.requested&&tx.armed&&!tx.fault);
    if(now>=100)assert(rx.selection().source==4);
  }
  tx.check(900);assert(tx.fault&&!tx.armed); // overlay protection never bypasses the watchdog
  puts("PASS: four independent upstream keys, solo fades both ways, guarded restore, stale links, RX handoff under fade, Auto and PTT");
}
