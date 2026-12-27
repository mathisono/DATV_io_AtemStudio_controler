#include "ReceiverDesk.h"
#include "TxGuard.h"
#include "Arbitration.h"
#include "session_fixture.h"
#include <algorithm>
#include <initializer_list>
using namespace datv;
struct Rig {
  ReceiverDesk desk;
  RxStart opener;
  Locks locks;
  void scan(uint32_t t, std::initializer_list<int> ids) {
    locks={};
    for(auto i:ids) locks.add(i);
    desk.tick(t,locks,opener.sample(locks));
  }
  void picture(unsigned pgm,unsigned preview,unsigned mask,bool dsk){
    auto v=desk.target;
    assert(v.pgm==pgm&&v.pvw==preview&&v.keys==mask&&v.dsk==dsk);
    assert(!dsk||(v.pgm>=1&&v.pgm<=6));
  }
};
static void orderAndMasks(){
  // Exercise the actual debouncer and FIFO and the M profile in tandem.
  // Each of the 720 permutations is tested at every prefix and on release.
  std::array<unsigned,6> ids{1,2,3,4,5,6};
  unsigned permutations=0;
  do {
    ArbitrationConfig cfg;
    cfg.policy=MultiPolicy::W6cx;
    cfg.acquireMs=cfg.releaseMs=50;
    for(unsigned i=0;i<6;++i){cfg.inputs[i].source=i+1;cfg.inputs[i].activeHigh=false;}
    Arbitration ar(cfg);
    uint32_t now=0xffffff00u;
    std::array<bool,kInputCount> high{true,true,true,true,true,true};
    ar.sample(high,now);
    ar.setAutomatic(true,now);
    Rig r;
    auto sample=[&](unsigned n){
      r.locks={};
      for(unsigned i=0;i<n;++i) {
        assert(ar.qualifiedOrder(i)==ids[i]);
        r.locks.add(ar.qualifiedOrder(i));
      }
      assert(ar.qualifiedOrder(n)==0);
      r.desk.tick(now,r.locks,r.opener.sample(r.locks));
      const bool permitted=ids[0]==3 || ids[0]==1;
      if(!permitted || !n)r.picture(3010,0,0,false);
      else if(n>1) {
        const bool rx=r.locks.has(3),pi=r.locks.has(1);
        r.picture(7,rx&&pi?1:ids[n-1],rx?1:4,false);
      } else if(ids[0]==1) r.picture(1,0,0,true);
      if(!permitted)assert(!r.desk.request(now));
    };
    for(unsigned i=0;i<6;++i){
      high[ids[i]-1]=false;
      ar.sample(high,now);ar.sample(high,now+49);
      assert(!ar.inputs()[ids[i]-1].locked);
      now+=50;ar.sample(high,now);sample(i+1);now+=10;
      if(i==0&&ids[0]==3)r.picture(3,0,0,true);
    }
    for(unsigned i=6;i>0;--i){
      high[ids[i-1]-1]=true;
      ar.sample(high,now);ar.sample(high,now+49);
      assert(ar.inputs()[ids[i-1]-1].locked);
      now+=50;ar.sample(high,now);sample(i-1);now+=10;
      if(i==2&&ids[0]==3)r.picture(7,3,9,false);
    }
    ++permutations;
  }while(std::next_permutation(ids.begin(),ids.end()));
  assert(permutations==720);
  for(unsigned mask=0;mask<64;mask++){
    Rig r;
    for(unsigned i=0;i<6;++i) if(mask&(1u<<i))r.locks.add(i+1);
    r.desk.tick(0,r.locks,r.opener.sample(r.locks));
    assert(r.desk.request(0)==(mask==4 || mask==1));
  }
  Rig r;
  r.scan(0,{5});r.scan(100,{5,3});r.scan(200,{3});
  r.picture(3010,0,0,false);assert(!r.desk.request(200));
  r.scan(300,{});r.scan(400,{3});r.picture(3,0,0,true);
  r.scan(500,{3,4,1});r.picture(7,1,1,false);
  r.scan(600,{4,1});r.picture(7,1,4,false);
  r.scan(700,{4,1,3});r.picture(7,1,1,false);
  r.scan(800,{4});r.picture(4,0,0,true);
  r.scan(900,{2});r.picture(3010,0,0,false); // No shared contact
  assert(r.desk.txLeft(900)==120000);
  r.scan(1000,{});r.scan(1100,{1});r.picture(1,0,0,true);
  assert(!r.desk.txLeft(1100));
  r.scan(1200,{1,4});r.picture(7,4,4,false);
  r.scan(1300,{1,4,3});r.picture(7,1,1,false);
  r.scan(1400,{1,4,3,6});r.picture(7,1,1,false);
  r.scan(1500,{1});r.picture(1,0,0,true);assert(!r.desk.returnLeft(1500));
  r.scan(1600,{1,3});r.picture(7,1,1,false);
  r.scan(1700,{3});r.picture(7,3,9,false);
  r.scan(1800,{3,1});r.picture(7,1,1,false);
  r.scan(1900,{1});r.picture(1,0,0,true);
  r.scan(2000,{});r.scan(2010,{1,3});r.picture(3010,0,0,false);
  r.scan(2050,{1});r.picture(3010,0,0,false);
}
static void deadlines(){
  const uint32_t t=0xffffff00u;
  Rig r;
  r.scan(t-4,{});r.picture(3010,0,0,false);assert(!r.desk.request(t-4));
  r.scan(t-3,{3});r.scan(t-2,{3,4});r.scan(t-1,{3,4,6});
  r.scan(t,{3});r.picture(7,3,9,false);
  assert(r.desk.returnLeft(t)==60000&&!r.desk.txLeft(t));
  r.scan(t+59999,{3});assert(r.desk.returnLeft(t+59999)==1);
  Rig resumed=r;
  resumed.scan(t+59999,{3,1});resumed.picture(7,1,1,false);
  assert(!resumed.desk.returnLeft(t+59999));
  resumed.scan(t+60001,{3,1});resumed.picture(7,1,1,false);
  resumed.scan(t+60002,{3});assert(resumed.desk.returnLeft(t+60002)==60000);
  resumed.scan(t+60003,{});resumed.picture(3010,0,0,false);
  assert(!resumed.desk.returnLeft(t+60003)&&resumed.desk.txLeft(t+60003)==120000);
  r.scan(t+60000,{3});r.picture(3,0,0,true);
  assert(!r.desk.returnLeft(t+60000));
  r.scan(t+60001,{3});r.picture(3,0,0,true);
  // Exercise the lease through wrap and the full idle period.
  r={};r.scan(t-1,{3});r.scan(t,{});
  r.picture(3010,0,0,false);assert(r.desk.txLeft(t)==120000);
  TxGuard guard;guard.arm(t-1);guard.renew(t-1,true,0);
  for(unsigned i=0;i<120000;i+=10){
    r.scan(t+i,{});
    guard.renew(t+i,r.desk.request(t+i),r.desk.txLeft(t+i));
    assert(guard.requested&&guard.armed&&!guard.fault);
  }
  resumed=r;
  resumed.scan(t+119999,{3});resumed.picture(3,0,0,true);
  assert(!resumed.desk.txLeft(t+119999)&&resumed.desk.request(t+119999));
  resumed=r;resumed.scan(t+119999,{1});resumed.picture(1,0,0,true);assert(!resumed.desk.txLeft(t+119999));
  r.scan(t+119999,{4});r.picture(3010,0,0,false);
  assert(r.desk.txLeft(t+119999)==1);
  r.scan(t+120000,{4});
  guard.renew(t+120000,r.desk.request(t+120000),r.desk.txLeft(t+120000));
  assert(!r.desk.request(t+120000)&&!guard.armed&&!guard.requested&&!guard.fault);
  r.scan(t+120010,{});r.scan(t+120020,{3});guard.renew(t+120020,true,0);
  assert(!guard.armed&&!guard.requested);
}
static void wireAndTally(){
  Wire wire;atem::Session session(&Wire::send,&wire);
  initialize(session);
  assert(!session.state().mp1Selected);
  receive(session,packet(atem::AckRequest,0x8001,2,block("MPCE",{0,1,4,0})),10);
  assert(session.state().mp1Selected&&session.setProgram(3010,11));
  auto cmd=wire.sent.back();
  assert(!memcmp(cmd.data()+16,"CPgI",4));
  assert(atem::read16(cmd.data()+22)==3010);
  assert(session.state().program!=3010);
  receive(session,packet(atem::AckRequest,0x8001,3,block("PrgI",{0,0,11,194})),12);
  assert(session.state().program==3010);
  hello(session,25);assert(!session.state().mp1Selected);

  using D=DeskDrive;
  Picture v{3,6,0,true},target{7,4,1,false};
  D drive;
  Rig r;
  r.scan(0,{3});r.scan(1,{3,4});
  assert(drive.next(1,3,true,true,v,target)==D::Dsk);
  assert(!drive.permit(r.desk,1));
  assert(drive.next(100,3,true,true,v,target)==D::Wait);
  v.dsk=false;
  assert(drive.next(101,3,true,true,v,target)==D::Pvw);
  v.pvw=4;
  assert(drive.next(102,3,true,true,v,target)==D::Pgm);
  assert(drive.next(103,3,false,true,v,target)==D::Wait);
  D stale=drive;
  assert(stale.next(1602,3,true,true,v,target)==D::Failed);
  v.pgm=7;
  assert(drive.next(104,3,true,true,v,target)==D::Keys);
  v.keys=1;
  assert(drive.next(105,3,true,true,v,target)==D::Done);
  drive.confirmed(r.desk);
  assert(drive.permit(r.desk,105));
  target={3,0,0,true};
  assert(drive.next(106,3,true,true,v,target)==D::Keys);
  v.keys=0;
  assert(drive.next(107,3,true,true,v,target)==D::Pgm);
  assert(drive.next(108,3,true,true,v,target)==D::Wait);
  v.pgm=3;
  assert(drive.next(109,3,true,true,v,target)==D::Dsk);
  v.dsk=true;
  assert(drive.next(110,3,true,true,v,target)==D::Done);
  r.scan(111,{});
  assert(drive.permit(r.desk,120110)&&!drive.permit(r.desk,120111));
  assert(drive.next(112,4,true,true,v,target)==D::Failed);
  v.pgm=2;
  assert(drive.next(113,3,true,true,v,target)==D::External);
}
int main(){
  orderAndMasks();deadlines();wireAndTally();
  puts("Rev M passed: 720 contact orders, 64 simultaneous masks, RX1/PC1 gate, PC1 Preview priority, KEY 1/3/4, DSK sequencing, 60 s return, immediate MP1, 120 s PTT, wrap and feedback.");
}
