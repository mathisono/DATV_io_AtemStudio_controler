/* Local dashboard. All live state comes from /api/status. No external assets. */
(() => {
  'use strict';
  const $ = (id) => document.getElementById(id);
  const form = $('settings-form');
  const state = { status: null, reachable: false, busy: false, polling: false,
    dirty: false, formReady: false, configSignature: '', eventSignature: '',
    rebootRequired: false, reauthRequired: false };
  const stationInputs = ['', 'PC1 · Raspberry Pi 4', 'PC2 · Diablo DATV / DTA-2178',
    'RX 1', 'RX 2', 'RX 3', 'RX 4', 'MutV'];
  const production = window.createProductionPanel($, mutate, stationInputs);
  const RECEIVER_COUNT = 6;
  const FIRST_RECEIVER_SOURCE = 2;
  const ATEM_INPUT_COUNT = 10;
  const cards = [];
  const mappings = [];
  const policyText = {
    w6cx: 'Keep the first qualified receiver. On loss, take the longest-waiting lock. IN1–IN6 order breaks ties. Show DSK 1 for 5 s after the first take. After the last loss, hold for 10 s, take fallback, cue MP2 at 1:10 and release OUT1 at 4:10.',
    round_robin: 'Rotate between qualified, enabled inputs. The interval starts when more than one input is qualified.',
    priority: 'Select the qualified, enabled input with the lowest priority number. The interval is not used.',
    conflict: 'If two or more inputs remain qualified for the full delay, take the selected source. A single remaining qualified input resumes normal selection.'
  };
  const automaticReasonText = {
    first_lock: 'Holding the first qualified receiver. Others wait in lock order.',
    manual: 'Automatic routing is paused. Resume auto when ready.',
    single_lock: 'Following the one receiver with a qualified GPI input.',
    round_robin: 'Multiple GPI inputs are qualified. Rotating through their mapped sources.',
    conflict_wait: 'Multiple GPI inputs are qualified. Waiting for the delay before taking the selected source.',
    conflict_output: 'Multiple qualified inputs persisted through the delay. Holding the selected source.',
    no_lock_fallback: 'No enabled GPI input is qualified. Using the fallback source.',
    priority: 'Multiple GPI inputs are qualified. Following the highest-priority input.'
  };

  function inputName(source, station) {
    if (source === 0) return 'Black';
    const label = station ? stationInputs[source] : (source === 1 ? 'Raspberry Pi' : '');
    return 'Input ' + source + (label ? ' · ' + label : '');
  }
  function sourceOptions(select, firstSource) {
    for (let source = firstSource; source <= ATEM_INPUT_COUNT; source++) {
      const option = document.createElement('option');
      option.value = String(source);
      option.textContent = inputName(source, false);
      select.appendChild(option);
    }
  }

  for (let index = 0; index < RECEIVER_COUNT; index++) {
    const card = $('input-template').content.firstElementChild.cloneNode(true);
    card.querySelector('.input-number').textContent = `RECEIVER ${index + 1}`;
    card.querySelector('.input-label').textContent = `Receiver ${index + 1}`;
    card.querySelector('.input-route').textContent = 'Waiting for mapping';
    card.querySelectorAll('[data-action]').forEach((button) => { button.dataset.receiver = String(index); });
    $('inputs').appendChild(card);
    cards.push(card);
    const mapping = $('mapping-template').content.firstElementChild.cloneNode(true);
    mapping.querySelector('h3').textContent = `Receiver ${index + 1}`;
    for (const key of ['label', 'source', 'priority', 'enabled', 'active-high']) {
      const field = mapping.querySelector(`.map-${key}`);
      field.name = `receiver-${index}-${key}`;
      field.setAttribute('aria-label', `Receiver ${index + 1} ${key === 'active-high' ? 'GPIO HIGH means asserted' : key.replace('-', ' ')}`);
    }
    sourceOptions(mapping.querySelector('.map-source'), FIRST_RECEIVER_SOURCE);
    $('input-settings').appendChild(mapping);
    mappings.push(mapping);
  }
  document.querySelectorAll('.source-select').forEach((select) => sourceOptions(select, 0));

  function field(name) { return form.elements.namedItem(name); }
  function number(value, fallback = 0) { return Number.isFinite(Number(value)) ? Number(value) : fallback; }
  function duration(ms) {
    const seconds = Math.max(0, Math.ceil(number(ms) / 1000));
    return `${Math.floor(seconds / 60)}:${String(seconds % 60).padStart(2, '0')}`;
  }
  function uptime(ms) {
    let seconds = Math.floor(Math.max(0, number(ms)) / 1000);
    const days = Math.floor(seconds / 86400);
    seconds %= 86400;
    const hours = Math.floor(seconds / 3600);
    const minutes = Math.floor((seconds % 3600) / 60);
    return `${days ? `${days}d ` : ''}${hours}h ${minutes}m`;
  }
  function eventTime(ms) {
    const total = Math.floor(Math.max(0, number(ms)) / 1000);
    return `${String(Math.floor(total / 3600)).padStart(2, '0')}:${String(Math.floor(total / 60) % 60).padStart(2, '0')}:${String(total % 60).padStart(2, '0')}`;
  }
  function sourceLabel(source, inputs) {
    if (source == null) return 'Waiting for the switcher';
    if (source === 0) return 'Internal black source';
    if (state.status?.config?.port7 && source >= 1 && source <= ATEM_INPUT_COUNT) {
      return source === 7 ? 'MutV · SDI 7' : stationInputs[source] || 'Unassigned';
    }
    if (source === 1) return 'Raspberry Pi · HDMI';
    if (source === 3020) return 'Media Player 2 · ID clip';
    if (source === 10 && state.status?.config?.multiPolicy === 'w6cx') return 'Multiview · SDI 10';
    const mapped = (inputs || []).filter((input) => input.source === source);
    return mapped.length ? mapped.map((input) => input.label || `Receiver ${input.index + 1}`).join(' / ') : `ATEM source ${source}`;
  }
  function notify(message, type = 'success') {
    $('notification-text').textContent = message;
    $('notification').className = `notice ${type}`;
    $('notification').hidden = false;
  }
  function setLight(id, condition) {
    $(id).className = `status-light ${condition ? 'good' : 'bad'}`;
  }
  function chooseTab(tab) {
    if (!['control', 'setup', 'production', 'macros'].includes(tab)) return;
    $('view-macros').hidden = tab !== 'macros';
    $('view-production').hidden = tab !== 'production';
    document.querySelector('.page-heading h1').textContent =
      tab === 'macros' ? 'Macros' : tab === 'production' ? 'Production' : tab === 'setup' ? 'Controller setup' : 'Receiver routing';
    document.querySelectorAll('[data-tab]').forEach((button) => {
      const active = button.dataset.tab === tab;
      button.classList.toggle('active', active);
      if (active) button.setAttribute('aria-current', 'page');
      else button.removeAttribute('aria-current');
    });
    $('view-control').hidden = tab !== 'control';
    $('view-setup').hidden = tab !== 'setup';
    updateAvailability();
  }

  function needsSource(action) {
    return ['program', 'preview', 'mix'].includes(action);
  }

  function actionSource(button) {
    const value = button.closest('.manual-source') ? $('manual-source').value : button.dataset.source;
    return value === '' ? NaN : Number(value);
  }

  let lastKeyPoll = 0;
  const keyNames = {0:'Black',1000:'Bars',2001:'Color 1',2002:'Color 2',
    3010:'MP1 fill',3011:'MP1 key',3020:'MP2 fill',3021:'MP2 key'};
  const fillIds = [0,1,2,3,4,5,6,7,8,9,10,1000,2001,2002,3010,3011,3020,3021];
  function fillName(id) {
    if (id == null) return 'No readback';
    if (keyNames[id]) return keyNames[id];
    if (state.status?.config?.port7 && stationInputs[id])
      return id + ' · ' + (id === 1 ? 'Raspberry Pi 4' : id === 2 ? 'Diablo DATV' : stationInputs[id]);
    return 'Input ' + id;
  }
  const upstream = Array.from({length:4}, (_, i) => {
    const card = $('usk-template').content.firstElementChild.cloneNode(true);
    const title = 'KEY ' + (i + 1);
    card.querySelector('h3').textContent = title;
    const choice = card.querySelector('select');
    const [apply, cut, fade] = card.querySelectorAll('button');
    choice.setAttribute('aria-label', title + ' fill source');
    card.setAttribute('aria-label',title);
    card.id = 'usk-' + (i+1);
    $('usk-grid').appendChild(card);
    const pending = {card, choice, apply, cut, fade, dirty:false, revision:null};
    choice.addEventListener('change', () => {
      pending.dirty = true;
      updateAvailability();
    });
    for (const [button, op] of [[cut,'cut'],[fade,'fade'],[apply,'fill']]) {
      button.addEventListener('click', () => {
        const k = state.status?.atem?.keys;
        if (button.disabled || !k?.ready || !k.live || Date.now() - lastKeyPoll > 2500) return;
        const expected = op === 'fill' ? k.fill[i] : Number(k.air[i]);
        const value = op === 'fill' ? Number(choice.value) : 1 - expected;
        const body = {action:'key', op, target:i+1, expected, value, generation:k.generation};
        if (op === 'fade') body.frames = Number($('usk-frames').value);
        mutate('/api/action',body,title + ' requested. Waiting for tally.', () => {
          pending.dirty = false;
        });
      });
    }
    return pending;
  });
  function renderKeys(canControl) {
    const a = state.status?.atem;
    const k = a?.keys;
    $('upstream-panel').hidden = !k;
    if (!k) return;
    const live = state.reachable && k.live && Date.now() - lastKeyPoll <= 2500;
    const ready = canControl && live && k.ready && !k.target;
    const badge = $('usk-link');
    badge.textContent = live ? 'ETHERNET LIVE' : 'NO ETHERNET FEEDBACK';
    badge.className = 'badge ' + (live ? 'good' : 'warning');
    $('usk-frames').disabled = !ready || !k.fadeReady;
    const note = $('usk-note');
    note.classList.toggle('key-warning', !live || k.aligned === false || Boolean(k.error));
    note.textContent = !live ? (a.hybrid ? 'Keys unavailable. Receiver routing uses the separate GVG link.' : 'Waiting for fresh ATEM readback.') :
      a.connected && k.aligned === false ? 'GVG and Ethernet buses disagree. Wait for matching Program and Preview, then verify both links go to the same ATEM.' :
      k.error || (k.target ? 'KEY ' + k.target + ' · ' + k.phase :
      !a.connected ? 'Waiting for the primary switcher link.' :
      !k.fadeReady ? 'Fade unavailable. Check M/E status, transition preview, both DSK ties and routing.' :
      'Cut, fade and fill keep Auto and PTT active. Apply changes the fill immediately, even on air.');
    for (const [i, r] of upstream.entries()) {
      const {card,choice,apply,cut,fade} = r;
      const air = live && typeof k.air?.[i] === 'boolean' ? k.air[i] : null;
      const fill = live ? k.fill?.[i] : null;
      const active = live && k.target === i+1;
      const revision = [k.generation,state.status.config.port7,live,fill].join('/');
      if (r.revision !== revision) {
        r.revision = revision;
        r.dirty = false;
        const ids = fill != null && !fillIds.includes(fill) ? [fill,...fillIds] : fillIds;
        choice.replaceChildren(...ids.map(id => new Option(fillName(id),String(id))));
        choice.value = fill == null ? '' : String(fill);
      }
      card.classList.toggle('hot',air === true);
      const tally = card.querySelector('.badge');
      tally.textContent = air == null ? 'UNKNOWN' : air ? 'ON AIR' : 'OFF AIR';
      tally.className = 'badge ' + (air == null ? 'warning' : air ? 'on-air' : 'muted');
      card.querySelector('.usk-read').textContent = active ? k.phase : 'Fill · ' + fillName(fill);
      choice.disabled = !ready || fill == null || air == null;
      apply.disabled = choice.disabled || !r.dirty || Number(choice.value) === fill;
      cut.disabled = !ready || air == null;
      fade.disabled = cut.disabled || !k.fadeReady;
      cut.textContent = air == null ? 'Cut' : air ? 'Cut off' : 'Cut on';
      fade.textContent = air == null ? 'Fade' : air ? 'Fade out' : 'Fade in';
      for (const b of [apply,cut,fade]) b.setAttribute('aria-label','KEY ' + (i+1) + ' ' + b.textContent);
    }
  }

  function createMacroPanel() {
    const tab = document.querySelector('[data-tab="macros"]');
    const ops = ['Keep','On','Off','Timed'];
    const events = ['Button only','RX 1 on Program','RX 2 on Program','RX 3 on Program','RX 4 on Program',
      'Last receiver lost','10 s idle','DSK 1 on air','70 s idle'];
    const padNumber = i => String(i+1).padStart(2,'0');
    let selected = 0, revision = 0, dirty = false, allowed = false, canRun = false, editable = false;
    const assignment = i => state.status?.macros?.pads?.[i];
    const timed = p => Boolean(p?.pulse);
    const assigned = p => Boolean(p?.show || p?.hide || p?.pulse || p?.slot);
    const desc = p => {
      if (!assigned(p)) return 'Assign a shortcut';
      if (p.slot) return 'ATEM slot ' + p.slot + ' · Manual';
      const keys = [];
      for (let i=0;i<4;++i) {
        const bit = 1<<i;
        const action = p.show&bit ? 'on' : p.hide&bit ? 'off' : p.pulse&bit ? p.seconds+' s' : '';
        if (action) keys.push((i+1)+' '+action);
      }
      return 'KEY ' + keys.join(' · ');
    };
    const button = (where, cls, layout, handler) => {
      const b = document.createElement('button');
      b.type='button'; b.className=cls; b.innerHTML=layout; b.onclick=handler;
      $(where).appendChild(b);
      return b;
    };
    const rows = [], pads = [], steps = [];
    function choose(i) {
      if (i!==selected && dirty && !window.confirm('Discard the unsaved changes to this shortcut?')) return;
      if (i!==selected || !dirty) { selected=i; load(); }
      chooseTab('macros');
      if (window.innerWidth < 750) $('mk-title').scrollIntoView?.({block:'start'});
    }
    function run(i) {
      const m=state.status?.macros, p=assignment(i);
      if (!canRun || !p || Date.now()-lastKeyPoll>2500 || !assigned(p) || pads[i].disabled) return;
      if (p.slot && (!m.manual || !window.confirm('Run ATEM slot '+p.slot+' ('+(m.names?.[p.slot] || p.name)+')? This can change Program.'))) return;
      mutate('/api/action',{action:'macroPad',op:'run',pad:i+1,revision:m.revision,
        generation:state.status.atem.keys.generation,...(p.slot ? {confirmSlot:p.slot} : {})},'Shortcut requested.');
    }
    for (let i=0;i<8;i++) {
      const layout='<span class="mk-no">'+padNumber(i)+'</span><span class="mk-copy"><strong></strong><small></small></span><span class="mk-mark"></span>';
      pads.push(button('quick-grid','quick-pad',layout,()=>assigned(assignment(i))?run(i):choose(i)));
      rows.push(button('mk-list','mk-row',layout,()=>choose(i)));
    }
    for (let i=0;i<4;i++) {
      const row=document.createElement('div');
      row.className='mk-step';
      row.innerHTML='<span><i></i>KEY '+(i+1)+'</span><small></small><select aria-label="KEY '+(i+1)+' action"></select>';
      const input=row.querySelector('select');
      ops.forEach((op,j)=>input.add(new Option(op,String(j))));
      $('mk-steps').appendChild(row);
      steps.push(input);
    }
    events.forEach((item,j)=>$('mk-trigger').add(new Option(item,String(j))));
    function slotOptions(node, pairs, desired) {
      const sig=JSON.stringify(pairs);
      if (sig!==node.dataset.items) {
        const old=node.value;
        node.replaceChildren(new Option(pairs.length?'Select slot…':'No slots available',''));
        pairs.forEach(([v,name])=>node.add(new Option(name,String(v))));
        node.dataset.items=sig;
        if (pairs.some(([v])=>String(v)===old)) node.value=old;
      }
      if (desired!=null) node.value=String(desired || '');
    }
    function slots(m,p,desired) {
      const full=[],empty=[];
      (p.macroSlots||[]).forEach((kind,i)=>{
        if (kind===2) full.push([i+1,(i+1)+' · '+(m.names?.[i+1] || 'ATEM macro')]);
        if (kind===1) empty.push([i+1,'Empty slot '+(i+1)]);
      });
      slotOptions($('mk-play'),full); slotOptions($('mk-record'),empty);
      const saved=desired ?? Number($('mk-slot').value);
      if (saved && !full.some(([v])=>v===saved)) full.push([saved,saved+' · Unavailable']);
      slotOptions($('mk-slot'),full,desired);
    }
    function load() {
      const p=assignment(selected);
      if (!p) return;
      dirty=false; revision=state.status.macros.revision;
      $('mk-name').value=p.name;
      $('mk-type').value=p.slot?'native':assigned(p)?'overlay':'empty';
      steps.forEach((e,i)=>e.value=String(p.show&(1<<i)?1:p.hide&(1<<i)?2:p.pulse&(1<<i)?3:0));
      $('mk-hold').value=String(p.seconds || 5);
      $('mk-trigger').value=String(p.trigger);
      slots(state.status.macros,state.status.atem.production||{},p.slot);
    }
    function draft() {
      const type=$('mk-type').value;
      const p={name:'',show:0,hide:0,pulse:0,seconds:0,slot:0,trigger:0};
      if (type==='empty') return p;
      p.name=$('mk-name').value.trim();
      if (type==='native') p.slot=Number($('mk-slot').value);
      else {
        steps.forEach((e,i)=>{ const k=['','show','hide','pulse'][Number(e.value)]; if (k) p[k]|=1<<i; });
        if (p.pulse) p.seconds=Number($('mk-hold').value);
        p.trigger=Number($('mk-trigger').value);
      }
      return p;
    }
    function renderDraft() {
      const m=state.status?.macros;
      if (!m) return;
      const p=draft(), type=$('mk-type').value;
      const native=type==='native', active=type==='overlay';
      $('mk-title').textContent='Shortcut '+padNumber(selected)+(dirty?' · Edited':'');
      $('mk-kind').textContent=native?'MANUAL ONLY':active?'OVERLAY':'UNASSIGNED';
      $('mk-kind').className='badge '+(native?'warning':active?'good':'muted');
      $('mk-overlay').hidden=!active;
      $('mk-slot-area').hidden=!native;
      $('mk-name').disabled=type==='empty';
      $('mk-hold').disabled=!active || !timed(p);
      $('mk-run').disabled=dirty || !assigned(assignment(selected)) || pads[selected].disabled;
      $('mk-reset').disabled=!dirty && revision===m.revision;
      const conflict=p.trigger && m.pads.some((q,j)=>j!==selected && q.trigger===p.trigger);
      const problem=revision!==m.revision?'Shortcuts changed elsewhere. Revert to load the saved assignment.':
        !editable ? 'Save changes with Auto paused, PTT released and macros idle.' :
        type!=='empty' && (!p.name || new Blob([p.name]).size>32)?'Use a label of 1–32 bytes.':
        active && !assigned(p)?'Choose at least one key action.':
        timed(p) && (!Number.isInteger(p.seconds) || p.seconds<1 || p.seconds>60)?'Choose a hold of 1–60 whole seconds.':
        conflict?'Another shortcut uses that trigger.':
        native && state.status.atem.production?.macroSlots?.[p.slot-1]!==2?'Choose an available ATEM slot.':'';
      $('mk-save').disabled=!dirty || Boolean(problem);
      $('mk-hint').textContent=problem || (dirty?'Saving changes this button for all operators.':'Saved assignments are shared by all operators.');
    }
    $('mk-form').oninput=$('mk-form').onchange=()=>{dirty=true;renderDraft();};
    $('mk-form').onsubmit=e=>{
      e.preventDefault(); renderDraft();
      if ($('mk-save').disabled) return;
      const value=draft();
      if (!assigned(value) && !window.confirm('Clear shortcut '+padNumber(selected)+'?')) return;
      const id=selected;
      mutate('/api/action',{action:'macroPad',op:'save',pad:id+1,revision,assignment:value},'Shortcut saved.',
        ()=>{if(id===selected && JSON.stringify(value)===JSON.stringify(draft())) dirty=false;});
    };
    $('mk-reset').onclick=()=>{load();updateAvailability();};
    $('mk-run').onclick=()=>run(selected);
    $('quick-edit').onclick=()=>choose(selected);
    $('mk-back').onclick=()=>chooseTab('control');
    $('quick-stop').onclick=$('mk-end').onclick=()=> {
      if (allowed && Date.now()-lastKeyPoll<=2500)
        mutate('/api/action',{action:'macroPad',op:'stop',token:state.status.macros.token},'Ending timed overlay.');
    };
    function nativeCommand(control,value) {
      if (!allowed || !Number.isInteger(value) || Date.now()-lastKeyPoll>2500) return;
      if (value>0 && !window.confirm(control==='macro' ? 'Run slot '+value+'? This can change Program.' :
          'Record switcher actions in empty slot '+value+' until you stop recording?')) return;
      mutate('/api/action',{action:'production',control,target:1,value,generation:state.status.atem.keys.generation},'Command requested.');
    }
    $('mk-play-go').onclick=()=>nativeCommand('macro',Number($('mk-play').value));
    $('mk-record-go').onclick=()=>nativeCommand('macroRecord',Number($('mk-record').value));
    $('mk-continue').onclick=()=>nativeCommand('macro',-1);
    $('mk-stop').onclick=()=>nativeCommand('macro',0);
    $('mk-record-end').onclick=()=>nativeCommand('macroRecord',0);
    $('mk-record').onchange=$('mk-play').onchange=()=>updateAvailability();
    function refresh(canWrite,canControl) {
      const s=state.status,m=s?.macros;
      const visible=Array.isArray(m?.pads) && m.pads.length===8;
      tab.hidden=!visible; $('macro-panel').hidden=!visible;
      if (!visible) return;
      const a=s.atem,k=a.keys;
      const live=state.reachable && Boolean(k?.live) && Date.now()-lastKeyPoll<=2500;
      const p=live ? a.production || {} : {};
      const running=p.macro?.[0],rec=p.macroRecord?.[0],waiting=p.macroWaiting?.[0];
      const idle=rec===0 && running===0;
      allowed=canControl && live && k.aligned!==false;
      canRun=allowed && m.ready && !m.pending && idle && !m.active;
      editable=canWrite && !s.capabilities?.monitorOnly && m.manual && !m.active && !running && !rec && !m.pending;
      if (!dirty && revision!==m.revision) load();
      slots(m,p);
      const seconds=Math.ceil(m.remainingMs/1000);
      const end=m.active && timed(assignment(m.active-1));
      const message=!k?'Choose Ethernet or Hybrid in Setup for macro control.':!live?'Ethernet readback unavailable. Verify keys on the ATEM.':
        !a.connected?'Waiting for the primary switcher link.':k.aligned===false?'Waiting for matching Program and Preview.':
        (m.active?'Shortcut '+padNumber(m.active-1)+' · ':'')+m.detail+(seconds?' · '+seconds+' s':'');
      $('mk-feedback').textContent=message;
      $('mk-program').textContent=state.reachable && a.connected && a.program!=null?'PGM · '+inputName(a.program,s.config.port7):'PGM · Unknown';
      $('mk-route').textContent= !state.reachable?'OFFLINE':s.mode==='auto'?(s.ptt?.armed?'AUTO + PTT ARMED':'VIDEO AUTO'):'MANUAL';
      $('mk-route').className='badge '+(s.mode==='auto'&&state.reachable?'good':'muted');
      $('quick-state').textContent=!live?'OFFLINE':m.active?'OVERLAY '+padNumber(m.active-1):rec?'RECORDING':waiting?'WAITING':running?'RUNNING':m.pending?'PENDING':canRun?'READY':'STANDBY';
      $('quick-state').className='badge '+(live && (canRun || m.active)?'good':'warning');
      $('quick-note').textContent=message==='Ready' ? 'Overlays keep Auto and PTT active. Amber buttons run stored ATEM macros in manual mode only.' : message;
      $('mk-count').textContent=m.pads.filter(assigned).length+' / 8 assigned';
      for (const id of ['quick-stop','mk-end']) { $(id).hidden=!end; $(id).disabled=!allowed; }
      m.pads.forEach((q,i)=>{
        const isActive=live && (q.slot?running===q.slot:m.active===i+1);
        const has=assigned(q);
        const known=!q.slot && steps.every((_,j)=>!((q.show|q.hide|q.pulse)&(1<<j)) || typeof k?.air?.[j]==='boolean');
        pads[i].disabled=has ? !canRun || (q.slot ? !m.manual || p.macroSlots?.[q.slot-1]!==2 : !known) : !canWrite;
        for (const b of [pads[i],rows[i]]) {
          b.querySelector('strong').textContent=q.name || 'Unassigned';
          b.querySelector('small').textContent=desc(q);
          b.classList.toggle('is-native',Boolean(q.slot));
          b.classList.toggle('is-active',Boolean(isActive));
          b.classList.toggle('is-empty',!has);
          b.querySelector('.mk-mark').textContent=isActive?(seconds && !q.slot?seconds+' s':'Live'):
            !has?'+':q.slot?'ATEM':q.trigger?'Auto':b===rows[i]?'Key':'▶';
          b.title=q.trigger?'Trigger · '+events[q.trigger]:desc(q);
        }
        rows[i].setAttribute('aria-pressed',String(selected===i));
      });
      steps.forEach((input,i)=>{
        const row=input.parentNode;
        const air=live?k.air?.[i]:null;
        row.querySelector('small').textContent=fillName(live?k.fill?.[i]:null);
        const led=row.querySelector('i');
        led.className=air===true?'mk-hot':air===false?'mk-cold':'';
        led.title=air===true?'On air':air===false?'Off air':'Unknown';
        led.parentNode.setAttribute('aria-label','KEY '+(i+1)+' '+led.title);
      });
      $('mk-native-state').textContent=!live?'UNKNOWN':rec?'RECORDING · '+rec:waiting?'WAITING · '+running:running?'RUNNING · '+running:m.pending?'AWAITING FEEDBACK':idle?'IDLE':'UNKNOWN';
      $('mk-native-state').className='badge '+(rec?'on-air':waiting?'warning':running?'good':'muted');
      $('mk-library-note').textContent=!m.manual?'Playback and recording require manual mode with PTT released.':'Recording uses empty slots only.';
      const deck=allowed && k.ready && !a.pendingCommands && !m.active;
      $('mk-record').disabled=$('mk-play').disabled=!deck || !idle || m.pending;
      $('mk-play-go').disabled=!canRun || !m.manual || !$('mk-play').value;
      $('mk-record-go').disabled=!canRun || !m.manual || !$('mk-record').value;
      $('mk-stop').disabled=!deck || !(running>0);
      $('mk-continue').disabled=!deck || !waiting || !m.manual || m.pending;
      $('mk-record-end').disabled=!deck || !(rec>0);
      renderDraft();
    }
    return {refresh};
  }

  const macroPanel = createMacroPanel();

  function updateAvailability() {
    const status = state.status;
    const canWrite = state.reachable && Boolean(status && status.csrfToken) && !state.busy && !state.reauthRequired;
    const canControl = canWrite && !status.capabilities?.monitorOnly && Boolean(status.atem?.connected);
    const atem = status?.atem || {};
    const direct = atem.transport === 'RS-422';
    const s3 = status?.capabilities?.s3Remote === true;
    const serialS3 = direct && s3;
    $('atem-transport-field').hidden = !s3;
    $('port7-profile').hidden = !s3;
    field('atemTransport').disabled = !s3;
    const hybrid = atem.hybrid === true;
    const keyBusy = Boolean(atem.keys?.target || status?.macros?.active);
    macroPanel.refresh(canWrite, canControl);
    renderKeys(canControl && !status?.macros?.active);
    production.update(status, state.reachable, canControl && (!direct || hybrid) &&
      !atem.pendingCommands && !keyBusy && (!atem.keys || atem.keys.ready));
    const limit = atem.maxSource ?? ATEM_INPUT_COUNT;
    $('manual-source').disabled = !canControl;
    for (const option of $('manual-source').options) {
      if (option.value === '') continue;
      const id = Number(option.value);
      const name = inputName(id, status?.config?.port7);
      if (name !== option.textContent) option.textContent = name;
      option.disabled = id > limit;
    }
    document.querySelectorAll('[data-action]').forEach((button) => {
      const action = button.dataset.action;
      const source = actionSource(button);
      const key = action.startsWith('dsk') ? atem.dsk?.[Number(action[3]) - 1] : null;
      button.hidden = (direct && ['cut', 'auto', 'ftb'].includes(action)) ||
        (serialS3 && (action === 'mix' || (!hybrid && action.startsWith('dsk2'))));
      button.disabled = !canControl || button.hidden || (keyBusy && action !== 'preview') ||
        (hybrid && action.startsWith('dsk2') && !atem.keys?.ready) ||
        (serialS3 && (atem.pendingCommands || atem.inTransition || (key && key.tied !== false))) ||
        (needsSource(action) && (!Number.isInteger(source) || source < 0 || source > limit)) ||
        (action === 'mix' && Boolean(atem.inTransition)) ||
        (action.startsWith('dsk') && (!key || key.inTransition));
    });
    const usb = usbTransport(status);
    const station = status?.config?.multiPolicy === 'w6cx';
    $('resume-auto').textContent = station && status.ptt ? 'Video auto only' : 'Resume auto';
    $('resume-auto').disabled = !canControl || Boolean(status?.macros?.pending || status?.macros?.active || atem.production?.macro?.[0] || atem.production?.macroRecord?.[0]) || status.mode === 'auto' || usb?.fresh === false ||
      (serialS3 && Boolean(atem.pendingCommands)) ||
      (station && (!atem.dsk?.[0] || atem.dsk[0].inTransition ||
        (serialS3 ? atem.dsk[0].tied !== false : direct || !atem.version)));
    const tx = status?.ptt;
    const releasing = tx && !tx.armed && (tx.released === false || tx.applied);
    $('tx-bar').hidden = !tx || ((!station || $('view-control').hidden) && !tx.armed && !releasing && !tx.fault);
    if (tx) {
      const warning = !state.reachable || tx.fault;
      $('tx-state').textContent = warning ? 'CHECK OUTPUT' : releasing ? 'RELEASING' :
        tx.applied ? 'PTT REQUESTED' : tx.armed ? 'ARMED' : 'DISARMED';
      $('tx-state').className = 'badge ' + (warning || releasing ? 'warning' : tx.applied ? 'on-air' : tx.armed ? 'good' : 'muted');
      $('tx-level').hidden = $('tx-arm').hidden = !station || tx.armed;
      const ready = canControl && station && tx.ready && !releasing && !tx.armed;
      if (!state.reachable || !tx.ready || tx.armed || releasing) $('tx-level').value = '';
      $('tx-arm').disabled = !ready || !$('tx-level').value;
      $('tx-level').disabled = !ready;
      $('tx-release').disabled = !canWrite;
      $('tx-note').textContent = !state.reachable ? 'OUT1 state unknown. Check the independent cutoff.' :
        tx.fault && !tx.released ? 'Release unconfirmed. Check the independent cutoff and physical output.' :
        tx.fault ? 'Previous fault. Verify physical release and cutoff before rearming. ' + (tx.blockedBy || '') :
        releasing ? 'Waiting for P0 input-mode readback. Verify physical release.' :
        tx.armed ? 'Verify the physical output separately. Release also pauses routing.' :
        tx.ready ? 'Confirm OUT1 polarity and independent cutoff before arming. Video auto only leaves PTT disarmed.' :
        tx.blockedBy || 'Pause Auto, untie DSK 1 and turn it off, then load a clip in Player 2.';
    }
    if (!state.reachable) $('station-sequence').textContent = '';
    $('pause-auto').disabled = !canWrite || status.mode !== 'auto';
    $('settings-fields').disabled = !canWrite || !state.formReady || !!status?.config?.receiverDesk;
    $('save-settings').disabled = !canWrite || !state.dirty;
    if (status?.config?.receiverDesk) {
      $('resume-auto').disabled=$('tx-arm').disabled=$('tx-level').disabled=$('save-settings').disabled=true;
      $('tx-note').textContent='Use Receiver desk to start automatic switching or arm PTT.';
    }
    $('discard-settings').disabled = !canWrite || !state.dirty;
    $('restart-controller').disabled = !canWrite;
    const wiredOnly = status?.capabilities?.wiredOnly === true;
    const osNetworking = status?.capabilities?.osNetworking === true;
    for (const name of ['hostname', 'wifiSsid', 'wifiPassword', 'clearWifiPassword']) {
      const hidden = osNetworking || (wiredOnly && name !== 'hostname');
      field(name).closest(name === 'wifiPassword' || name === 'clearWifiPassword' ? '.password-setting' : 'label').hidden = hidden;
      field(name).disabled = hidden || (name === 'wifiPassword' && field('clearWifiPassword').checked);
    }
    $('restart-controller').closest('.restart-panel').hidden = status?.capabilities?.restart === false;
    $('os-network-help').hidden = !osNetworking;
    $('arduino-status').hidden = !usb;
    if (usb) {
      const name = status.esp32s3 ? 'ESP32-S3' : 'Onboard Arduino';
      const fresh = state.reachable && usb.fresh;
      $('arduino-status').textContent = name + (fresh ? ' connected · receiver inputs are current.' : ' status unknown. Check the USB serial connection.');
      $('arduino-status').className = 'notice ' + (fresh ? 'subtle' : 'error');
    }
    $('dashboard-access-help').textContent = osNetworking ? 'Sign in as admin. Networking is managed in Linux Mint.' :
      wiredOnly ? 'Sign in as admin. This controller uses wired Ethernet.' : 'Sign in as admin. The device password also protects its setup Wi-Fi network.';
    $('save-state').textContent = state.busy ? 'Applying change…' : !state.formReady ? 'Waiting for settings…' : state.dirty ? 'Unsaved changes' : state.rebootRequired ? 'Saved · restart required for network changes' : 'Settings are up to date';
    $('save-state').classList.toggle('dirty', state.dirty || state.rebootRequired);
  }

  function usbTransport(status) {
    return status?.esp32s3 || status?.arduino;
  }

  // Record only the ordinary dashboard polls. Never store a status object,
  // credentials, arbitrary strings, network addresses or CSRF tokens in a log.
  const bench = { running: false, start: 0, rows: [], gaps: 0, timer: null, saved: 0 };
  const benchColumns = [
    'utc', 'elapsed_ms', 'sample', 'uptime_ms', 'auto', 'atem_connected',
    'program', 'preview', 'dsk1_on', 'dsk1_moving', 'mp2_playing', 'desired',
    'idle_left_ms', 'ptt_armed', 'ptt_applied', 'p0_released', 'ptt_fault',
    ...['high', 'qualified'].flatMap(name => cards.map((_, i) => 'in' + (i + 1) + '_' + name))
  ];

  function renderBench() {
    const station = state.status?.config?.multiPolicy === 'w6cx';
    const count = bench.rows.length;
    $('bench-panel').hidden = !station && !bench.running && !count;
    $('bench-toggle').disabled = !bench.running && (!station || !state.reachable);
    $('bench-toggle').textContent = bench.running ? 'Stop log' : 'Start log';
    $('bench-save').disabled = !count;
    $('bench-state').textContent = bench.running ? 'RECORDING' : count ? 'STOPPED' : 'READY';
    $('bench-state').className = 'badge ' + (bench.running ? 'good' : 'muted');
    $('bench-summary').textContent = count || bench.running ?
      count + ' rows · ' + bench.gaps + ' gaps · ' + (bench.running ?
        duration(600000 - (performance.now() - bench.start)) + ' left' : 'Save CSV before leaving this page.') :
      'Read-only capture. Save the log before leaving this page.';
  }

  function stopBench() {
    bench.running = false;
    window.clearTimeout(bench.timer);
    renderBench();
  }

  function recordBench(status, sample) {
    if (!bench.running) return;
    const elapsed = Math.round(performance.now() - bench.start);
    if (elapsed >= 600000) return stopBench();
    const atem = status?.atem;
    const feedback = atem?.connected ? atem : null;
    const key = feedback?.dsk?.[0];
    const tx = status?.ptt;
    const fields = [status?.uptimeMs, status ? status.mode === 'auto' : null, atem?.connected,
      feedback?.program, feedback?.preview, key?.onAir, key?.inTransition, feedback?.production?.playing?.[1],
      status?.automatic?.desiredSource, status?.automatic?.idleRemainingMs,
      tx?.armed, tx?.applied, tx?.released, tx?.fault,
      ...['rawHigh', 'locked'].flatMap(name => cards.map((_, i) => {
        const input = status?.inputs?.[i];
        return input?.known === false ? null : input?.[name];
      }))];
    const numeric = fields.map(value => typeof value === 'boolean' ? Number(value) :
      Number.isSafeInteger(value) ? value : '');
    if (!status) bench.gaps++;
    bench.rows.push([new Date().toISOString(), elapsed, sample, ...numeric].join(','));
    if (bench.rows.length >= 1000) stopBench();
    else renderBench();
  }

  $('bench-toggle').addEventListener('click', () => {
    if (bench.running) return stopBench();
    if (bench.saved < bench.rows.length && !window.confirm('Discard the unsaved log and start a new capture?')) return;
    bench.rows = [];
    bench.gaps = bench.saved = 0;
    bench.running = true;
    bench.start = performance.now();
    bench.timer = window.setTimeout(stopBench, 600000);
    renderBench();
  });
  $('bench-save').addEventListener('click', () => {
    const csv = [benchColumns.join(','), ...bench.rows, ''].join('\r\n');
    const link = document.createElement('a');
    link.href = URL.createObjectURL(new Blob([csv], {type: 'text/csv;charset=utf-8'}));
    link.download = 'W6CX-bench-' + new Date().toISOString().slice(0, 19).replaceAll(':', '-') + 'Z.csv';
    document.body.appendChild(link);
    link.click();
    link.remove();
    window.setTimeout(() => URL.revokeObjectURL(link.href), 30000);
    bench.saved = bench.rows.length;
  });

  function updateConnection() {
    renderBench();
    const status = state.status;
    setLight('controller-light', state.reachable);
    if (!state.reachable) {
      $('controller-status').textContent = state.status ? 'Controller offline' : 'Connecting…';
      $('connection-alert-text').textContent = state.status ? 'Connection to the controller is lost. Displayed switcher feedback may be stale; controls are unavailable until it reconnects.' : 'Waiting for the controller. If this continues, check your connection to its local network.';
      $('connection-alert').hidden = false;
      $('atem-state').textContent = 'Feedback unavailable';
      setLight('atem-light', false);
    } else {
      $('controller-status').textContent = 'Controller online';
      $('controller-ip').textContent = status.network?.ip || status.network?.apIp || '';
      $('connection-alert').hidden = true;
      const atem = status.atem || {};
      setLight('atem-light', atem.connected);
      $('atem-state').textContent = atem.connected ? 'Connected' : atem.configured ? 'Reconnecting…' : 'Setup required';
      $('atem-product').textContent = (!atem.connected && atem.error) || atem.product || (atem.configured ? 'Waiting for ATEM feedback' : 'Enter the ATEM address in Setup');
      // The ATEM _ver command packs the protocol major and minor in two 16-bit words.
      const version = Number.isInteger(atem.version) && atem.version > 0
        ? (atem.version >>> 16) + '.' + (atem.version & 0xffff) : atem.version;
      $('atem-address').textContent = atem.hybrid ? 'GVG + Ethernet · ' + status.config.atemIp : atem.transport === 'RS-422' ? 'RS-422 · Black + inputs 1–8' : status.config?.atemIp ? `${status.config.atemIp}${version ? ` · Protocol ${version}` : ''}` : 'Switcher address not configured';
    }
    const fresh = state.reachable && Boolean(status?.atem?.connected);
    for (const type of ['program', 'preview']) {
      $(`${type}-source`).closest('.monitor').classList.toggle('stale', !fresh);
      $(`${type}-feedback`).textContent = fresh ? 'LIVE FEEDBACK' : state.status ? 'FEEDBACK UNAVAILABLE' : 'AWAITING FEEDBACK';
    }
    for (const id of [1, 2]) {
      const key = fresh ? status.atem.dsk?.[id - 1] : null;
      const badge = $(`dsk-${id}`);
      const label = !key ? '—' : key.inTransition ? 'MOVING' : key.onAir ? 'ON AIR' : 'OFF';
      const viaIp = id === 2 && status?.atem?.transport === 'RS-422';
      badge.textContent = `DSK ${id}${viaIp ? ' (IP)' : ''} · ${label}`;
      badge.className = `badge ${key?.inTransition ? 'warning' : key?.onAir ? 'on-air' : 'muted'}`;
    }
    if (!fresh) cards.forEach((card) => {
      card.classList.remove('is-program', 'is-preview');
      card.querySelectorAll('.tally').forEach((tally) => tally.classList.remove('active'));
    });
    if (!state.reachable && status) renderInputs(status);
    renderDiagnostics(status);
    updateAvailability();
  }

  function updatePolicyHelp() {
    const policy = field('multiPolicy').value;
    for (const option of form.querySelectorAll('.source-select option, .map-source option')) {
      if (option.value !== '') option.textContent = inputName(Number(option.value), field('port7').checked);
    }
    const hybrid = field('atemTransport').value === 'hybrid';
    const remote = state.status?.capabilities?.s3Remote && field('atemTransport').value === 'rs422';
    field('atemIp').closest('label').hidden = Boolean(remote);
    $('atem-transport-help').textContent = hybrid ?
      'GVG switches Black and 1–8, Preview and DSK 1. Ethernet controls KEY 1–4, DSK 2 and production settings. Both links must go to the same ATEM.' : remote ?
      'GPIO1 TX · GPIO44 RX · 38400 8O1. GVG switches Black and 1–8, Preview and DSK 1. Choose Ethernet or Hybrid for KEY 1–4.' :
      'Full production control including all ten inputs, upstream keys and media playback.';
    $('policy-help').textContent = (remote || hybrid) && policy === 'w6cx' ?
      'First lock holds. DSK 1 opens the session. After the last loss, hold 10 s, take fallback, fade DSK 1 over fallback at 1:10 and release OUT1 at 4:10.' :
      policyText[policy] || '';
    $('conflict-source-label').hidden = policy !== 'conflict';
    field('switchIntervalSec').closest('label').hidden = policy === 'w6cx';
    $('interval-help').textContent = policy === 'priority' ? 'Stored for the other policies; ignored by priority selection.' : policy === 'conflict' ? 'Continuous multiple-lock delay. 300 seconds = 5 minutes.' : 'Dwell time between locked inputs. 300 seconds = 5 minutes.';
    field('wifiPassword').disabled = state.status?.capabilities?.osNetworking === true || state.status?.capabilities?.wiredOnly === true || field('clearWifiPassword').checked;
    if (field('clearWifiPassword').checked) field('wifiPassword').value = '';
  }

  function fillSettings(config) {
    if (!config) return;
    for (const key of ['atemIp', 'hostname', 'wifiSsid', 'acquireMs', 'releaseMs', 'switchIntervalSec', 'multiPolicy', 'conflictSource', 'fallbackSource']) {
      field(key).value = config[key] == null ? '' : String(config[key]);
    }
    field('port7').checked = config.port7 === true;
    field('atemTransport').value = config.atemTransport || 'ethernet';
    field('respectExternalControl').checked = Boolean(config.respectExternalControl);
    field('wifiPassword').value = '';
    field('clearWifiPassword').checked = false;
    field('adminPassword').value = '';
    $('wifi-password-help').textContent = config.wifiPasswordSet ? 'A password is stored. Leave blank to keep it.' : 'No password is stored. Leave blank for an open network.';
    mappings.forEach((mapping, index) => {
      const input = config.inputs?.[index] || {};
      mapping.querySelector('.map-label').value = input.label || `Receiver ${index + 1}`;
      mapping.querySelector('.map-source').value = String(input.source ?? index + FIRST_RECEIVER_SOURCE);
      mapping.querySelector('.map-priority').value = String(input.priority ?? index + 1);
      mapping.querySelector('.map-enabled').checked = Boolean(input.enabled);
      mapping.querySelector('.map-active-high').checked = input.activeHigh !== false;
    });
    state.formReady = true;
    state.dirty = false;
    state.configSignature = JSON.stringify(config);
    updatePolicyHelp();
  }

  function renderInputs(status) {
    const live = state.reachable && status.atem?.connected;
    cards.forEach((card, index) => {
      const input = status.inputs?.find((entry) => entry.index === index);
      if (!input) return;
      const label = input.label || `Receiver ${index + 1}`;
      card.querySelector('.input-label').textContent = label;
      card.querySelector('.input-label').title = label;
      card.querySelector('.input-route').textContent = `ATEM input ${input.source} · GPIO ${input.gpio}`;
      const badge = card.querySelector('.lock-badge');
      const unknown = !inputKnown(input, status);
      badge.textContent = !input.enabled ? 'DISABLED' : unknown ? 'UNKNOWN' : input.qualifying ? (input.locked ? 'RELEASING' : 'ACQUIRING') : input.locked ? 'QUALIFIED' : 'INACTIVE';
      badge.className = `badge lock-badge ${!input.enabled ? 'muted' : unknown || input.qualifying ? 'warning' : input.locked ? 'good' : 'muted'}`;
      card.classList.toggle('is-disabled', !input.enabled);
      const isProgram = Boolean(live && status.atem.program === input.source);
      const isPreview = Boolean(live && status.atem.preview === input.source);
      card.classList.toggle('is-program', isProgram);
      card.classList.toggle('is-preview', isPreview);
      card.querySelector('.program-tally').classList.toggle('active', isProgram);
      card.querySelector('.preview-tally').classList.toggle('active', isPreview);
      card.querySelector('.raw-level').textContent = unknown ? 'GPIO status unknown' : `GPIO ${input.rawHigh ? 'HIGH' : 'LOW'} · ${input.activeHigh ? 'active H' : 'active L'}`;
      card.querySelector('.lock-timing').textContent = !unknown && input.qualifying ? `${Math.ceil(number(input.remainingMs))} ms` : '';
      card.querySelectorAll('[data-action]').forEach((button) => {
        button.dataset.source = String(input.source);
        button.setAttribute('aria-label', `${button.dataset.action === 'program' ? 'Take' : 'Preview'} ${label}, ATEM input ${input.source}`);
      });
    });
  }

  function inputKnown(input, status) {
    return state.reachable && input?.known !== false && usbTransport(status)?.fresh !== false &&
      typeof input?.rawHigh === 'boolean' && typeof input?.activeHigh === 'boolean';
  }

  function renderDiagnostics(status) {
    const body = $('gpio-diagnostics');
    body.replaceChildren();
    for (let index = 0; index < RECEIVER_COUNT; index++) {
      const input = status?.inputs?.find((entry) => entry.index === index);
      const known = inputKnown(input, status);
      // Derive from the applied status, never unsaved form edits. Older ESP32
      // firmware has no explicit asserted field but reports both operands.
      const asserted = known ? input.rawHigh === input.activeHigh : null;
      const cells = [input?.label || `Receiver ${index + 1}`, input?.gpio ?? '—',
        known ? (input.rawHigh ? 'HIGH' : 'LOW') : 'UNKNOWN',
        typeof input?.activeHigh === 'boolean' ? (input.activeHigh ? 'HIGH' : 'LOW') : '—',
        known ? (asserted ? 'YES' : 'NO') : 'UNKNOWN',
        !input ? 'UNKNOWN' : !input.enabled ? 'DISABLED' : !known ? 'UNKNOWN' :
          input.qualifying ? `${input.locked ? 'Releasing' : 'Acquiring'} · ${Math.ceil(number(input.remainingMs))} ms` :
          input.locked ? 'QUALIFIED' : 'INACTIVE',
        input ? `ATEM ${input.source}` : '—'];
      const row = document.createElement('tr');
      cells.forEach((value) => {
        const cell = document.createElement('td');
        cell.textContent = String(value);
        row.appendChild(cell);
      });
      body.appendChild(row);
    }
    const arduino = usbTransport(status);
    $('gpio-transport').textContent = !state.reachable ? 'Controller unavailable; input readings are unknown.' :
      arduino ? [`USB: ${arduino.device || 'device not reported'}`, arduino.fresh ? 'Current' : 'UNKNOWN',
        arduino.ageMs == null ? 'No snapshot age available' : `Last snapshot ${arduino.ageMs} ms ago`,
        arduino.error || ''].filter(Boolean).join(' · ') : 'Direct ESP32 GPIO sampling; receiver power and cable integrity are not independently detected.';
  }

  function renderEvents(events) {
    const selected = (events || []).slice(0, 12);
    const signature = JSON.stringify(selected);
    if (signature === state.eventSignature) return;
    state.eventSignature = signature;
    const list = $('events');
    list.replaceChildren();
    if (!selected.length) {
      const li = document.createElement('li');
      li.className = 'empty-state';
      li.textContent = 'No events yet.';
      list.appendChild(li);
      return;
    }
    selected.forEach((event) => {
      const li = document.createElement('li');
      const time = document.createElement('time');
      time.textContent = eventTime(event.uptimeMs);
      time.setAttribute('aria-label', `${time.textContent} since controller start`);
      const message = document.createElement('span');
      message.textContent = event.message || '';
      li.append(time, message);
      list.appendChild(li);
    });
  }

  function renderStatus(status) {
    const atem = status.atem || {};
    for (const type of ['program', 'preview']) {
      const source = atem[type];
      $(`${type}-source`).textContent = source == null ? '—' : source === 0 ? 'Black' : `${source >= 1 && source <= ATEM_INPUT_COUNT ? 'Input' : 'Source'} ${source}`;
      $(`${type}-label`).textContent = sourceLabel(source, status.inputs);
    }
    const automatic = status.automatic || {};
    const isAuto = status.mode === 'auto';
    const monitorOnly = status.capabilities?.monitorOnly === true;
    $('mode-badge').textContent = monitorOnly ? 'MONITOR ONLY' : isAuto ? (status.ptt ? (status.ptt.armed ? 'AUTO + PTT ARMED' : 'VIDEO AUTO') : 'ARMED') : 'PAUSED';
    $('mode-badge').className = `badge ${isAuto ? 'good' : 'warning'}`;
    const reason = Object.hasOwn(automaticReasonText, automatic.reason)
      ? automaticReasonText[automatic.reason] : automatic.reason;
    $('automation-reason').textContent = monitorOnly
      ? 'Use ATEM Software Control to switch. This dashboard shows feedback only.'
      : reason || (isAuto ? 'Monitoring receiver locks.' : 'Manual control. Resume auto when ready.');
    $('setup-routing-note').textContent = monitorOnly
      ? 'Monitor only: you can edit local settings. Restart without monitor mode to enable switcher controls.'
      : 'Saving settings pauses automatic routing. After checking your settings, return to Control and select Resume auto.';
    const eligible = number(automatic.eligibleCount);
    const policy = status.config?.multiPolicy;
    const idle = number(automatic.idleRemainingMs);
    if (isAuto && !monitorOnly && policy === 'w6cx' && idle > 0) {
      $('automation-reason').textContent = 'No receiver is qualified. A new qualified lock cancels the idle sequence.';
    }
    const keyId = status.capabilities?.s3Remote && status.atem?.transport === 'RS-422';
    $('station-sequence').textContent = policy === 'w6cx' && status.atem?.transport === 'RS-422' && !keyId ?
      'W6CX requires Ethernet control.' : [automatic.id, idle > 240000 ? 'Holding picture · ' + duration(idle - 240000) :
      idle > 180000 ? (keyId ? 'Fallback · DSK 1 ID in ' : 'Fallback · MP2 in ') + duration(idle - 180000) :
        (automatic.idle || (keyId && policy === 'w6cx' ? (status.atem.hybrid ? 'Hybrid · GVG switching and DSK 1 ID' : 'Direct GVG100 · IDs via DSK 1 over M/E 1') : '')),
      idle > 0 ? (status.ptt?.armed ? 'PTT release in ' : 'Idle ends in ') + duration(idle) : ''].filter(Boolean).join(' · ');
    $('eligible-count').textContent = `${eligible} eligible ${eligible === 1 ? 'input' : 'inputs'}`;
    const remaining = number(automatic.remainingMs);
    $('policy-timer').hidden = !isAuto || eligible < 2 || remaining <= 0 || policy === 'priority';
    $('policy-timer').textContent = `${policy === 'conflict' ? 'Multiple-lock delay' : 'Rotation in'} ${duration(remaining)}`;
    if (status.config?.receiverDesk) {
      $('station-sequence').textContent='Receiver desk is selected. Use the Receiver desk link for Auto, PTT and profile changes.';
      $('policy-timer').hidden=true;
    }
    $('ftb-button').setAttribute('aria-pressed', String(Boolean(atem.fadeToBlack)));
    $('ftb-button').textContent = atem.fadeToBlack ? 'Return from black' : 'Fade to black';
    $('transition-state').textContent = atem.fadeToBlack ? 'Fade to black is active on the switcher.' : atem.inTransition ? 'A transition is in progress on the switcher.' : 'Program and Preview above reflect ATEM feedback, not queued commands.';
    $('transition-state').classList.toggle('active', Boolean(atem.fadeToBlack || atem.inTransition));
    renderInputs(status);
    renderEvents(status.events);
    if (!state.formReady || (!state.dirty && !state.busy && JSON.stringify(status.config) !== state.configSignature)) fillSettings(status.config);
    $('board-name').textContent = status.board || 'ESP32 controller';
    const network = status.network || {};
    $('network-detail').textContent = [network.interface, network.ip ? `IP ${network.ip}` : '', network.apSsid ? `Setup Wi-Fi: ${network.apSsid}${network.apIp ? ` (${network.apIp})` : ''}` : ''].filter(Boolean).join(' · ') || 'No network details reported';
    $('footer-status').textContent = `${uptime(status.uptimeMs)} uptime${network.interface ? ` · ${network.interface}` : ''}`;
    updateConnection();
  }

  async function api(path, body) {
    if (body !== undefined && !state.status?.csrfToken) throw new Error('Wait for a live controller connection before making changes.');
    const controller = new AbortController();
    const timeout = window.setTimeout(() => controller.abort(), 6000);
    const options = { signal: controller.signal, cache: 'no-store', credentials: 'same-origin', headers: { Accept: 'application/json' } };
    if (body !== undefined) {
      options.method = 'POST';
      options.headers['Content-Type'] = 'application/json';
      options.headers['X-CSRF-Token'] = state.status.csrfToken;
      options.body = JSON.stringify(body);
    }
    try {
      const response = await fetch(path, options);
      const result = await response.json().catch(() => ({}));
      if (!response.ok || result.ok === false) throw new Error(response.status === 401 ? 'Sign-in is required. Reload this page to authenticate.' : result.error || `Controller request failed (${response.status}).`);
      return result;
    } catch (error) {
      if (error.name === 'AbortError') throw new Error('The controller did not respond in time. Check its network connection.');
      throw error;
    } finally { window.clearTimeout(timeout); }
  }

  async function poll() {
    if (state.polling || state.reauthRequired) return;
    state.polling = true;
    try {
      const status = await api('/api/status');
      if (state.reauthRequired) return;
      if (!status || !status.atem || !status.config || !status.csrfToken) throw new Error('The controller returned an incomplete status.');
      state.status = status;
      lastKeyPoll = Date.now();
      state.reachable = true;
      renderStatus(status);
      if (!document.hidden) recordBench(status, 'ok');
    } catch (error) {
      if (state.reauthRequired) return;
      state.reachable = false;
      updateConnection();
      if (!document.hidden) recordBench(null, 'offline');
      if (String(error.message).includes('Sign-in')) {
        state.reauthRequired = true;
        $('connection-alert-text').textContent = error.message;
        $('reload-dashboard').hidden = false;
        $('controller-status').textContent = 'Sign-in required';
        updateAvailability();
      }
    } finally { state.polling = false; }
  }

  async function mutate(path, body, message, success) {
    if (state.busy || !state.reachable || state.reauthRequired) return;
    state.busy = true;
    updateAvailability();
    try {
      const result = await api(path, body);
      if (success) success(result);
      notify(result.message || message);
    } catch (error) { notify(error.message || 'The change could not be applied.', 'error'); }
    finally {
      state.busy = false;
      updateAvailability();
      if (!state.reauthRequired) await poll();
    }
  }

  function readConfig() {
    const atemIp = field('atemIp').value.trim();
    if (atemIp && !/^(\d{1,3}\.){3}\d{1,3}$/.test(atemIp)) throw new Error('Enter a valid ATEM IPv4 address, for example 192.168.1.240.');
    if (atemIp && atemIp.split('.').some((part) => Number(part) > 255)) throw new Error('Each part of the ATEM IPv4 address must be between 0 and 255.');
    if (atemIp && ([0, 127].includes(Number(atemIp.split('.')[0])) || Number(atemIp.split('.')[0]) >= 224)) throw new Error('The ATEM needs a unicast IPv4 address on a reachable network.');
    const wifiPassword = field('wifiPassword').value;
    if (wifiPassword && wifiPassword.length < 8) throw new Error('A new Wi-Fi password must contain at least 8 characters.');
    const adminPassword = field('adminPassword').value;
    if (adminPassword && adminPassword.length < 12) throw new Error('A new administrator password must contain at least 12 characters.');
    if (mappings.some((mapping) => !mapping.querySelector('.map-label').value.trim())) throw new Error('Give each receiver a label before saving.');
    const enabledSources = mappings.filter((mapping) => mapping.querySelector('.map-enabled').checked).map((mapping) => mapping.querySelector('.map-source').value);
    const port7 = state.status?.capabilities?.s3Remote === true && field('port7').checked;
    if (port7) {
      const badMap = mappings.some((m,i) => m.querySelector('.map-enabled').checked &&
        (i >= 4 || Number(m.querySelector('.map-source').value) !== i + 3));
      if (badMap || field('multiPolicy').value !== 'w6cx' ||
          ['conflictSource','fallbackSource'].some(key => field(key).value === '7'))
        throw new Error('Use first lock, IN1–4 on SDI 3–6 and IN5–6 disabled. Reserve SDI 7 for Multi View.');
    } else if (field('multiPolicy').value === 'w6cx' && enabledSources.includes('10')) throw new Error('W6CX reserves SDI 10 for the multiview return.');
    const port = state.status?.capabilities?.s3Remote ? field('atemTransport').value : '';
    if (port === 'hybrid' && !atemIp) throw new Error('Enter the switcher IPv4 address for hybrid mode.');
    if (['rs422','hybrid'].includes(port) && (enabledSources.some(s => Number(s) > 8) ||
        Number(field('fallbackSource').value) > 8 ||
        (field('multiPolicy').value === 'conflict' && Number(field('conflictSource').value) > 8)))
      throw new Error('Direct RS-422 supports Black and inputs 1–8. Check receiver and fallback selections.');
    if (new Set(enabledSources).size !== enabledSources.length) throw new Error('Enabled receivers must map to different ATEM inputs.');
    return {
      ...(port ? {atemTransport:port, port7} : {}),
      atemIp, hostname: field('hostname').value.trim(), wifiSsid: field('wifiSsid').value,
      wifiPassword, adminPassword, clearWifiPassword: field('clearWifiPassword').checked,
      acquireMs: Number(field('acquireMs').value), releaseMs: Number(field('releaseMs').value),
      switchIntervalSec: Number(field('switchIntervalSec').value), multiPolicy: field('multiPolicy').value,
      conflictSource: Number(field('conflictSource').value), fallbackSource: Number(field('fallbackSource').value),
      respectExternalControl: field('respectExternalControl').checked,
      inputs: mappings.map((mapping) => ({
        label: mapping.querySelector('.map-label').value.trim(), source: Number(mapping.querySelector('.map-source').value),
        priority: Number(mapping.querySelector('.map-priority').value), enabled: mapping.querySelector('.map-enabled').checked,
        activeHigh: mapping.querySelector('.map-active-high').checked
      }))
    };
  }

  document.querySelectorAll('[data-tab]').forEach((button) => button.addEventListener('click', () => chooseTab(button.dataset.tab)));
  $('tx-level').addEventListener('change', updateAvailability);
  $('tx-arm').addEventListener('click', () => {
    const level = $('tx-level').value;
    const fault = state.status?.ptt?.fault ? 'Previous fault. Verify OUT1 has physically released. ' : '';
    const serial = state.status?.capabilities?.s3Remote && state.status?.atem?.transport === 'RS-422';
    const idCheck = serial ? 'Confirm Media Player 1 feeds the correct station graphic to DSK 1 for both IDs. GVG100 cannot check fill or key content. ' : '';
    if (!level || !window.confirm(fault + idCheck + 'Arm transmitter OUT1 (P0 active ' + level + ')? Confirm the tested output level and independent cutoff. A qualified receiver can key immediately.')) return;
    $('tx-level').value = '';
    mutate('/api/ptt', {action:'arm', activeHigh:level === 'high', verified:true, ...(serial ? {keyIdVerified:true} : {})}, 'Arming requested.');
  });
  $('tx-release').addEventListener('click', () => mutate('/api/ptt', {action:'release'}, 'Release requested.'));
  $('manual-source').addEventListener('change', updateAvailability);
  $('dismiss-notification').addEventListener('click', () => { $('notification').hidden = true; });
  $('reload-dashboard').addEventListener('click', () => window.location.reload());
  $('resume-auto').addEventListener('click', () => mutate('/api/mode', { mode: 'auto' }, 'Automatic routing resumed. Check Program feedback above.'));
  $('pause-auto').addEventListener('click', () => mutate('/api/mode', { mode: 'manual' }, 'Automatic routing paused.'));
  document.querySelectorAll('[data-action]').forEach((button) => button.addEventListener('click', () => {
    const action = button.dataset.action;
    const body = { action };
    if (needsSource(action)) body.source = actionSource(button);
    mutate('/api/action', body, 'Command accepted. Waiting for ATEM feedback.');
  }));
  field('port7').addEventListener('change', () => {
    if (!field('port7').checked) return; // Unchecking removes validation. Discard restores the saved map.
    field('multiPolicy').value = 'w6cx';
    for (const key of ['fallbackSource', 'conflictSource']) {
      const id = Number(field(key).value);
      if (id === 7 || (['rs422','hybrid'].includes(field('atemTransport').value) && id > 8)) field(key).value = '0';
    }
    mappings.forEach((m, i) => {
      m.querySelector('.map-label').value = i < 4 ? 'RX ' + (i + 1) : 'Spare ' + (i + 1);
      m.querySelector('.map-enabled').checked = i < 4;
      m.querySelector('.map-source').value = String([3,4,5,6,8,9][i]);
    });
  });
  form.addEventListener('input', () => { state.dirty = true; updateAvailability(); });
  form.addEventListener('change', () => { state.dirty = true; updatePolicyHelp(); updateAvailability(); });
  form.addEventListener('submit', (event) => {
    event.preventDefault();
    if (!form.reportValidity()) return;
    let config;
    try { config = readConfig(); } catch (error) { notify(error.message, 'error'); return; }
    mutate('/api/config', config, 'Settings saved. Automatic routing is paused.', (result) => {
      state.dirty = false;
      state.configSignature = '';
      field('wifiPassword').value = '';
      field('adminPassword').value = '';
      state.rebootRequired = state.rebootRequired || Boolean(result.rebootRequired);
      $('restart-controller').closest('.restart-panel').classList.toggle('reboot-needed', state.rebootRequired);
      $('restart-help').textContent = state.rebootRequired ? 'Settings saved. Restart to apply network changes, then resume automatic routing when ready.' : 'Network changes take effect after restarting. Automatic routing starts paused.';
      if (result.reauthRequired) {
        state.reauthRequired = true;
        $('connection-alert-text').textContent = 'Administrator password changed. Reload this page and sign in with the new password to continue.';
        $('reload-dashboard').hidden = false;
        $('connection-alert').hidden = false;
      }
    });
  });
  $('discard-settings').addEventListener('click', () => { fillSettings(state.status?.config); updateAvailability(); });
  $('restart-controller').addEventListener('click', () => {
    if (!window.confirm('Restart the controller? Automatic routing will start paused.')) return;
    mutate('/api/reboot', {}, 'Restart requested. Wait for the controller to reconnect.', () => {
      state.rebootRequired = false;
      $('restart-controller').closest('.restart-panel').classList.remove('reboot-needed');
      $('restart-help').textContent = 'Network changes take effect after restarting. Automatic routing starts paused.';
    });
  });
  window.addEventListener('beforeunload', (event) => {
    if (!state.dirty && bench.saved === bench.rows.length) return;
    event.preventDefault();
    event.returnValue = '';
  });
  document.addEventListener('visibilitychange', () => {
    if (document.hidden) recordBench(null, 'hidden');
    else poll();
  });
  updateAvailability();
  poll();
  window.setInterval(() => {
    if (state.status?.atem?.keys && Date.now() - lastKeyPoll > 2500) { renderKeys(false); macroPanel.refresh(false,false); }
    if (!document.hidden) poll();
  }, 1000);
})();
