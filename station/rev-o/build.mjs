// W6CX wiring, Revision O. Standalone drawing source, Node 18+.
// Run from this directory with node build.mjs to regenerate the PDF and CSV.
// Run node build.mjs --svg to also export individual editable vector sheets.
import { writeFileSync, mkdirSync } from "node:fs";
import { fileURLToPath } from "node:url";
import { join } from "node:path";
const dir=fileURLToPath(new URL(".",import.meta.url));
const files={};
const store=(k,v)=>{files[k]=v};
const load=k=>files[k];
const text=(s)=>console.log(s);
const navy='102F46',blue='155F9C',teal='007468',amber='98490C',grey='456076',red='994231',mid='C8D7E0',ice='EFF4F7',white='FFFFFF',ink='153044',light='98BBCD',ora='FFEED9',sky='E6F2FA',mint='E3F4F1';
const colors={[blue]:sky,[teal]:mint,[amber]:ora,[grey]:ice,[navy]:ice,[red]:'FBECE7'};
let pgs=[],p=null,notes=[],warnings=[],BOM=[],check=[];
const width=(s,sz,b=false)=>[...String(s)].reduce((v,c)=>v+(/\s/.test(c)?0.278:/[ilI\.,:'!\|\[\]]/.test(c)?.25:/[tfr\-\/\(\)]/.test(c)?.34:/[WM%@Ω→←↑↓]/.test(c)?.91:/[0-9]/.test(c)?.56:/[A-Z]/.test(c)?.68:/[mw]/.test(c)?.8:/[jsz]/.test(c)?.46:.548),0)*sz*(b?1.048:1);
const wrap=(s,w,z,b)=>String(s).split('\n').map(a=>{let r=[],l='';for(let word of a.split(' ')){if(l&&width(l+' '+word,z,b)>w*.986){r.push(l);l=word}else l+=(l?' ':'')+word}r.push(l);return r.join('\n')}).join('\n');
const add=(o)=>{p.a.push(o);return o};
function rect(x,y,w,h,fill){add({k:'r',x,y,w,h,fill})}
function line(x,y,X,Y,col=mid,sz=1,arr=false,dash=false){add({k:'l',x,y,X,Y,col,sz,arr,dash})}
function tx(s,x,y,w,h,z=10,c=ink,b=false,align='l',format='one',link=''){
 s=String(s);if(!s)return;let orig=z, txt; do{txt=format=='wrap'?wrap(s,w,z,b):s;
 let a=txt.split('\n');if(a.length*z*1.177<=h+.3&&a.every(v=>width(v,z,b)<=w*0.992))break;z-=.12;}while(z>5);
 z=Math.round(z*100)/100;if(z<orig*.87||z<7.2)warnings.push([p.id,s.slice(0,48),z,orig]);
 return add({k:'t',s:txt,x,y,w,h,z,c,b,align,link});
}
const block=(x,y,w,h,t,d='',col=blue,sz=11.8,dsz=9.2)=>{
rect(x,y,w,h,colors[col]||ice);rect(x,y,3,h,col);
if(d){tx(t,x+9,y+4,w-16,sz*1.28,sz,col,true);tx(d,x+9,y+5+sz*1.28,w-16,h-sz*1.28-9,dsz,ink,false,'l','wrap')}
else tx(t,x+7,y+1,w-12,h-2,sz,col,true,'c','wrap')
};
const go=(x,y,X,txt='',col=blue,dash=false)=>{line(x,y,X,y,col,1.6,true,dash);if(txt)tx(txt,x,y-15,X-x,12,8.5,col,true,'c')};
const down=(x,y,Y,col=blue,dash=false)=>line(x,y,x,Y,col,1.6,true,dash);
const leg=(t,x,y,w,c=grey)=>tx(t,x,y,w,13,8.7,c,true);
function page(id,sec,title,sub,foot,accent=teal){
 p={id,sec,a:[],title,accent};pgs.push(p);
 rect(0,0,720,23,navy);rect(0,23,720,2.7,accent);
 tx('W6CX    /    DATV   ENGINEERING',21,2,211,19,9.3,white,true);
 tx(sec.toUpperCase(),236,2,250,19,8.6,'D4E9F2',true,'c');
 tx('REV  O      /      28 DEC 2026      /      '+id,490,2,209,19,9,white,true,'r');
 tx(title,21,32,678,29,21,navy,true);tx(sub,22,62,676,17,10.4,grey);
 line(22,380,698,380,mid,.8);tx(foot,22,384,621,15,8.3,grey);tx('O  /  '+id,643,384,55,15,8.8,accent,true,'r');
}
const band=(t,y=347,c=teal,h=25)=>{rect(22,y,676,h,colors[c]);rect(22,y,3,h,c);tx(t,32,y+1,658,h-2,9.5,c,true,'l','wrap')};
function tab(x,y,ws,head,rows,rh=23,sz=9.55,hh=19,highlight=0,acc=teal){
let wide=ws.reduce((a,b)=>a+b,0);
let row=(cells,r,h)=>{let xx=x;rect(x,y,wide,h,r<0?navy:r%2?white:ice);
if(cells.length!==ws.length)throw Error(p.id);
cells.forEach((v,i)=>{let hi=highlight==i&&r>=0;
let col=r<0?white:hi?acc:ink;let ob=typeof v=='object'?v:{s:v};
tx(ob.s,xx+6,y+1,ws[i]-12,h-2,ob.sz||(r<0?8.35:sz),ob.col||col,ob.b??(hi||r<0),ob.a||'l',r<0?'one':'wrap',ob.link||'');xx+=ws[i]});
y+=h};
row(head,-1,hh);rows.forEach((v,i)=>row(v,i,Array.isArray(rh)?rh[i]:rh));line(x,y,x+wide,y,mid,.65);return y
}
const tbl=(...args)=>tab(22,86,...args);
const tw=(t,s,x,y,w,h,co=teal)=>{leg(t,x,y,w,co);tx(s,x,y+15,w,h-15,9.35,ink,false,'l','wrap')};
const via=(pnts,c=teal,d=false,ar=true)=>{for(let i=1;i<pnts.length;i++)line(...pnts[i-1],...pnts[i],c,1.45,ar&&i==pnts.length-1,d)};
const svgId=(id)=>'W6CX_RevO_'+id;
const end=()=>{for(let q of pgs){let b=q.a.filter(e=>e.k=='t');for(let a of b)for(let j of b)if(a!==j&&a.x<j.x+j.w-.5&&j.x<a.x+a.w-.5&&a.y<j.y+j.h-.5&&j.y<a.y+a.h-.5)check.push([q.id,a.s.slice(0,16),j.s.slice(0,16)]);
for(let e of q.a){if(e.x<0||e.y<0||(e.X??(e.w+e.x))>720.5||(e.Y??(e.h+e.y))>405.5)throw Error('bounds '+q.id+JSON.stringify(e))}}
store('artO',pgs);store('Oerrors',warnings);store('Obom',BOM);store('Ocheck',check);text([pgs.length,warnings.length,check.length,BOM.length]);if(warnings.length)text(warnings.slice(0,9));if(check.length)text(check.slice(0,6))};

page('01','System overview','W6CX DATV wiring and bill of materials','Revision O separates the station sending video from the repeater receiving it. RF is the only link between sites.','Revision N sheets 01 and 07 are superseded. The controller logic is unchanged. All checks in this set are off air.',blue);
leg('01     REMOTE DATV TRANSMITTING STATION',22,87,399,blue);
leg('02     W6CX DATV REPEATER SITE',425,87,273,teal);
block(22,109,126,67,'Station source','LattePanda + ASI\nor local HD-SDI',blue);
block(178,109,146,67,'One modulator','A   PSM-3600\nB   Ellipse 2000',blue);
block(425,109,119,67,'ProView RX','Decode and check\nprogram validity',teal);
block(575,109,123,67,'ATEM M/E 1','Select Program\nfor the site encoder',teal);
go(148,142,177);go(324,142,424,'RF uplink',amber);go(544,142,574,'SDI',teal);
tx('Via station PA, filter and antenna',325,148,99,27,8,amber,true,'c','wrap');
line(22,194,698,194,mid,1);
let nav=[['02 – 04','Remote station','Choose the PSM or Ellipse route. Match the cable and test the feed.'],['05 – 07','Repeater wiring','Land the SDI, HDMI, contact and Ethernet connections at W6CX.'],['08 – 11','Control logic','Follow mode changes, switching, keyers, idle timers and PTT interlocks.'],['12 – 14','Interfaces','Check PC1, future PC2, Diablo actions and the parked RS-422 harness.'],['15 – 18','Bills of materials','Count one remote build and the separate repeater equipment.'],['19 – 21','Commissioning','Record off-air checks at each station. See sources on 21.'],['22 – 27','Modulator plan','Configure PSM or Ellipse feedback and record verified readbacks.']];
tab(22,207,[88,152,436],['SHEETS','SECTION','FIELD USE'],nav,17.35,9.5,17);
band('The repeater output encoder and modulator remain open for selection. Neither remote option is assigned to that rack.',352,teal,22);
page('02','01    /    Remote transmitting station','Remote DATV transmitting station','Build A or B. For B, select one source path. Each line below describes a separate patch configuration.','Blue lines carry video or transport. Amber indicates RF or a path awaiting verification. Do not parallel RF outputs.',blue);
const remote=(y,title,left,l2,viaT,midT,m2,right,r2,ac=blue,dashed=false)=>{
leg(title,22,y,676,ac);y+=16;
block(22,y,152,51,left,l2,ac,11.4,9.15);go(174,y+26,251,viaT,ac,dashed);block(252,y,167,51,midT,m2,ac,11.4,9.15);
go(419,y+26,503,'RF OUT',amber,dashed);block(504,y,194,51,right,r2,grey,11.4,9.1)};
remote(86,'A     /     ENCODE IN DIABLO     •     BASELINE','LattePanda 3 Delta','Diablo → DekTec ASI OUT','T01  ASI','Harmonic PSM-3600','ASI IN A    /    B unused','Station RF chain','One selected output to the local PA, filter and antenna.');
remote(166,'B1     /     REUSE THE SAME ASI CARD     •     CONDITIONAL','LattePanda 3 Delta','Diablo → DekTec ASI OUT','T01  ASI','Harmonic Ellipse 2000','ASI IN    /    verify cascading','Station RF chain','Prove the external service alone can reach the receiver first.',amber,true);
remote(246,'B2     /     USE THE INTERNAL H.264 ENCODER     •     VERIFY HD PERMISSION','Local HD-SDI source','Embedded audio, 1080i59.94','T02  SDI','Harmonic Ellipse 2000','HD/SD-SDI IN','Station RF chain','Use L-BAND OUT. The MONITOR jack is a separate sample.');
band('During checkout, isolate the antenna and PA. Confirm zero DC at the selected RF port and use a rated test load.',335,amber,33);
page('03','01    /    Remote transmitting station','Remote patch list and control boundaries','Cable tags T01–T06 belong to the transmitting station. Select one modulator with RF inhibited before moving a patch.','The LattePanda reference build uses a DTA-2145. Verify the installed card, host interface, power, connector and channel index.',blue);
tbl([65,72,164,168,207],['TAG','BUILD','FROM','TO','PATCH OR CHECK'],[
['T00','A or B1','LattePanda 3 Delta M-key','Powered PCIe adapter → DekTec card','Check free M.2 slot, driver, power rails and mechanical support.'],
['T01','A','DekTec ASI OUT','PSM-3600 ASI IN A','75 Ω coax. Verify A before testing. Leave B open.'],
['T01','B1','Same ASI OUT, repatched','Ellipse ASI IN','75 Ω coax. Confirm cascading and received service on sheet 04.'],
['T02','B2','Local camera or SDI source','Ellipse HD/SD-SDI IN','75 Ω HD-SDI coax. Check audio pair and actual video timing.'],
['T03/4','Local LAN','Host LAN and selected unit management jack','Two separate LAN ports on remote switch','Use the Ellipse MNG jack or PSM management port. Log addressing locally.'],
['T05','All','One selected modulator RF OUT','Rated test load, then approved RF interface','Verify band, level, impedance and DC. No tee, combiner or live hot patch.'],
['T06','All','Remote PA and output filter','Remote antenna feed','Size feedline, protection and filter for the actual uplink. Keep isolated for tests.']
],32,9.5,18,0,blue);
band('The remote operator controls this transmitter locally. No remote PTT or LockAlert line goes to W6CX IN2, OUT1 or J7.',342,blue,27);
page('04','01    /    Remote transmitting station','Modulator selection and ASI acceptance','The PSM and Ellipse are alternative transmitters. Check the selected signal at a separate receiver before accepting a route.','Harmonic Ellipse 1000/2000 guide §§3.5.2, 8.2 and 10.2.7. The operator reports DVB-S2. Check other permissions on the installed unit.',blue);
block(22,86,201,60,'A    PSM-3600','Check ASI IN A rate and service. Record configured input separately from observed program.',blue);
block(258,86,204,60,'B1    Ellipse ASI','Check Unit → Permissions for Cascading. Verify ASI input rate and activation.',amber);
block(496,86,202,60,'B2    Ellipse HD-SDI','Check H.264 HD permission. Set 1080i59.94 and embedded audio. Disable test pattern.',blue);
down(122,146,169,blue);down(360,146,169,amber,true);down(598,146,169,blue);
block(22,170,676,30,'With the carrier inhibited, check the intended service, audio, video and transport rate.', '',navy,10.6);
down(360,200,217,grey);
block(22,218,676,33,'Under an approved isolated test, does the receiver decode only the intended program?', '',navy,11.2);
down(173,251,270,teal);down(540,251,270,amber);
block(22,271,327,52,'YES     Record the route','Log service ID, audio, frequency, symbol rate and FEC. Confirm shutdown at the load.',teal,10.8);
block(369,271,329,52,'NO     Hold the route out of service','Keep RF off. B1 needs proof of external-only operation. Use A or a qualified B2 path if needed.',amber,10.8);
band('Ellipse L-BAND OUT may carry 24 V. Set Remote Power 24 VDC and in-band 10 MHz off. Verify zero DC before attaching equipment.',334,red,34);

page('05','02    /    W6CX repeater site','W6CX DATV repeater site','Incoming RF reaches a ProView receiver. Its decoder sends SDI video to the ATEM and a separate contact reports ready to U1.','ATEM 1 M/E Production Studio 4K. Site PC2 is a separate planned Intel source. The remote LattePanda has no wired path to this desk.');
block(22,89,151,45,'PC1    Raspberry Pi 4','K3 ready to IN1',blue);
block(22,146,151,46,'PC2    Intel + Diablo','Future SDI and TCP only',grey);
block(22,207,151,59,'RX1 – RX4    ProView','Site RF inputs to decoders\nG01–04 ready contacts',blue);
block(254,89,186,177,'ATEM    M/E 1','',teal);p.a.pop();tx('ATEM    /    M/E 1',266,96,161,16,12.4,teal,true);
let ports=['1     PC1, HDMI selected','2     PC2, future SDI','3     RX1           4     RX2','5     RX3           6     RX4','7     Multi View return','LAN     ATEM control'];
ports.forEach((t,i)=>{tx(t,266,117+23*i,163,17,10.3,navy,i==4);if(i<5)line(266,137+23*i,427,137+23*i,'B5D6D0',.55)});
go(173,113,253,'H01 HDMI');go(173,170,253,'D07 SDI',grey,true);go(173,232,253,'V01–04');
block(515,89,183,50,'Site encoder','VPG   /   HD-SDI Program\nModel and interface open',teal);
go(440,113,514,'VPG SDI',teal);
down(606,139,156,teal,true);
block(515,157,183,47,'Site modulator','Select separately at W6CX',teal);
down(606,204,220,teal,true);
block(515,221,183,45,'Site RF chain','PA, filter, feedline, antenna',teal);
via([[97,266],[97,296]],grey);
block(22,297,208,42,'U1    Waveshare controller','IN1, IN3–6, IN8 and wired LAN',grey,10.9,8.9);
via([[230,317],[287,317],[287,267]],teal);
tx('E01 / E02',294,276,76,14,8.6,teal,true);
block(395,297,303,42,'K1 + K2    Independent series contacts','OUT1 request ends at J7 for continuity tests only.',amber,10.9,8.9);
via([[180,339],[180,344],[365,344],[365,318],[394,318]],amber);tx('OUT1',303,324,55,12,8.7,amber,true,'c');
band('V07 remains local. Patch ATEM SDI Multi View OUT back to SDI IN 7. See the loopback and audio checks on sheet 09.',350,teal,22);
page('06','02    /    W6CX repeater site','Video and control patch list','Set the ATEM to 1080i59.94. Select 1080i @ 29.97 on equipped ProView 7100 cards. Confirm actual timing with a live source.','Receiver settings specify 29.97 frames or 59.94 fields per second. Rate and resolution mismatches still require a bench test.');
tbl([83,161,169,263],['CABLE','SOURCE','DESTINATION','TERMINATION AND PURPOSE'],[
['H01','Pi 4 micro-HDMI OUT','ATEM HDMI input 1','Micro-HDMI to HDMI-A. Select HDMI for input 1.'],
['D07','Site PC2 DTA-2178 P7','ATEM SDI input 2','Future 75 Ω micro-BNC to BNC. Verify variant and playout.'],
...Array.from({length:4},(_,i)=>['V0'+(i+1),'RX'+(i+1)+' decoder SDI OUT','ATEM SDI input '+(i+3),'75 Ω BNC to BNC. Pair with G0'+(i+1)+' on IN'+(i+3)+'.']),
['V07','ATEM SDI Multi View OUT','Same ATEM SDI IN 7','75 Ω BNC jumper. Verify lock and mute input 7 audio.'],
['VPG','ATEM Program SDI OUT','Site encoder SDI IN','Allow one 75 Ω run. Confirm destination and audio.'],
['E01 / E02','PoE switch / control LAN','U1 W5500 / ATEM LAN','Two Ethernet leads. PoE to U1. ATEM powered separately.'],
['E03 / E04','Site control switch','Operator / future PC2','One per host. Use an isolated trusted LAN.'],
['E05–08','Optional management LAN','RX1–4 management ports','Four optional leads for receiver status and configuration.']
],21.4,9.1,18);
band('SDI 7 carries video. IN7 remains spare. The proposed DTA port 7 feeds SDI 2. Reserve the legacy serial cable for isolated tests.',348,teal,25);
page('07','02    /    W6CX repeater site','Dry contacts and receiver harnesses','Remove PoE and field power before wiring. Verify connector type and molded pin numbers on every receiver.','Reference variants from Revision N sheets 05 and 06. Use the GPI socket. Test continuity with the contacts disconnected from U1.');
block(22,86,169,58,'ProView 7100    HD-15','Relay 1   /   COM pin 1\nNormally open pin 11',blue,11.2);
block(207,86,166,58,'ProView 7000    DE-9','Relay 1   /   COM pin 6\nNormally open pin 2',grey,11.2);
block(391,86,307,58,'U1    DIGITAL IN terminal order','COM    GND    8    7    6    5    4    3    2    1\nLeave DI COM, IN2 and IN7 open. Check case legend.',teal,11.2);
let ins=[['K3   PC1','GP1','IN1','GPIO4','HDMI 1'],['RX1   J1','G01','IN3','GPIO6','SDI 3'],['RX2   J2','G02','IN4','GPIO7','SDI 4'],['RX3   J3','G03','IN5','GPIO8','SDI 5'],['RX4   J4','G04','IN6','GPIO9','SDI 6'],['SW1   mode','B01','IN8','GPIO11','Maintained']];
tx('TB1',22,155,48,12,9,teal,true);tx('RETURN',75,155,75,12,8.4,grey,true);tx('CONTACT',155,155,82,12,8.4,grey,true);tx('PAIR',299,155,54,12,8.4,grey,true);tx('U1 INPUT',387,155,76,12,8.4,grey,true);tx('S3',470,155,56,12,8.4,grey,true);tx('SOURCE',565,155,110,12,8.4,grey,true);
line(39,181,39,321,teal,1.55);
ins.forEach(([d,g,i,f,a],j)=>{let y=182+j*24;line(39,y,142,y,teal,1.25);rect(36.7,y-2.4,4.7,4.7,teal);rect(81,y-7,34,14,white);tx(j==5?'C':'COM',81,y-7,34,14,8.2,teal,true,'c');
rect(142,y-9,111,18,ice);tx(d,147,y-9,70,18,9.6,ink,true);tx(j==5?'SW':'NO',220,y-9,30,18,8.6,blue,true,'c');
line(253,y,382,y,blue,1.15,true);rect(292,y-7,41,14,white);tx(g,292,y-7,41,14,8.8,blue,true,'c');rect(383,y-9,315,18,mint);
tx(i,391,y-9,64,18,9.6,teal,true);tx(f,470,y-9,72,18,9.4,ink);tx(a,565,y-9,120,18,9.4,ink)});
tx('DI GND',48,314,64,14,8.5,teal,true);line(39,321,47,321,teal,1.5);tx('One input return bus via TB1. Keep Pi logic ground and output DC off this bus.',137,313,558,16,9.3,grey);
band('Meter each relay on good video, loss of decode and loss of power. Require closure only while ready. Correct inverted alarm logic before use.',335,amber,34);

page('08','02    /    Control logic','Auto, Manual and the PTT watchdog','Boot into Auto video after fresh ATEM checks. The maintained switch on IN8 and web desk share one effective mode.','K2 must interrupt an asserted request independently. Establish the trip time and reset procedure with the site engineer before connecting PTT.');
leg('MODE SELECTION     /     TWO COMMAND SOURCES',22,86,360,teal);
block(22,105,160,54,'Power-up','Ignore initial SW1 state.\nOUT1 disarmed.',grey);
block(226,105,193,54,'ATEM checks','Confirm tally, fills and six-source profile over Ethernet.',teal);
block(471,105,227,54,'Auto video','Wait for one eligible starter. The operator arms PTT separately.',teal);
go(182,132,225,'',teal);go(419,132,470,'Pass',teal);
block(22,179,160,54,'IN8    SW1 edge','Closed  →  Auto\nOpen  →  Manual',blue);
block(226,179,193,54,'Latest command wins','Filter switch changes for 50 ms. A web choice holds until changed.',blue);
block(471,179,227,54,'Manual or failed checks','Manual holds the picture and requests release. Check OUT1 after any fault.',amber);
go(182,206,225,'',blue);go(419,206,470,'Man',amber);via([[357,179],[357,160]],teal);
tx('Auto',365,160,46,17,8.1,teal,true);
block(22,251,160,38,'Web    Auto / Manual','',blue,10.6);via([[182,270],[301,270],[301,234]],blue);tx('Web',207,253,49,14,8.2,blue,true);
block(338,251,360,38,'Desk readback','Show SW1 position, effective mode and PTT arm state separately.',grey,10.3,8.9);
tx('ARMED SUPERVISION',22,303,152,16,9.5,red,true);
tx('A 100 ms poll gap or 500 ms heartbeat lapse trips the output guard. Check physical release at J7.',181,299,517,24,9.65,ink,false,'l','wrap');
band('There is no boot selector. IN7 is spare. After a timeout, select Manual and explicitly re-arm under the site procedure.',338,amber,31);
page('09','02    /    Control logic','SDI 7 loopback and automatic switching','Use ATEM Ethernet feedback. Set KEY 1 fill to SDI 3, KEY 3 fill to HDMI 1, KEY 4 artwork and DSK 1 untied. Leave KEY 2 off.','Qualify both edges for 50 ms. Tied or blocked starts require clearing and restarting. Keep manual key and macro commands blocked in Auto.');
block(22,85,201,36,'ATEM SDI Multi View OUT','',blue,10.9);go(223,103,469,'V07    /    75 Ω BNC jumper',blue);block(470,85,228,36,'Same switcher    /    SDI IN 7','',blue,11);
tx('Check loopback timing and the nested Program tile. Mute input 7 and disable audio-follow-video. Convert only if timing requires it.',22,125,676,16,9.3,grey);
tab(22,147,[193,102,127,99,155],['QUALIFIED SOURCES','PROGRAM','PREVIEW','ON AIR','ACTION'],[
['RX1 or PC1 starts alone','That source','Unchanged','DSK 1','Wait for Program tally.'],
['RX1 + PC1, even with others','SDI 7','PC1 / HDMI 1','KEY 1','Pair takes priority.'],
['RX1 + others, PC1 absent','SDI 7','Newest survivor','KEY 1','Fill is SDI 3.'],
['PC1 + others, RX1 absent','SDI 7','Newest survivor','KEY 3','Fill is HDMI 1.'],
['Two or more, no starter left','SDI 7','Newest survivor','None','Existing session only.'],
['Only PC1 remains','HDMI 1','Unchanged','DSK 1','Return immediately.'],
['Only RX1 after Multi View','SDI 7','RX1 / SDI 3','KEY 1 + 4','Start 60 s hold.'],
['RX1 hold expires alone','SDI 3','Unchanged','DSK 1','Clear upstream keys.'],
['One other survivor','That source','Unchanged','DSK 1','Existing session only.'],
['Last qualified lock clears','MP1 fill 3010','Unchanged','None','Start 120 s idle timer.']
],18.3,9.15,18);
band('Only PC1 or RX1 can start alone. RX2–4 and future PC2 can join a running session. DSK 1 is reserved for direct video.',354,teal,20);
page('10','02    /    Control logic','Lock events, KEY 4 and idle release','Follow the active source count after each qualified change. The timing below remains the Revision N controller behavior.','MP1 is immediate on final qualified loss. The 120 s limit applies only during idle. A continuous source requires an independent cutoff.');
block(22,88,156,51,'Waiting in Auto','One eligible starter alone',grey);
block(247,88,187,51,'Direct source','RX1 or PC1 on Program\nDSK 1 after tally',teal);
block(510,88,188,51,'Multi View','SDI 7 with DSK 1 off\nApply the sheet 09 key rules.',blue);
go(178,113,246,'Start',teal);go(434,113,509,'2nd lock',blue);
down(603,139,158,blue);block(510,159,188,30,'One source remains','',blue,10.3);
via([[510,174],[340,174],[340,140]],teal);tx('PC1 or other joiner alone',351,159,152,14,8.5,teal,true,'c');
block(510,211,188,53,'RX1 alone    /    60 s','Keep SDI 7. Preview RX1.\nKEY 1 and KEY 4 on air.',amber);
down(567,189,210,amber);
block(247,211,187,53,'RX1 direct','Take SDI 3 and DSK 1.\nClear KEY 1 and KEY 4.',teal);line(510,237,435,237,teal,1.6,true);
tx('Expiry',438,220,69,14,8.6,teal,true,'c');
block(22,211,156,53,'New lock during hold','Cancel 60 s. Reapply the Multi View key rules.',blue,10.5,9.15);
via([[615,264],[615,278],[103,278],[103,265]],blue);
tx('Any running state with zero sources enters the idle path below.',22,151,217,41,9.9,grey,true,'l','wrap');
block(22,298,156,57,'Last lock lost','Take MP1 immediately.\nClear all overlays.',grey);
block(243,298,186,57,'120 s idle','A new valid starter cancels idle and returns to direct video.',grey);
block(504,298,194,57,'Release and disarm','Drop the PTT request. Video automation can continue.',red);
go(178,326,242,'Now',grey);go(429,326,503,'Expiry',red);
page('11','02    /    Control logic','PTT request and independent cutoff','Keep site PTT unplugged. Power down both PoE and field DC before changing connections. J7 is a continuity test point.','K1 is a protected relay matched to J9. Verify polarity, current and suppression. Do not join DI and DO commons or bypass K2.');
leg('01    OUTPUT POWER    /    U1 DIGITAL OUT ONLY',22,82,676,teal);
block(22,105,139,77,'J9    Field DC','1    Fused positive\n2    DC return',grey);
block(277,105,168,77,'U1    Sinking OUT1','DO COM     positive\nOUT1          coil return\nDO GND     DC return',teal);
block(561,105,137,77,'K1    DC coil','A1    fused positive\nA2    OUT1 sink',teal);
line(161,129,277,129,red,1.5);via([[216,129],[216,99],[539,99],[539,129],[560,129]],red,false,false);rect(213.6,126.6,4.8,4.8,red);
tx('J9.1  +',165,111,46,13,8.2,red,true);tx('DO COM',219,111,56,13,8.2,red,true);
line(161,171,277,171,grey,1.4);tx('J9.2    /    0 V',167,155,102,13,8.2,grey,true,'c');
line(445,151,561,151,teal,1.5);tx('A2     OUT1',449,134,107,13,8.2,teal,true,'c');
tx('TCA9554 P0 / EXIO1 commands the sink. A software pin read cannot confirm the relay contact opened.',22,190,676,18,9.8,ink);
leg('02    ISOLATED DRY LOOP    /    NO CONNECTION TO A MODULATOR',22,220,676,teal);
block(22,243,111,44,'J7.1   REQ','',grey);block(188,243,141,44,'K1    Request','COM → NO',teal,10.5);
block(387,243,149,44,'K2    Permit','NO, energized to permit',amber,10.5,8.95);
block(590,243,108,44,'J7.2   RET','',grey);line(133,265,188,265,grey,1.6);line(329,265,387,265,grey,1.6);line(536,265,590,265,grey,1.6);
tx('Only K1 and K2 closed together may give continuity. With K1 held, force the separate timer or interlock to open K2.',22,298,676,27,10.1,ink,true,'l','wrap');
band('Test release on reset, Manual, power loss and faults. Record the independent trip time and prove the site PTT interface before connection.',336,red,33);

page('12','02    /    PC ready signals','PC1 relay and future PC2 TCP trigger','These two paths are local to the W6CX equipment rack. ASI transmission at the remote station sends no readiness request here.','LockAlert reports readiness. Test actual video separately. No request to this endpoint can arm OUT1 or control the remote carrier.');
leg('01     PC1    /    PHYSICAL GPI    /    ELIGIBLE STARTER',22,87,676,teal);
block(22,106,162,70,'Pi 4 header','11    BCM17, active high\n  6    Logic ground',blue);
block(275,106,164,70,'K3    Buffered relay','3.3 V input and return\nIsolated NO and COM',blue);
block(532,106,166,70,'U1    Input block','NO     → IN1 / GPIO4\nCOM  → TB1 / DI GND',teal);
go(184,127,274,'P01 logic');go(184,160,274,'P02 return');go(439,127,531,'GP1B   NO',teal);go(439,160,531,'GP1A   COM',teal);
tx('Use a default-off driver, rated supply and coil suppression. Never drive the relay coil from BCM17. Keep Pi ground on the logic side.',22,183,676,23,9.5,ink,false,'l','wrap');
leg('02     PC2    /    FUTURE DEKTEC SDI    /    JOIN ONLY',22,215,676,teal);
block(22,235,173,58,'Site PC2    /    Intel','DekTec SDI selected\nVerify picture at SDI 2.',grey);
block(267,235,184,58,'LockAlert    /    TCP 80','PTT On refreshes every 0.9 s.\nPTT Off releases the request.',grey);
block(522,235,176,58,'U1    /    IN2 open','3 s lease, then 50 ms filter.\nOne trusted sender only.',grey);
go(195,264,266,'E04',grey,true);go(451,264,521,'E01',grey,true);
tx('POST /api/pc2-ready       •       X-W6CX-Ready header with private key       •       text/plain body of on or off',22,303,676,22,10,navy,true);
band('Use an isolated LAN. HTTP is unencrypted. A lost lease clears PC2. If it was the last source, MP1 and the 120 s idle timer follow.',335,amber,34);
page('13','02    /    Diablo operator controls','What the Diablo PTT button controls','Save the destination while idle. Check the selected host and start its video source separately before testing the PTT action.','PC2 TCP stays unavailable for ASI. Keep controller keys out of screenshots, presets and logs. Confirm relay release physically.');
tbl([153,197,326],['PTT ACTION','AVAILABILITY','EFFECT AND CHECK'],[
['Local transmitter','Supported local radio route','Uses the selected local TX path and its own interlocks. Keep RF off for wiring tests.'],
['Remote instance','Only after a peer connects and reports its mode','Display the peer’s saved action. Command only that peer. Check loss of the link without a local fallback.'],
['GPIO external logic','Free GPIO and selected polarity','Assert a general external output. Verify the correct pin and inactive state on release.'],
['LockAlert GPIO / PC1','Pi 4 with K3 fitted','Select BCM17 and High. PTT closes K3 to mark HDMI 1 ready. Meter release on E-Stop or PTT Off.'],
['LockAlert TCP / PC2','Future DekTec SDI output selected','Send ready to U1 for SDI 2 only. ASI must never assert PC2. The receiver session must already be active.']
],33,9.65,19);
tw('PC1     /     GPIO ZERO','Check service permissions and pin conflicts. Reboot the Pi. K3 must release. Consider a separate timeout for a stuck GPIO.',22,284,206,58);
tw('PC2     /     SETUP','When supported, obtain the key privately via the U1 USB console. Enter the U1 IP and port 80. Check lease loss with PTT disarmed.',251,284,210,58);
tw('REMOTE     /     PAIRING','Configure the peer first. Pair, check its displayed mode and verify release at the destination before reconnecting equipment.',482,284,216,58);
band('The remote station in sheets 02–04 does not require a paired Diablo instance. Keep each station’s PTT under its own control.',349,teal,24);
page('14','02    /    Legacy harness','RS-422 harness reference','Leave REMOTE disconnected for this build. Ethernet controls Program, Preview, MP1 and keyers. The table retains the legacy GVG test wiring.','Bench reference only. The published PTZ pin directions require a GVG check on the installed ATEM. Never connect two line drivers.',amber);
leg('01     LOGIC SIDE   /   WAVESHARE 23652',22,86,323,grey);
leg('02     ISOLATED SIDE   /   PROPOSED ATEM REMOTE',358,86,339,grey);
tab(22,106,[202,116],['WAVESHARE / POWER','TTL TO RS422 (B)'],[
['UART2 TX, IO1 / GPIO1','RXD'],['UART2 RX, GPIO44','TXD'],['Logic GND','TTL GND'],['Supply return','PWR GND'],['Regulated +3.3 V','VCC']],23,9.55,18,0,grey);
tab(357,106,[75,137,129],['RS-422','BELDEN 9843','ATEM DE-9F'],[
['T+','White / blue','3   RX+'],['T−','Blue / white','8   RX−'],['R+','White / orange','7   TX+'],['R−','Orange / white','2   TX−'],['ISO GND','White / green','4   Signal GND']],23,9.55,18,0,grey);
tw('UART     /     GVG100','38,400 baud, 8 data, odd parity, 1 stop. Pull IO1 up to the S3 3V3 rail with 10 kΩ. Check TXD idle high. Leave GPIO43 and RS-485 A/B free.',22,252,210,78,amber);
tw('CONNECTOR     /     MALE CABLE END','Use molded numbers. The solder side is mirrored. Leave 1, 5, 6 and 9 open. Insulate the spare conductor and keep isolated ground separate from TTL ground.',253,252,211,78,amber);
tw('CLEARANCE     /     V07 INSTALLED','Test the 15.4 mm hood and short 4-40 screws with the BNC fitted. Check jacket clamp, insulation and 120 Ω termination before connecting. Use one logic supply.',484,252,214,78,amber);
band('This harness is optional and parked. Its parts appear separately on sheet 18. Verify pair directions and polarity before driving the port.',338,amber,31);

function bom(site,rows){for(let [id,qty,name,spec,ref] of rows)BOM.push([p.id,site,id,qty,name,spec,ref])}
page('15','03    /    Remote BOM','Remote station bill of materials','Read one quantity column. A uses the PSM. B1 and B2 are alternative ways to use one Ellipse. Quantities are build allowances.','0 means omit. A starred quantity needs verification. RF SET includes only remote equipment. Match all power and RF interfaces before ordering.',blue);
let remoteParts=[
['TX01','1','1','0','LattePanda 3 Delta kit','Diablo host, approved PSU, storage and cooling.'],
['TX02','1*','1*','0','M-key to PCIe adapter kit','Powered slot, cable and restraint. Verify free slot and card fit.'],
['TX03','1*','1*','0','DekTec ASI card','DTA-2145 reference. Identify fitted model and ASI port first.'],
['T01','1','1','0','75 Ω ASI patch','BNC pair for DTA-2145. Match card end if using another card.'],
['TX04','1','0','0','Harmonic PSM-3600','Select ASI A. Verify unit band, output level and operating mode.'],
['TX05','0','1*','1*','Harmonic Ellipse 2000','B1 requires cascading proof. B2 requires HD AVC permission.'],
['TX06','0','0','1','Local HD-SDI source','Camera or local feed with embedded audio.'],
['T02','0','0','1','75 Ω HD-SDI patch','Source to Ellipse HD/SD-SDI IN.'],
['T03/4','2','2','1','Ethernet patch leads','One per managed device. Allow a remote switch or free ports.'],
['TX07','1','1','1','Remote station support kit','Local inhibit, AC distribution and manufacturer power leads.'],
['T05/6','1*','1*','1*','Remote RF set','Patch, PA, filter, protected feedline and antenna for uplink.'],
['TX08','1','1','1','Isolated test set','Rated load, DC check, rated attenuator and test receiver.']
];
tab(22,86,[56,31,31,31,175,352],['REF','A','B1','B2','ITEM','FIT AND SELECTION'],remoteParts,20.05,9.15,17,0,blue);
for(let [id,a,b,c,name,note] of remoteParts)BOM.push([p.id,'Remote',id,[a,b,c],name,note,'02–04']);
band('A and B1 share T01. Move one lead with TX inhibited. B2 can operate directly from SDI with no LattePanda or ASI card.',351,blue,23);
const partsSheet=(id,section,title,sub,ft,rows,btxt,ac=teal)=>{
page(id,'03    /    '+section,title,sub,ft,ac);
tab(22,86,[76,62,178,303,57],['REF','QTY','ITEM','FIT AND SELECTION','SHEET'],rows,Math.min(22.4,241/rows.length),9.15,17,0,ac);bom(section,rows);
band(btxt,350,ac,24)};
partsSheet('16','Repeater BOM','W6CX repeater equipment and media cables','Count this rack separately. Provision four receive paths. Keep the site transmit equipment as a design allowance until selected.','Existing inventory and purchase status are unconfirmed. Verify lengths and mating ends on site. No remote station modulator is counted here.',[
['R01–04','4','ProView receiver paths','One decoder-equipped unit per RX. Check actual 7100 or 7000 model.','05–07'],
['SWX','1','ATEM 1 M/E Production Studio 4K','M/E 1. Use its built-in Multi View. No external multiviewer.','05, 09'],
['PC1','1 kit','Pi 4 playout source','Pi 4 with media, PSU and local GPIO service.','12'],
['H01','1','HDMI lead','Micro-HDMI to HDMI-A for PC1.','06'],
['V01–04','4','75 Ω HD-SDI BNC leads','RX1 through RX4 to SDI 3 through 6, in order.','06'],
['V07','1','Short 75 Ω BNC jumper','Multi View OUT to SDI 7. Check bend and clearance.','09'],
['VPG','1 plan','Program SDI lead','ATEM Program to site encoder. Confirm cable length.','05–06'],
['NET1','1','Site LAN switch or port allocation','PoE for U1. Allow eight ports with PC2 and four managed RX.','06'],
['E01–03','3','Ethernet patch leads','U1, ATEM and operator. Check PoE on E01.','06'],
['OP1','1','Operator browser host','Use existing site computer if available.','08'],
['SITE-TX','1 plan','Repeater transmit chain','Site encoder, modulator, PA, filter, feedline and antenna. Models TBD.','05'],
['RACK','1 lot','Rack and power hardware','Equipment power, strain relief, bonding and labels per site design.','05']
],'Optional PC2, receiver management and conversion items appear on sheet 18. The station package excludes T01–T06.');
partsSheet('17','Repeater BOM','Controller, contacts and PTT hardware','The normal contact plan uses four 7100 relay harnesses. Substitute the 7000 harness per installed receiver. Fit four total.','Select ratings from installed loads. Verify fail-safe relay action and the independent cutoff before connecting the site transmitter.',[
['U1','1','Waveshare ESP32-S3 controller','ESP32-S3-POE-ETH-8DI-8DO with W5500 and PoE.','05–11'],
['J1–4','4 total','Receiver GPI mating plug sets','HD-15 male for 7100 or DE-9 male for 7000. Fit backshells.','07'],
['G01–04','4','Dry-contact pair runs','One insulated pair from each RX relay to U1 and TB1.','07'],
['K3','1 kit','Buffered isolated relay','3.3 V active-high input, default off, suppression and rated supply.','12'],
['P01/02','1 pair','Pi header harness','Pin 11 and pin 6 to K3 logic input and return only.','12'],
['GP1','1 pair','Isolated ready circuit','K3 NO to IN1. COM to TB1.','07, 12'],
['SW1/B01','1 set','Maintained dry switch and pair','IN8 to TB1. Mark Auto and Manual. No boot selector.','08'],
['TB1','1','DI return distribution block','Six contact returns and one feed to DI GND.','07'],
['J9','1 set','Protected external DC feed','Supply matched to K1, fuse, holder, returns and terminals.','11'],
['K1','1','Protected DC request relay','Rated coil and contact. Verify actual load and flyback protection.','11'],
['K2','1 set','Independent hardware cutoff','Timer or interlock and NO permit contact. Set and test separately.','11'],
['J7','1 set','Two-pole test point and meter','Continuity-only test harness. Site PTT connector remains TBD.','11']
],'Leave IN2, IN7 and DI COM open. DI GND and DO GND are separate field destinations. Do not add a jumper.');
partsSheet('18','Optional BOM','Future sources and parked equipment','These rows are outside the base build. Release converters only for channels that fail the end-to-end format test.','Legacy reference from the W6CX RS-422 BOM. Verify hardware revision and measured connector clearance. Prices and availability are not assumed.',[
['PC2','0–1','Site Intel host with Diablo','Future local SDI source, distinct from the transmitting station.','05, 12'],
['PC2-IO','0–1','DekTec DTA-2178','Future SDI-capable variant. Verify firmware variant and port 7.','06'],
['D07/E04','0–1 set','PC2 SDI and LAN leads','75 Ω micro-BNC to BNC plus one RJ45 Ethernet patch.','06'],
['E05–08','0–4','Receiver management cables','Optional status and setup, one Ethernet cable per RX.','06'],
['CV1–5','0–5','Format converters and jumpers','Per failed receiver or V07. Match frame rate conversion needs.','06, 09'],
['U2','0–1','Waveshare 23652','Isolated TTL TO RS422 (B), 3.3 V logic. Parked.','14'],
['P422','0–1','HARTING 09672095615','DE-9 male, solder cups. Match ATEM female port.','14'],
['H422','0–1','HARTING 09670090344','Low-profile metal hood with short 4-40 screws.','14'],
['C422','0 or 6 ft','Belden 9843','Three 120 Ω twisted pairs. Check route before cutting.','14'],
['R422','0–1','10 kΩ resistor','IO1 pull-up. One from Adafruit 2784 or equivalent.','14'],
['W422','0–1 kit','26 AWG insulated hook-up wire','Four colors, sleeves and cable clamp.','14'],
['PS422','0–1','Pololu D24V5F3 / 2842','Only if needed for regulated 3.3 V. Verify headroom.','14']
],'The RS-422 harness stays unplugged in normal service. No DTA-2178 capture fan-out or automatic ASI failover is assumed.',amber);

const testpage=(id,sect,title,sub,foot,a,b,rows,fields,warning,c)=>{
page(id,sect,title,sub,foot,c);leg(a,22,85,327,c);leg(b,370,85,328,c);
rows.forEach((s,i)=>{let x=i<7?22:370,y=105+i%7*24.4;rect(x,y+5,11,11,navy);rect(x+1,y+6,9,9,white);tx(s,x+17,y,311,22,9.1,ink,false,'l','wrap')});
fields.forEach((t,i)=>{let x=i%2?370:22,y=284+Math.floor(i/2)*27;tx(t,x,y,110,20,8.9,c,true);rect(x+111,y,216,20,ice);line(x+111,y+20,x+327,y+20,mid,.7)});
band(warning,345,amber,28)};
testpage('19','04    /    Field record','Remote station checkout','Check only observed passes. Identify the selected build and mark exceptions or inapplicable tests in the notes. Keep the PA and antenna isolated.','This record covers the sending station only. Site alarms, J7 and the operator’s local PTT require their own checks on sheet 20.',
'01     PATCH AND PERMISSIONS','02     QUALIFY ONE SERVICE AT A TEST RECEIVER',[
'Record A, B1 or B2 and the installed hardware revision. Confirm only one RF output is patched.',
'Confirm carrier and modulation off. Isolate the amplifier and antenna from the test configuration.',
'For an Ellipse, disable remote DC and embedded clock. Verify zero DC before connecting a load or instrument.',
'Check the selected port, load rating, attenuation and receiver input limits before any isolated test.',
'For A or B1, verify PCIe enumeration and the selected ASI channel. Record service ID, TS rate and packet size.',
'For A, verify PSM IN A and leave B open. Note any missing selection readback separately.',
'For B1, check cascading permission and the external ASI rate. Verify that the injected service alone is present.',
'For B2, verify HD encoding permission, real SDI input lock, audio pair and the test pattern setting.',
'Use an identifiable moving picture with audio. Confirm service name, ID and continuity at the decoder.',
'Check symbol rate, FEC, frequency and output level against the approved test plan.',
'Record actual receiver decode separately from the modulator’s configured input or command echo.',
'Verify shutdown on loss of remote control and check that no W6CX PC2 ready event is generated.',
'Confirm carrier off after shutdown and a power cycle. Check the independent station inhibit.',
'Restore the test configuration to RF off. Leave unused inputs and RF outputs isolated.'
],['Operator / date','Build / card / port','Service / TS rate','Results / exceptions'],'Stop on unknown RF state, unexpected output, invalid service or unverified DC. Record failures before changing routes.',blue);
testpage('20','04    /    Field record','W6CX repeater checkout','Keep transmitter PTT physically unplugged. Use a continuity meter at J7. Check each item only after observing the expected result.','Test the actual site interface separately. No site PTT pin assignment, coil voltage, relay polarity or hardware timeout is approved by this drawing.',
'01     INSTALLATION AND INPUTS','02     ROUTING AND RELEASE',[
'Remove PoE and DC before rewiring. Verify model, ratings, fuse, K1 suppression and the U1 terminal legend.',
'With each receiver unplugged from U1, check relay closure on valid video and opening on loss and power failure.',
'Check K3 on IN1. Leave IN2 and IN7 open. Check the 50 ms filter on both edges of IN3–6.',
'Verify 1080i59.94 at SDI 3–6 on real programs. Exercise SD, 720p, 1080 and different incoming frame rates.',
'Verify the V07 return on SDI 7. Inspect nested tiles and confirm audio is muted with AFV disabled.',
'Check fresh ATEM tally, MP1, DSK 1 untied, KEY 1 fill 3, KEY 3 fill 1 and KEY 4 artwork.',
'Boot with SW1 in both positions. Verify Auto pending checks, OUT1 disarmed and last web or switch change effective.',
'Try PC1 and RX1 starts alone. Check DSK 1 after tally. Block simultaneous starts and joiners starting alone.',
'Start PC1, add RX2 and check KEY 3. Add RX1 and verify KEY 1 only, PC1 Preview and SDI 7 Program.',
'Leave PC1 alone for immediate direct. Leave RX1 alone for KEY 1 + 4. Test 60 s expiry and new-lock cancellation.',
'Verify no TCP LockAlert on ASI. When SDI support exists, check lease expiry and validate the picture independently.',
'Clear the last lock. Verify immediate MP1, restart cancellation and 120 s release plus disarm on the isolated test loop.',
'Hold K1 requested. Prove K2 opens the loop independently. Check Manual, reboot, power loss and control faults.',
'Verify PC1 and RX1 may restart video after timeout. Confirm OUT1 stays disarmed until explicitly re-armed.'
],['Operator / date','Firmware / U1','K1 supply / fuse','K2 trip / exceptions'],'Black-frame output can keep SDI present after decoding stops. Verify the receiver contact follows usable video. Hold failed paths out of Auto.',teal);
page('21','04    /    Engineering references','Drawing register and source documents','The station split follows the operator’s correction. Blue source titles link to the relevant manuals and project references.','W6CX DATV engineering     /     Revision O     /     Documentation only. No firmware, live equipment or transmit settings changed.');
let src=(s,link)=>({s,link,col:blue,b:true});
const up='https://ai-sat.com/wp-content/uploads/2023/10/Harmonics.Ellipse_1K2K_2_13_UG.pdf',gh='https://github.com/mathisono/DATV_io_AtemStudio_controler/blob/ef0764433a43da503469268d63be299b523ec791/station/rev-n/';
tbl([74,209,393],['SHEETS','DOCUMENT','DESIGN BASIS AND OPEN CHECKS'],[
['01–04','Station arrangement','Operator’s station split and rear-panel photographs. One remote modulator. Repeater equipment is a separate design decision.'],
['02–04',src('Ellipse 1000 / 2000 guide',up),'Permissions, HD-SDI inputs, §8.2 ASI cascading and §10.2.7 remote DC. Confirm actual unit and firmware before connection.'],
['03, 15',src('LattePanda 3 Delta interfaces','https://docs.lattepanda.com/content/3rd_delta_edition/io_playability_Internal/'),'M-key PCIe host interface. Powered adapter, storage conflicts and driver compatibility require a host test.'],
['03, 15',src('DekTec DTA-2145','https://www.dektec.com/products/PCIe/DTA-2145/'),'Reference ASI card. Confirm which board is fitted. DTA-2178 bench experience does not prove the LattePanda interface.'],
['05–07',src('ProView 7100 guide, release 4.0.1','https://manualzz.com/doc/33537261/harmonic-proview-7100-4.0.1-user-guide'),'Decoder settings, GPI relay selection and mismatch alarms. Verify relay polarity with valid video and on failure.'],
['07',src('ProView 7000 / 7100, Appendix B','https://manualzz.com/doc/61920167/harmonic-proview-7000--proview-7100-user-manual'),'Check the two GPI connector variants against the actual socket. Retain the correct Revision N KiCad sheet for each receiver.'],
['05–11',src('ATEM 1 M/E Production Studio 4K','https://equipment.cafe/resources/ATEM1ME_production_Studio_4K_Techspecs.pdf'),'Supported switcher standards and connectors. Verify Multi View return timing, audio and tile layout on the actual chassis.'],
['07–12',src('Waveshare controller','https://www.waveshare.com/wiki/ESP32-S3-POE-ETH-8DI-8DO'),'ESP32-S3-POE-ETH-8DI-8DO terminal blocks, pin map and electrical limits. Check the installed board revision.'],
['08–13',src('Controller profile, Revision N',gh+'README.md'),'Retained switching, mode and PTT behavior. Revision O replaces the old station routing, including prior sheet 07.'],
['12–13',src('PC readiness setup',gh+'TCP_SETUP.md'),'Pi GPIO contact and future PC2 TCP lease. Use a private key and an isolated wired network.'],
['06, 18',src('DTA-2178 firmware variants','https://www.dektec.com/products/PCIe/DTA-2178/downloads/DT-AN-2178-1.pdf'),'Variant 1 permits SDI configuration. Diablo SDI playout remains future work. Verify the purchased card variant.']
],23.3,9.05,17);
tx('The original Revision N drawings and the RS-422 parts list remain archived. Do not reuse the old ATEM-to-PSM route.',22,362,676,14,9.1,amber,true);

page('22','05    /    Modulator plan','Diablo modulator support plan','Extend the existing ASI monitor one model at a time. Only the remote station owns its modulator. W6CX U1 remains independent.','Proposed software, not a live deployment. Compare the installed Diablo checkout with the PSM v3 monitor patch and the feature/ptt-lockalert branch.',blue);
block(22,89,160,63,'Diablo operator','Save a local profile.\nRead live status first.',blue);
block(251,89,200,63,'One control service','Authenticate, pin device identity and serialize changes per unit.',teal);
block(525,89,173,63,'Selected driver','PSM    RMCP v2 over TCP\nEllipse    SNMP via MNG',blue);
go(182,120,250,'Request');go(451,120,524,'Action');
via([[611,152],[611,176],[104,176],[104,153]],teal);
tx('Fresh readback, alarms, sample time and independent observations',135,158,447,15,9.35,teal,true,'c');
tab(22,191,[135,242,299],['PHASE','WORK','RELEASE CONDITION'],[
['1   Inventory','Check deployed code, firmware, routing and independent shutdown. Preserve the existing ASI playout path.','Record the approved endpoint and fitted output. Test the original monitor offline. Do not copy credentials into this set.'],
['2   Monitoring','Publish available fields with read time and source. Compare each with the native device display.','Handle timeouts, rejections, invalid units, stale status and reconnection. No write traffic in this phase.'],
['3   Configuration','Allow one supported field at a time with TX verified off. See sheets 23–26.','Two new matching reads for each change and restoration. Block unproven fields independently.'],
['4   Attended TX','Qualify emergency OFF independently before exposing any transmit control.','Use a dummy load and external measurement. Verify OFF after the test. Require fresh authorization for each ON.']
],32,9.4,18,0,blue);
band('Keep configuration edits, ASI playout, PC readiness, carrier state and measured RF as separate operations and indications.',349,blue,23);
page('23','05    /    Modulator plan','Operator controls and live feedback','Place connection settings under Output settings and the live panel beside Transmitter. Preserve the existing ASI-only visibility rule.','Suggested timing for simulation is a 2 s poll and 6 s stale threshold. Establish production timeouts from bench measurements.',blue);
tbl([146,244,286],['CONTROL OR STATUS','DRAFT OR REQUEST','LIVE FEEDBACK AND INTERLOCK'],[
['Profile','None, PSM-3600 or Ellipse 2000. Save device address and port locally.','Show expected and observed model, firmware, last good read and age. Confirm destination before enabling control.'],
['Route','Show the panel only for saved DekTec ASI and ASI transport. B2 stays local to the Ellipse.','On route change stop normal polling and discard late responses. Keep emergency shutdown bound to its original endpoint.'],
['Input','PSM mode and A/B, or Ellipse B1 cascading. No A/B selector for the Ellipse.','Show selection, measured data rate, lock, alarms and receiver service separately. Show Unknown for unreported values.'],
['RF settings','Frequency in MHz, symbol rate in ksym/s, standard, constellation, FEC and output dBm.','Show returned values beside the draft. Display configured power and measured RF separately. Validate device steps and limits.'],
['Apply and restore','Apply one edit. Discard changes only in the draft. Restore the captured baseline explicitly.','Show pending, verified, mismatch, stale or unsupported. Never overwrite unsaved edits with new samples.'],
['TX commands','Separate ON confirmation and priority OFF. Never key from a preset, boot, peer, reconnect or Start TS.','Show requested state, equipment response, carrier, modulation and independent RF evidence. Unknown is never Off.'],
['Fault handling','Keep the last sample timestamp. Separate current alarms from historical events.','Block ON and tuning on stale or conflicting state. Keep OFF available. Require independent inhibit if shutdown is uncertain.']
],33,9.25,18,0,blue);
band('Save profile changes only in Diablo. Keep credentials on the service host. Never issue a modulator command from W6CX switching logic.',343,teal,28);
page('24','05    /    Modulator plan','PSM-3600 configuration and readback','Route A uses a single ASI feed to IN A. Start with the existing read-only RMCP v2 client and the installed unit’s command reference.','Device address 100 and TCP 5933 are bench observations. Confirm both locally. Do not expose the bench IP, passwords or serial number.',blue);
tbl([136,247,293],['STEP','CONFIGURATION','RETURN VALUE OR STOP CONDITION'],[
['Identify','Save the operator-approved host, TCP port and RMCP address. Check PNr?, HId? and CRV? where supported.','Match the AZ110-family unit and firmware. Check binary framing, XOR, address, echo and ACK or NAK. A socket alone proves no mode.'],
['Read before writing','Read TIm? for mode and ERT? for configured interface as provisional mappings. Compare with the front panel.','Earlier reads returned errors. If unsupported, display Unknown, retain monitoring and block A/B writes. Do not guess SET commands.'],
['Prove the source','Feed a known service to A. Check data in, measured bitrate and current alarms. Preserve the source configuration.','Confirm the rate against the source and check an independent decode. Distinguish DIR?, din? and CAs? by verified firmware semantics.'],
['Select A, B, A','With TX off, snapshot original mode and A twice. Enter Manual if required. Verify B, then A, then restore mode.','Use two new reads per step. An empty B tests selector readback and expected loss only. A second identifiable feed proves B video.'],
['Tune and restore','Map frequency, symbol rate, FEC and power per firmware. Test one reversible edit at a time with RF inhibited.','Restore A and original mode after any partial test. Re-read before recovery. Mark unresolved outcomes and keep TX blocked.'],
['TX status','Verify what TTm? and txs? mean before use. Distinguish the requested enable from reported TX state.','Keep ON unavailable until OFF works, the input is valid and all required states are fresh. Confirm RF independently at the load.']
],38,9.35,18,0,blue);
band('Use a single writer. After an uncertain response, read the actual state before recovery. Never retry an uncertain ON or infer an active port.',343,amber,28);
page('25','05    /    Modulator plan','Ellipse 2000 configuration and readback','Use the MNG port and native Web Manager first. Obtain the Ellipse MIB matching the installed release before mapping SNMP controls.','Harmonic guide §§2.1.1, 3.5.2, 8.2, 10.2 and 10.4. SNMP support is documented. Individual object identifiers and write access remain unverified.',blue);
tbl([131,259,286],['FUNCTION','SETUP AT THE ELLIPSE','REQUIRED FEEDBACK'],[
['Identity and rights','Record firmware, output option and Unit → Permissions. Confirm DVB-S2, rate and scheme. Check Cascading or HD AVC by route.','Map only documented object IDs, indexes, type, access and scale. Compare SNMP GET with Web Manager. No MIB means local-only control.'],
['Safe baseline','Isolate RF physically. Check Carrier Off, Modulation Off, remote 24 V off and in-band reference off. Check C + M Man Restore.','Measure zero DC before attaching gear. Recheck after restart. Reduced carrier is still enabled. Do not infer power-up behavior from restore mode.'],
['B1   ASI IN','Inputs → ASI Input. Verify activation and allocate the required ASI rate. Capture any existing internal services.','Check service ID, audio and transport at a receiver. If external-only operation fails, leave B1 unqualified. There is no PSM-style A/B control.'],
['B2   Direct SDI','Select HD/SD-SDI, 1080i59.94, embedded sound and H.264 HD. Verify real video with the test pattern disabled.','Use native input status and a downstream decoder. B2 does not require Diablo or its ASI controls.'],
['RF and transport','Record L-band output, calculated RF, LO and spectrum direction separately. Select symbol rate or TS rate as the controlling value.','The last rate setting governs. Recheck both rates and FEC after edits. Check normal and reduced dBm separately. Some changes persist automatically.'],
['State and alarms','Read carrier Off, Reduced or Operational and modulation independently. Map active fault status.','Treat traps as notifications. Poll for confirmation. Check measured output separately. No verified write mapping means read-only or local operation.']
],38,9.12,18,0,blue);
band('The Ellipse guide lists remote 24 V as enabled by default. Keep L-BAND OUT disconnected until the fitted unit has been checked.',342,red,28);
page('26','05    /    Modulator plan','Change, verify and restore','Apply this sequence separately to each verified driver. The operator chooses a small, permitted alternate value for one field at a time.','Commissioning procedure only. Use two fresh device reads for every changed value, coupled parameter and restored value.',blue);
block(22,85,139,57,'01   Snapshot','Read all affected fields twice with TX off.',teal,10.9,9.2);
block(199,85,141,57,'02   One edit','Confirm range and units. Issue one absolute write.',teal,10.9,9.1);
block(378,85,141,57,'03   Verify','Wait for settling. Obtain two new uncached reads.',teal,10.9,9.1);
block(557,85,141,57,'04   Restore','Restore the original value and verify twice.',teal,10.9,9.1);
go(161,113,198,'',teal);go(340,113,377,'',teal);go(519,113,556,'',teal);
tab(22,157,[139,269,268],['TEST','WHAT MUST AGREE','IF IT DOES NOT AGREE'],[
['Frequency','Verify the physical output frequency, units, step and endpoint. Keep LO and reference unchanged.','Do not substitute the calculated satellite RF value for L-band. Check the original frequency before recovery.'],
['Symbol rate','Compare symbols/s, FEC, pilot and frame mode, TS requirement and actual input rate.','Reconcile coupled rate settings. Do not resume playout on an invalid transport budget.'],
['FEC and level','Test FEC and dBm separately. Verify legal combinations, scaling and applicable power range.','Keep output inhibited if a related field changes unexpectedly. Restore dependencies in verified order.'],
['Loss of control','Simulate stale reads, timeout after write, link loss, competing browser, service restart and reconnect.','Keep status Unknown. Do not replay an action. Maintain a local physical inhibit independent of the software.'],
['Attended TX','Only after separate authorization and OFF proof. One OFF to ON to OFF into the verified load.','If OFF cannot be verified immediately, use the independent cutoff. Confirm RF absence. Do not attempt another ON.']
],31.8,9.22,18,0,blue);
band('Never restore a prior ON state. An ACK, front-panel setting or decoded picture alone does not establish the RF output level.',346,amber,25);
page('27','05    /    Modulator plan','Modulator commissioning record','Use one copy per unit and route. Write actual readings with units. A blank cell is untested. Record unsupported and failed operations explicitly.','Keep the completed sheet private. Do not enter keys, passwords or network credentials. Record evidence identifiers in place of private URLs.',blue);
const mfields=['Device / firmware','Build / operator / date','Input / service ID','Load / OFF path'];mfields.forEach((v,i)=>{let x=i%2?368:22,y=86+Math.floor(i/2)*24;tx(v,x,y,112,19,9,blue,true);rect(x+114,y,216,19,ice)});
let names=['Mode and input','Frequency / MHz','Symbol rate / ksym/s','Standard and FEC','Output level / dBm','TS rate / bit/s','Carrier and modulation','Measured RF / alarms'];
tab(22,144,[146,106,106,106,106,106],['PARAMETER','ORIGINAL','REQUEST','READ 1','READ 2','RESTORED x2'],names.map(t=>[t,'','','','','']),21.4,9.2,20,0,blue);
for(let j=0;j<8;j++)for(let i=0;i<5;i++)rect(170+i*106,166+j*21.4,102,17.4,j%2?ice:white);
tx('Evidence / exceptions',22,346,126,22,9.1,blue,true);rect(150,346,548,22,ice);

end();
const quality=(pgs)=>{const normal=[278,278,355,556,556,889,667,191,333,333,389,584,278,333,278,278,556,556,556,556,556,556,556,556,556,556,278,278,584,584,584,556,1015,667,667,722,722,667,611,778,722,278,500,667,556,833,722,778,667,778,722,667,611,722,667,944,667,667,611,278,278,278,469,556,333,556,556,500,556,556,278,556,556,222,222,500,222,833,556,556,556,556,333,500,278,556,500,722,500,500,500,334,260,334,584],bold=[278,333,474,556,556,889,722,238,333,333,389,584,278,333,278,278,556,556,556,556,556,556,556,556,556,556,333,333,584,584,584,611,975,722,722,722,722,667,611,778,722,278,556,722,611,833,722,778,667,778,722,667,611,722,667,944,667,667,611,333,278,333,584,556,333,556,611,556,611,556,333,611,611,278,278,556,278,889,611,611,611,611,389,556,333,611,556,778,556,556,500,389,280,389,584];
const glyph=(ch,b)=>((b?bold:normal)[ch.charCodeAt(0)-32]??({'→':987,'Ω':768,'–':556,'•':350,'−':584,'’':222}[ch]||600))/1000;
const strw=(s,z,b)=>[...s].reduce((a,c)=>a+glyph(c,b)*z,0);
const lineBoxes=o=>{let lines=o.s.split('\n'),maxW=Math.max(...lines.map(t=>strw(t,o.z,o.b)));let z=o.z*Math.min(1,o.w/Math.max(maxW,.1)),lh=z*1.155;
return lines.map((s,j)=>{let w=strw(s,z,o.b);let x=o.x+(o.w-w)*(o.align=='l'?0:o.align=='c'?.5:1),y=o.y+o.h/2+(j-(lines.length-1)/2)*lh;return {x,y,s,z,w,h:z,b:o.b,c:o.c}})};
let notes=[],rpt=[],nc=0;
for(let p of pgs)for(let o of p.a)if(o.k=='t'){
let ls=lineBoxes(o);nc+=ls.length;
for(let l of ls){
if(l.z<o.z*.978)notes.push([p.id,l.s,l.z/o.z]);
for(let f of p.a.filter(j=>j.k=='l')){
if(f.y==f.Y&&Math.abs(f.y-l.y)<.48*l.z&&Math.max(f.x,f.X)>l.x&&Math.min(f.x,f.X)<l.x+l.w||f.x==f.X&&f.x>l.x&&f.x<l.x+l.w&&Math.max(f.y,f.Y)>l.y-.48*l.z&&Math.min(f.y,f.Y)<l.y+.48*l.z){let j=p.a.indexOf(f),u=p.a.indexOf(o);if(p.a.slice(j+1,u).some(r=>r.k=='r'&&r.x<=l.x+.1&&r.x+r.w>=l.x+l.w-.1&&r.y<l.y&&r.y+r.h>l.y))continue;rpt.push([p.id,l.s,[f.x,f.y,f.X,f.Y]])}
}
}}
return [nc,notes,rpt]};
const pdf=(pgs)=>{const normal=[278,278,355,556,556,889,667,191,333,333,389,584,278,333,278,278,556,556,556,556,556,556,556,556,556,556,278,278,584,584,584,556,1015,667,667,722,722,667,611,778,722,278,500,667,556,833,722,778,667,778,722,667,611,722,667,944,667,667,611,278,278,278,469,556,333,556,556,500,556,556,278,556,556,222,222,500,222,833,556,556,556,556,333,500,278,556,500,722,500,500,500,334,260,334,584],bold=[278,333,474,556,556,889,722,238,333,333,389,584,278,333,278,278,556,556,556,556,556,556,556,556,556,556,333,333,584,584,584,611,975,722,722,722,722,667,611,778,722,278,556,722,611,833,722,778,667,778,722,667,611,722,667,944,667,667,611,333,278,333,584,556,333,556,611,556,611,556,333,611,611,278,278,556,278,889,611,611,611,611,389,556,333,611,556,778,556,556,500,389,280,389,584];
const glyph=(ch,b)=>((b?bold:normal)[ch.charCodeAt(0)-32]??({'→':987,'Ω':768,'–':556,'•':350,'−':584,'’':222}[ch]||600))/1000;
const strw=(s,z,b)=>[...s].reduce((a,c)=>a+glyph(c,b)*z,0);
const lineBoxes=o=>{let lines=o.s.split('\n'),maxW=Math.max(...lines.map(t=>strw(t,o.z,o.b)));let z=o.z*Math.min(1,o.w/Math.max(maxW,.1)),lh=z*1.155;
return lines.map((s,j)=>{let w=strw(s,z,o.b);let x=o.x+(o.w-w)*(o.align=='l'?0:o.align=='c'?.5:1),y=o.y+o.h/2+(j-(lines.length-1)/2)*lh;return {x,y,s,z,w,h:z,b:o.b,c:o.c}})};
const W=720,H=405,all=[null],f=v=>Math.round(v*1000)/1000,ob=(s='')=>{all.push(s);return all.length-1},ref=i=>i+' 0 R',color=s=>[0,2,4].map(i=>f(parseInt(s.slice(i,i+2),16)/255)).join(' '),
literal=s=>'('+s.replace(/[\\()]/g,m=>'\\'+m).replace(/[^\x20-\x7e]/g,ch=>({'•':'\\225','–':'\\226','’':'\\222','−':'-','§':'\\247'}[ch]??'?'))+')',
stream=(buf,m='')=>'<< '+m+' /Length '+buf.length+' >>\nstream\n'+buf+'\nendstream',
catalog=ob(),pages=ob(),outlines=ob(),acro=ob(),fr=ob('<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica /Encoding /WinAnsiEncoding >>'),fb=ob('<< /Type /Font /Subtype /Type1 /BaseFont /Helvetica-Bold /Encoding /WinAnsiEncoding >>'),sym=ob('<< /Type /Font /Subtype /Type1 /BaseFont /Symbol >>'),res='<< /Font << /H '+ref(fr)+' /B '+ref(fb)+' /S '+ref(sym)+' >> >>',
pageids=pgs.map(p=>ob()),bmarks=pgs.map(p=>ob()),fields=[],stats={};
let box=ob(stream('1 1 1 rg 0 0 11 11 re f 0.06 0.18 0.28 RG 0.85 w .5 .5 10 10 re S','/Type /XObject /Subtype /Form /BBox [0 0 11 11] /Resources << >>')),on=ob(stream('1 1 1 rg 0 0 11 11 re f 0.06 0.18 0.28 RG 0.85 w .5 .5 10 10 re S 0 .45 .4 RG 1.65 w 2 5.2 m 4.4 2.8 l 9 8.4 l S','/Type /XObject /Subtype /Form /BBox [0 0 11 11] /Resources << >>'));
let rows=0;
for(let [i,p] of pgs.entries()){
let a=[],anm=[],id=pageids[i],r=(x,y,w,h)=>[f(x),f(H-y-h),f(w),f(h)].join(' '),corners=(x,y,w,h)=>'['+[x,H-y-h,x+w,H-y].map(f).join(' ')+']',pt=(x,y)=>f(x)+' '+f(H-y);
for(let o of p.a){let {k,x,y,w,h,fill,X,Y,col,sz,arr,dash,s,z,c,b,align,link}=o;
if(k=='r')a.push(color(fill)+' rg '+r(x,y,w,h)+' re f');
if(k=='l'){
a.push('q '+color(col)+' RG '+f(sz)+' w '+(dash?'[4 3] 0 d ':'')+pt(x,y)+' m '+pt(X,Y)+' l S Q');
if(arr){let aa=Math.atan2(Y-y,X-x),t=aa+.48,u=aa-.48;
a.push(color(col)+' rg '+pt(X,Y)+' m '+pt(X-6*Math.cos(t),Y-6*Math.sin(t))+' l '+pt(X-6*Math.cos(u),Y-6*Math.sin(u))+' l h f')}
}
if(k=='t'){
for(let l of lineBoxes(o)){
rows++;
let xp=l.x,yp=l.y+l.z*.342;
for(let str of l.s.split(/([→Ω])/).filter(Boolean)){
let type=str=='→'||str=='Ω'?'S':l.b?'B':'H',tok=str=='→'?'(\\256)':str=='Ω'?'(W)':literal(str);
a.push('BT '+color(l.c)+' rg /'+type+' '+f(l.z)+' Tf '+pt(xp,yp)+' Td '+tok+' Tj ET');
xp+=strw(str,l.z,l.b)
}
}
if(link)anm.push(ob('<< /Type /Annot /Subtype /Link /Border [0 0 0] /Rect '+corners(x,y,w,h)+' /A << /S /URI /URI '+literal(link)+' >> >>'));
}
}
if(['19','20'].includes(p.id)){
for(let j=0;j<14;j++){let x=j<7?22:370,y=110+(j%7)*24.4,nn='O'+p.id+'_pass_'+String(j+1).padStart(2,'0');
let fld=ob('<< /Type /Annot /Subtype /Widget /FT /Btn /T '+literal(nn)+' /TU '+literal(p.a.filter(o=>o.k=='t'&&o.w==311)[j].s.replace(/\n/g,' '))+' /P '+ref(id)+' /Rect '+corners(x,y,11,11)+' /F 4 /V /Off /AS /Off /AP << /N << /Off '+ref(box)+' /Yes '+ref(on)+' >> >> >>');fields.push(fld);anm.push(fld)}
for(let j=0;j<4;j++){let x=(j%2?370:22)+111,y=284+Math.floor(j/2)*27;
let ap=ob(stream('0.937 0.956 0.969 rg 0 0 216 20 re f','/Type /XObject /Subtype /Form /BBox [0 0 216 20] /Resources '+res));
let fld=ob('<< /Type /Annot /Subtype /Widget /FT /Tx /T '+literal('O'+p.id+'_entry_'+(j+1))+' /TU '+literal(p.a.filter(o=>o.k=='t'&&o.w==110)[j].s)+' /P '+ref(id)+' /Rect '+corners(x,y,216,20)+' /DA (/H 0 Tf 0.06 0.18 0.28 rg) /F 4 /V () /MaxLen 80 /AP << /N '+ref(ap)+' >> >>');fields.push(fld);anm.push(fld)}
}
if(p.id=='27'){
let cnt=0;
for(let o of p.a)if(o.k=='r'&&([216,102,548].includes(o.w))){
let desc=['Device and firmware','Build, operator, date','Input and service ID','Load and OFF path'];
let cols=['original','requested','read 1','read 2','verified restoration'];
let label=cnt<4?desc[cnt]:cnt==44?'Evidence and exceptions':p.a.filter(t=>t.k=='t'&&t.x==28&&t.y>=164&&t.y<337)[Math.floor((cnt-4)/5)].s+' '+cols[(cnt-4)%5];
let ap=ob(stream(color(o.fill)+' rg 0 0 '+o.w+' '+o.h+' re f','/Type /XObject /Subtype /Form /BBox [0 0 '+o.w+' '+o.h+'] /Resources '+res));
let fld=ob('<< /Type /Annot /Subtype /Widget /FT /Tx /T '+literal('O27_data_'+String(cnt+1).padStart(2,'0'))+' /TU '+literal(label)+' /P '+ref(id)+' /Rect '+corners(o.x,o.y,o.w,o.h)+' /DA (/H 0 Tf 0.06 0.18 0.28 rg) /F 4 /V () /MaxLen '+(o.w==102?34:o.w==216?75:174)+' /AP << /N '+ref(ap)+' >> >>');fields.push(fld);anm.push(fld);cnt++;
}
if(cnt!=45)throw Error('form count '+cnt);
}
let cs=ob(stream(a.join('\n')));
all[id]='<< /Type /Page /Parent '+ref(pages)+' /MediaBox [0 0 720 405] /Resources '+res+' /Contents '+ref(cs)+(anm.length?' /Annots ['+anm.map(ref).join(' ')+']':'')+' >>';
all[bmarks[i]]='<< /Title '+literal(p.id+'   '+p.title)+' /Parent '+ref(outlines)+(i?' /Prev '+ref(bmarks[i-1]):'')+(i+1<pgs.length?' /Next '+ref(bmarks[i+1]):'')+' /Dest ['+ref(id)+' /Fit] >>';
}
all[pages]='<< /Type /Pages /Kids ['+pageids.map(ref).join(' ')+'] /Count '+pgs.length+' >>';
all[acro]='<< /Fields ['+fields.map(ref).join(' ')+'] /DR '+res+' /DA (/H 9 Tf 0 g) /NeedAppearances false >>';
all[outlines]='<< /Type /Outlines /First '+ref(bmarks[0])+' /Last '+ref(bmarks.at(-1))+' /Count '+bmarks.length+' >>';
all[catalog]='<< /Type /Catalog /Pages '+ref(pages)+' /Outlines '+ref(outlines)+' /AcroForm '+ref(acro)+' /PageLayout /SinglePage >>';
let info=ob('<< /Title (W6CX DATV - Wiring, logic and BOM - Revision O) /Subject (Remote transmitting station and W6CX repeater site) /CreationDate (D:20261228) >>');
let out='%PDF-1.7\n%W6CX-RevO\n',xrefs=[0];
for(let i=1;i<all.length;i++){if(!all[i])throw Error('Missing '+i);xrefs.push(out.length);out+=i+' 0 obj\n'+all[i]+'\nendobj\n'}
let idx=out.length;out+='xref\n0 '+all.length+'\n0000000000 65535 f \n'+xrefs.slice(1).map(x=>String(x).padStart(10,'0')+' 00000 n \n').join('')+'trailer\n<< /Size '+all.length+' /Root '+ref(catalog)+' /Info '+ref(info)+' >>\nstartxref\n'+idx+'\n%%EOF\n';
if(/[^\x00-\x7f]/.test(out)||!xrefs.slice(1).every((x,i)=>out.startsWith((i+1)+' 0 obj',x)))throw Error('PDF offset');
return out;
};
const svg=(p)=>{const normal=[278,278,355,556,556,889,667,191,333,333,389,584,278,333,278,278,556,556,556,556,556,556,556,556,556,556,278,278,584,584,584,556,1015,667,667,722,722,667,611,778,722,278,500,667,556,833,722,778,667,778,722,667,611,722,667,944,667,667,611,278,278,278,469,556,333,556,556,500,556,556,278,556,556,222,222,500,222,833,556,556,556,556,333,500,278,556,500,722,500,500,500,334,260,334,584],bold=[278,333,474,556,556,889,722,238,333,333,389,584,278,333,278,278,556,556,556,556,556,556,556,556,556,556,333,333,584,584,584,611,975,722,722,722,722,667,611,778,722,278,556,722,611,833,722,778,667,778,722,667,611,722,667,944,667,667,611,333,278,333,584,556,333,556,611,556,611,556,333,611,611,278,278,556,278,889,611,611,611,611,389,556,333,611,556,778,556,556,500,389,280,389,584];
const glyph=(ch,b)=>((b?bold:normal)[ch.charCodeAt(0)-32]??({'→':987,'Ω':768,'–':556,'•':350,'−':584,'’':222}[ch]||600))/1000;
const strw=(s,z,b)=>[...s].reduce((a,c)=>a+glyph(c,b)*z,0);
const lineBoxes=o=>{let lines=o.s.split('\n'),maxW=Math.max(...lines.map(t=>strw(t,o.z,o.b)));let z=o.z*Math.min(1,o.w/Math.max(maxW,.1)),lh=z*1.155;
return lines.map((s,j)=>{let w=strw(s,z,o.b);let x=o.x+(o.w-w)*(o.align=='l'?0:o.align=='c'?.5:1),y=o.y+o.h/2+(j-(lines.length-1)/2)*lh;return {x,y,s,z,w,h:z,b:o.b,c:o.c}})};
let xesc=s=>s.replaceAll('&','&amp;').replaceAll('<','&lt;').replaceAll('>','&gt;');
let out=['<svg xmlns="http://www.w3.org/2000/svg" width="1440" height="810" viewBox="0 0 720 405"><rect width="720" height="405" fill="#fff"/>'];
for(let o of p.a){
let {k,x,y,w,h,fill,X,Y,col,sz,arr,dash,s,z,c,b,align,link}=o;
if(k=='t'){if(link)out.push('<a href="'+xesc(link)+'">');for(let l of lineBoxes(o)){out.push('<text x="'+l.x+'" y="'+(l.y+.342*l.z)+'" font-family="Arial, Helvetica, sans-serif" font-weight="'+(l.b?700:400)+'" fill="#'+l.c+'" font-size="'+l.z+'" xml:space="preserve" textLength="'+l.w+'" lengthAdjust="spacingAndGlyphs">'+xesc(l.s)+'</text>')}if(link)out.push('</a>')}
if(k=='r')out.push('<rect x="'+x+'" y="'+y+'" width="'+w+'" height="'+h+'" fill="#'+fill+'"/>');
if(k=='l'){out.push('<path d="M '+x+' '+y+' L '+X+' '+Y+'" stroke="#'+col+'" stroke-width="'+sz+'" '+(dash?'stroke-dasharray="4 3"':'')+'/>');if(arr)out.push('<path d="M0 0 L-5.3 -2.8 L-5.3 2.8Z" fill="#'+col+'" transform="translate('+X+' '+Y+') rotate('+Math.atan2(Y-y,X-x)*180/Math.PI+')"/>')}
}return out.join('\n')+'\n</svg>\n'};
const entries=()=>[['Site','Group','Reference','Equipment or cable','A - PSM ASI','B1 - Ellipse ASI','B2 - Ellipse SDI','Repeater qty','Fit and verification','Drawing','Status'],...load('Obom').map(([pg,sec,tag,qty,name,note,sh])=>{
let rem=pg=='15';return [rem?'Remote':'W6CX',rem?'Remote TX':pg=='16'?'Repeater':pg=='17'?'Controller':'Optional',tag,name,...(rem?qty.map(s=>parseInt(s)):['','','']),rem?'':qty,note,String(sh).split('–').length===1&&/^\d\d$/.test(sh)?'O-'+sh:'O '+sh,rem?(qty.join('').includes('*')?'Verify first':'By route'):pg=='18'?'Optional':qty.includes('plan')?'Planning':'Verify inventory']
})];
const csv=(rows)=>{let q=s=>'"'+String(s).replace(/"/g,'""')+'"';return rows.map(row=>row.map(q).join(',')).join('\r\n')+'\r\n'};
const [count,oversize,conflicts]=quality(pgs);
if(warnings.length||check.length||oversize.length||conflicts.length||pgs.length!==27||BOM.length!==48)throw Error("Check typesetting and quantities");
const paper=pdf(pgs);
if(paper.match(/\/Subtype \/Widget/g)?.length!==81)throw Error("Form count");
writeFileSync(join(dir,"W6CX_ATEM_Wiring_RevO.pdf"),paper,"ascii");
writeFileSync(join(dir,"W6CX_BOM_RevO.csv"),csv(entries()),"utf8");
if(process.argv.includes("--svg")){
 mkdirSync(join(dir,"sheets"),{recursive:true});
 for(let p of pgs)writeFileSync(join(dir,"sheets","O-"+p.id+".svg"),svg(p),"utf8");
}
console.log("Checked",count,"lines across",pgs.length,"sheets.");
