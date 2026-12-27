'use strict';
(() => {
  const $=id=>document.getElementById(id), demo=window.receiverSimulation;
  const set=(id,v)=>{ if ($(id).textContent!==v) $(id).textContent=v; };
  let last=null,online=false,working=false,pollId=0,timer,err='',pressId=0;
  const name=n=>({0:'Black',1:'PC1',2:'PC2',3:'RX1',4:'RX2',5:'RX3',6:'RX4',7:'Multi View',3010:'MP1',3020:'MP2'})[n]??(n==null?'—':'Source '+n);
  const small=()=>window.innerWidth<670;
  function time(ms) {
    const s=Math.ceil(ms/1000);
    return String(Math.floor(s/60)).padStart(2,'0')+':'+String(s%60).padStart(2,'0');
  }
  function bus(id,live,title,detail){
    const b=$(id); b.classList.toggle('live',live);
    b.querySelector('strong').textContent=title;
    b.querySelector('small').textContent=detail;
  }
  const rx=[],keys=[];
  for(let i=1;i<=6;i++){
    const item=document.createElement(demo?'button':'div');
    item.className='receiver';item.id=name(i).toLowerCase();
    item.innerHTML='<div class="between"><strong>'+name(i)+'</strong><span class="led">—</span></div><div class="row"><small class="pin">IN'+i+' → '+(i===1?'HDMI':'SDI')+' '+i+'</small><span class="role" hidden></span></div>';
    if(demo) item.onclick=()=>{demo.toggle(i); refresh();};
    $('rx').append(item);rx.push(item);
    const l=document.createElement('label');
    l.innerHTML='IN'+i+' · '+name(i)+'<select id="in'+i+'"><option value="low">Low</option><option value="high">High</option></select>';
    $('levels').append(l);
  }
  for (const k of ['DSK 1','KEY 1','KEY 2','KEY 3','KEY 4']) {
    const item=document.createElement('div');item.className='key';
    item.innerHTML='<b>'+k+'</b><span><i></i><em>—</em></span>';
    $('keys').append(item);keys.push(item);
  }
  function controls(){
    const can=online&&!working, ok=can&&last.config.receiverDesk&&!last.desk.blockedBy&&last.mode!=='auto';
    $('setup').disabled=!can;
    const requested=last?.mode==='auto'||!!last?.desk.autoPending;
    $('start').disabled=!can||!last?.config.receiverDesk;
    $('start').setAttribute('aria-pressed',String(!!requested));
    $('start').title='Shared with IN8 · last change '+(last?.desk.modeOrigin||'Boot');
    $('arm').disabled=!ok||requested||!last.ptt.ready;
    $('arm').title=last?.ptt.blockedBy||'';
    $('stop').disabled=!last;
    set('start',!online?'Mode offline':requested?'Select Manual':'Select Auto');
    set('arm',last?.ptt.armed&&online?'PTT armed':'Arm PTT');
    const canSave=can&&!requested&&last.mode==='manual'&&last.ptt.released&&!last.ptt.armed;
    $('apply').disabled=!canSave;
    $('disable').disabled=!canSave;
    $('disable').hidden=!last?.config.receiverDesk;
    const k=last?.atem.keys, fill=online&&last.config.receiverDesk&&last.atem.connected&&k?.live?k.fill?.[0]:null;
    const off=k?.air?.[0]===false;
    set('fillState',fill==null?'KEY 1 fill unavailable':fill===3?'KEY 1 · RX1 confirmed':off?'KEY 1 · '+name(fill):'Take KEY 1 off air to assign');
    $('fillState').classList.toggle('good',fill===3);
    const f3=online&&last.config.receiverDesk&&last.atem.connected&&k?.live?k.fill?.[2]:null;
    const off3=k?.air?.[2]===false;
    set('fill3',f3==null?'KEY 3 fill unavailable':f3===1?'KEY 3 · PC1 confirmed':off3?'KEY 3 · '+name(f3):'Take KEY 3 off air to assign');
    $('fill3').classList.toggle('good',f3===1);
    $('assign3').hidden=f3===1;
    $('assign3').disabled=!canSave||f3==null||!off3||!k?.ready||f3===1;
    $('assign').hidden=fill===3;
    $('assign').disabled=!canSave||fill==null||!off||!k?.ready||fill===3;
    if(!canSave||!$('settings').open)set('configNote',canSave?'':(!online?'Controller unavailable.':'Select Manual and verify OUT1 release before editing.'));
  }
  function render(){
    controls();
    const s=last||{},a=s.atem||{},d=s.desk||{},p=s.ptt||{},cfg=s.config||{};
    const enabled=online&&cfg.receiverDesk,auto=enabled&&s.mode==='auto';
    const live=online&&a.connected&&a.keys?.live&&a.transport==='Ethernet';
    const order=enabled?d.order:[];
    const [one]=order, newest=order[order.length-1];
    const phase=auto?d.phase:'paused';
    const phaseNote={
      paused:'Routing paused. Start with RX1 or PC1 alone.',
      waiting:'Clear all locks, then key RX1 or PC1 alone.',
      single:name(one)+' is on Program with DSK 1.',
      multi:order.includes(3)&&order.includes(1)?'RX1 on KEY 1. PC1 on Preview. KEY 3 is off.':
        (order.includes(3)?'RX1 on KEY 1. ':order.includes(1)?'PC1 on KEY 3. ':'')+name(newest)+' is the newest lock on Preview.',
      countdown:'RX1 remains. KEY 4 is on until the timer expires or a new lock arrives.',
      idle:'MP1 is on Program. Start with RX1 or PC1 alone.',
      expired:'PTT timeout reached. Select Manual and re-arm to enable transmission.'
    };
    set('reason',!online?'Controller unavailable. Check OUT1 at the transmitter.':
      !enabled?'Open Setup to select the six-source profile.':
      d.autoPending?'Auto requested · waiting for ATEM and desk checks':d.pending?'Waiting for ATEM feedback · target '+name(d.targetProgram)+(d.targetPreview?' / Preview '+name(d.targetPreview):''):
      phaseNote[phase]);
    set('mode',!online?'Offline':!enabled?'Other profile':d.autoPending?'Auto pending':!auto?'Manual':p.armed?'Auto + PTT':'Auto');
    const pin=d.in8Known?(d.in8Closed?'closed':'open'):'unknown';
    set('switchState',online&&enabled?'IN8 '+pin+' · '+(d.modeOrigin||'Boot'):'');
    $('mode').title='Changed by '+(d.modeOrigin||'Boot')+' · IN8 '+pin;
    if(demo)set('simulateMode',d.in8Closed?'Open IN8':'Close IN8');
    set('link',live?(small()?'ATEM':demo?'ATEM simulated':'ATEM connected'):online?'ATEM offline':'Offline');
    $('link').classList.toggle('good',!!live);
    const problem=err||(!online?'No current readback. Do not rely on the last displayed state.':
      p.fault?'OUT1 fault. Verify physical release and the hardware cutoff before rearming.':
      d.blockedBy||(enabled&&!d.key1Ready?'Check KEY 1 fill. Select RX1 (SDI 3) before Multi View.':'')||(!auto&&!p.ready?p.blockedBy:'')||'');
    $('alert').hidden=!problem;set('alert',problem);
    for(const id of ['program','preview']){
      const n=live?a[id]:null;
      const caption=n==null?'No readback':n===7?'SDI 7 · ATEM loopback':n===3010?'Media Player 1 · Fill':
        n>=3&&n<=6?'SDI '+n+(n===3&&a.program===7?' · KEY 1':n===newest&&id==='preview'?' · Latest lock':''):n===1?'HDMI 1 · Pi 4':n===2?'SDI 2 · Diablo / DTA-2178':'ATEM '+n;
      bus(id,n!=null,name(n),caption);
    }
    const output=!online?'—':p.fault?'Fault':p.applied?'Keyed':p.armed?'Armed':p.released?'Released':'Releasing';
    $('out').classList.toggle('active',online&&p.applied);
    bus('out',online,output,!online?'Unknown':p.fault?'Check physical release':p.applied?'PTT applied · RF unverified':p.armed?(d.session?'Waiting for route':'RX1 or PC1 first'):p.released?(auto?'Select Manual to arm':'Disarmed'):'Verify release');
    set('locks',enabled?order.length+' of 6 locked':'GPIO');
    rx.forEach((item,i)=>{
      const input=s.inputs?.[i],rank=order.indexOf(i+1);
      const valid=enabled&&input?.enabled&&input.known;
      const locked=valid&&input.locked;
      item.classList.toggle('locked',!!locked);
      item.querySelector('.led').textContent=!valid?'Unknown':input.qualifying?'Filtering':locked?'Locked':'No lock';
      const atPreview=live&&a.program===7&&a.preview===i+1;
      item.classList.toggle('route',locked&&atPreview);
      const r=item.querySelector('.role');
      r.hidden=rank<0;
      r.classList.toggle('route',!!atPreview);
      r.textContent=phase==='waiting'?'Waiting':live&&a.program===i+1?'Program':
        atPreview?(i===2&&a.keys.air[0]?'KEY 1 · PVW':'Preview'):
        live&&i===2&&a.keys.air[0]?'KEY 1':live&&i===0&&a.keys.air[2]?'KEY 3':rank===0?'First':'Lock '+(rank+1);
      item.title=valid?'GPIO '+input.gpio+' · '+(input.activeHigh?'active high':'active low'):'';
      if(i===1) {
        item.querySelector('.pin').textContent=d.pc2TCP?'TCP → SDI 2':'IN2 → SDI 2';
        if(d.pc2TCP) {
          item.title='FFmpeg ready · '+(d.pc2LeaseMs||0)+' ms left · IN2 unused';
          if(!d.pc2KeyReady)item.querySelector('.led').textContent='No key';
          else if(!input?.qualifying) item.querySelector('.led').textContent=locked?'Ready':'Idle';
        }
      }
      if(demo)item.setAttribute('aria-pressed',!!locked);
    });
    const values=live?[a.dsk[0]?.onAir,...a.keys.air]:[];
    keys.forEach((item,i)=>{
      const v=values[i];
      item.classList.toggle('on',v===true);
      item.querySelector('em').textContent=v==null?'—':v?'On air':'Off';
    });
    const mask=values.slice(1).reduce((m,k,i)=>m|(k?1<<i:0),0);
    const match=auto&&live&&!d.pending&&a.program===d.targetProgram&&(!d.targetPreview||a.preview===d.targetPreview)&&
      values.length===5&&values.every(v=>typeof v==='boolean')&&mask===d.targetKeys&&values[0]===d.targetDsk;
    set('sync',!live?'Unavailable':match?'Confirmed':auto?'Checking':'Readback');
    $('sync').classList.toggle('good',!!match);
    const counting=phase==='countdown',txRunning=auto&&p.armed&&d.txMs>0;
    set('timerstate',!auto?'Paused':counting?'KEY 4 on':txRunning?'PTT tail':phase==='expired'?'Elapsed':'Standby');
    set('hold',!enabled?'—':counting?time(d.returnMs):'01:00');
    set('tx',!enabled?'—':!p.armed?(phase==='expired'?'00:00':'Off'):txRunning?time(d.txMs):'02:00');
    $('holdbar').value=counting?d.returnMs:0;
    $('txbar').value=txRunning?d.txMs:0;
    $('hold').classList.toggle('running',counting);
    $('tx').classList.toggle('running',!!txRunning);
    set('detail',demo?'Local simulation · No hardware connection':!online?'No feedback':
        'Mode via '+(d.modeOrigin||'Boot')+' · IN8 '+pin+'   /   ATEM '+(cfg.atemIp||'unset')+' · '+a.transport+'   /   '+(s.events[0]?.message||'Receiver desk'));
    if($('settings').open&&err)set('configNote',err);
    if(demo){ $('clear').disabled=!order.length;$('step').disabled=!counting;$('end').disabled=!txRunning;}
  }
  async function api(path,body){
    if(demo)return demo.api(path,body);
    const abort=new AbortController(), timeout=setTimeout(()=>abort.abort(),2200);
    try {
      const response=await fetch('/api/'+path,{signal:abort.signal,cache:'no-store',...(body?{
        method:'POST',headers:{'Content-Type':'application/json','X-CSRF-Token':last.csrfToken},body:JSON.stringify(body)}:{})});
      const v=await response.json();
      if(!response.ok)throw Error(v.error||'Command rejected');
      return v;
    }finally{clearTimeout(timeout);}
  }
  async function refresh(){
    const id=++pollId;clearTimeout(timer);
    try{
      const s=await api('desk');
      if(id!==pollId)return;
      if(!s.desk||!s.ptt||!s.csrfToken||!('returnMs' in s.desk))throw Error('Waveshare desk required');
      last=s;online=true;
    }catch(e){ if(id!==pollId)return;online=false; }
    if(id!==pollId)return;
    render();timer=setTimeout(refresh,demo?180:600);
  }
  async function send(path,body){
    const release=path==='ptt'&&body.action==='release';
    if(!release&&(!online||working))return;
    const id=++pressId;
    ++pollId; clearTimeout(timer);working=true;err='';controls();
    try{await api(path,body);}
    catch(e){err=(release?'Release unconfirmed. Check physical OUT1. ':'')+e.message;}
    finally{if(id===pressId){working=false;await refresh();}}
  }
  $('start').onclick=()=>send('mode',{mode:last.mode==='auto'||last.desk.autoPending?'manual':'auto',
    expectedRevision:last.desk.modeRevision,receiverDesk:true,deskRevision:"M"});
  if(demo)$('simulateMode').onclick=()=>{demo.button();refresh();};
  $('stop').onclick=()=>send('ptt',{action:'release'});
  $('arm').onclick=()=>{$('arming').reset();$('confirm').showModal();};
  $('arming').onsubmit=e=>{
    e.preventDefault();$('confirm').close();
    if(!$('arm').disabled)send('ptt',{action:'arm',receiverDesk:true,deskRevision:"M",activeHigh:$('polarity').value==='high',verified:$('verified').checked});
  };
  document.querySelectorAll('[data-close]').forEach(b=>b.onclick=()=>b.closest('dialog').close());
  $('assign3').onclick=()=>{
    const k=last.atem.keys;
    send('action',{action:'key',op:'fill',target:3,value:1,expected:k.fill[2],generation:k.generation});
  };
  $('assign').onclick=()=>{
    const k=last.atem.keys;
    send('action',{action:'key',op:'fill',target:1,value:3,expected:k.fill[0],generation:k.generation});
  };
  $('setup').onclick=()=>{
    set('configNote','');controls();
    $('ip').value=last.config.atemIp;
    for(let i=1;i<=6;i++)$('in'+i).value=last.inputs[i-1].activeHigh?'high':'low';
    const tcp=last.desk.pc2TCP;
    $('in2').disabled=!!tcp;
    $('in2').parentElement.firstChild.textContent=tcp?'PC2 · TCP (IN2 open)':'IN2 · PC2';
    $('profile').textContent=tcp?'PC2 uses TCP. IN2 polarity is ignored.':'Six sources · Multi View on SDI 7';
    $('settings').showModal();
  };
  $('config').onsubmit=e=>{
    e.preventDefault();
    const ip=$('ip').value.trim(), parts=ip.split('.');
    if(parts.length!==4||parts.some(x=>!/^\d{1,3}$/.test(x)||Number(x)>255)||+parts[0]===0||+parts[0]===127||+parts[0]>=224){
      set('configNote','Enter a unicast IPv4 address.');$('ip').focus();return;
    }
    const inputs=last.config.inputs.map((r,i)=>({...r,enabled:true,label:name(i+1),
      source:i+1,activeHigh:$('in'+(i+1)).value==='high'}));
    $('settings').close();
    send('config',{...last.config,receiverDesk:true,deskRevision:"M",atemIp:ip,atemTransport:'ethernet',port7:true,
      multiPolicy:'w6cx',acquireMs:50,releaseMs:50,respectExternalControl:true,inputs,fallbackSource:0,conflictSource:0});
  };
  $('disable').onclick=()=>{
    if(!confirm('Leave the profile? All six contacts will be disabled. Check legacy wiring and polarity in Advanced before re-enabling.'))return;
    const inputs=last.config.inputs.map((r,i)=>({...r,enabled:false,source:i<4?i+3:i+4,label:'IN'+(i+1)}));
    $('settings').close();send('config',{...last.config,receiverDesk:false,inputs});
  };
  if(demo){
    $('legacy').hidden=true;
    $('sim').hidden=$('demo').hidden=false;
    $('caution').textContent='Simulator only. These choices do not operate any hardware.';
    $('clear').onclick=()=>{demo.clear();refresh();};
    $('step').onclick=()=>{demo.skip(60000);refresh();};
    $('end').onclick=()=>{demo.skip(120000);refresh();};
    $('reset').onclick=()=>{demo.reset();err='';refresh();};
  }
  document.addEventListener('visibilitychange',()=>{if(!document.hidden&&!working)refresh();});
  refresh();
})();
