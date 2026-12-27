/* Production controls: edit one masked ATEM property at a time. */
window.createProductionPanel = function ($, mutate, stationInputs) {
  'use strict';
  const node = (tag, cls, text) => {
    const el = document.createElement(tag);
    if (cls) el.className = cls;
    if (text != null) el.textContent = text;
    return el;
  };
  const list = (labels, first = 0) => Object.fromEntries(labels.map((s, i) => [first + i, s]));
  const numbered = (prefix, count) => Array.from({length: count}, (_, i) => prefix + ' ' + (i + 1));
  const choices = (...names) => ({ options: list(names) });
  const number = (min, max, unit = '', scale = 1) => ({min, max, unit, scale});
  const rate = number(1, 250, 'frames');
  const percent = number(0, 100, '%', 10);
  const fine = number(0, 100, '%', 100);
  const hue = number(0, 359.9, '°', 10);
  const toggle = choices('Off', 'On');
  const gain = {min: -90, max: 6, unit: 'dB', step: 0.1,
    decode: v => v ? Math.round(200 * Math.log10(v / 32768)) / 10 : -90,
    encode: v => v <= -90 ? 0 : Math.floor(32768 * 10 ** (v / 20))};
  const pan = number(-50, 50, 'pan', 200);
  const sources = {0:'Black', 1:'1 · HDMI / Pi', ...list(numbered('SDI', 10).slice(1), 2),
    1000:'Color bars', 2001:'Color 1', 2002:'Color 2', 3010:'Media 1 fill', 3011:'Media 1 key',
    3020:'Media 2 fill', 3021:'Media 2 key'};
  const baseSources = {...sources};
  const audioInputs = [...numbered("Input",10), "XLR · 1001", "AES · 1101", "Media 1 · 2001", "Media 2 · 2002"];
  const signal = {options:sources};
  const route = {options:{...sources, 10010:'Program', 10011:'Preview'}};
  const pattern = choices('Left to right', 'Top to bottom', 'Horizontal barn door', 'Vertical barn door',
    'Corners in', 'Rectangle iris', 'Diamond iris', 'Circle iris', 'Box · top left', 'Box · top right',
    'Box · bottom right', 'Box · bottom left', 'Box · top', 'Box · right', 'Box · bottom', 'Box · left',
    'Diagonal · left', 'Diagonal · right');
  const directions = ['top left','top','top right','left','right','bottom left','bottom','bottom right'];
  const effects = choices(...directions.map(d => 'Swoosh · ' + d),
    ...['Spin CW','Spin CCW'].flatMap(s => [0,2,5,7].map(i => s + ' · ' + directions[i])),
    ...directions.map(d => 'Squeeze · ' + d), ...directions.map(d => 'Push · ' + d),
    'Graphic · spin CW','Graphic · spin CCW','Graphic · logo wipe');
  const layers = {options: list(Array.from({length:31}, (_, i) =>
    ['BG','K1','K2','K3','K4'].filter((_, bit) => (i+1) & (1<<bit)).join(' + ')), 1)};
  const mask = prefix => [
    [prefix+'Mask','Mask',toggle], [prefix+'Top','Top',number(-9,9,'',1000)],
    [prefix+'Bottom','Bottom',number(-9,9,'',1000)], [prefix+'Left','Left',number(-16,16,'',1000)],
    [prefix+'Right','Right',number(-16,16,'',1000)]];
  const key = prefix => [
    [prefix+'Fill','Fill source',signal], [prefix+'Key','Key source',signal],
    [prefix+'Premult','Premultiplied',toggle], [prefix+'Clip','Clip',percent],
    [prefix+'Gain','Gain',percent], [prefix+'Invert','Invert',toggle]];
  const groups = {
    Routing: [
      ['Auxiliary outputs',null,numbered('Aux',3).map((label,i) => ['aux',label,route,i+1])],
      ['Color generators',numbered('Color',2),[
        ['colorHue','Hue',hue],['colorSat','Saturation',percent],['colorLuma','Luminance',percent]]],
      ['Multiview',null,[
        ['layout','Large panes',choices('Top','Bottom','Left','Right')],['swap','Swap PGM / PVW',toggle]]],
      ['Multiview sources',null,numbered('Window',8).map((label,i) => ['window',label,route,i+1])]
    ],
    Transitions: [
      ['Next transition',null,[
        ['style','Style',choices('Mix','Dip','Wipe','DVE','Stinger')],['layers','Layers',layers],
        ['rehearse','Preview transition',toggle],['position','T-bar',number(0,99.99,'%',100)],
        ['mixRate','Mix',rate],['ftbRate','Fade to black',rate],['dipRate','Dip',rate],['dipSource','Dip source',signal]],
        'Set the style here, then use Auto transition on Control. Mix to source always selects background MIX.'],
      ['Wipe',null,[
        ['wipeRate','Duration',rate],['wipePattern','Pattern',pattern],['wipeSource','Border source',signal],
        ['wipeWidth','Border width',fine],['wipeSoft','Softness',fine],['wipeReverse','Reverse',toggle]]],
      ['Digital video effect',null,[
        ['dveRate','Duration',rate],['dveStyle','Effect',effects],['dveReverse','Reverse',toggle],
        ['dveKeyEnable','Enable key',toggle],['dveFill','Fill source',signal],['dveKey','Key source',signal]]],
      ['Stinger',null,[
        ['stingerPlayer','Clip source',choices('None','Player 1','Player 2')],
        ['stingerPreroll','Preroll',number(0,65535,'frames')],['stingerDuration','Duration',number(1,65535,'frames')],
        ['stingerTrigger','Trigger point',number(0,65535,'frames')],['stingerRate','Mix duration',rate]],
        'Load a clip in the media player before running a stinger.']
    ],
    Upstream: [
      ['Upstream key',null,[
        ['uskAir','On air',toggle],['uskType','Key type',choices('Luma','Chroma','Pattern','DVE')],
        ...key('usk')], 'Clip, gain and invert adjust luma keys. Changes to an on-air key are immediately visible.'],
      ['Key mask',null,mask('usk')],
      ['Chroma & pattern',null,[
        ['chromaHue','Chroma hue',hue],['chromaGain','Chroma gain',percent],
        ['uskPattern','Pattern',pattern],['patternSize','Pattern size',fine]]],
      ['DVE & fly',null,[
        ['uskWidth','Width',number(0,99.99,'×',1000)],['uskHeight','Height',number(0,99.99,'×',1000)],
        ['uskX','Position X',number(-1000,1000,'',1000)],['uskY','Position Y',number(-1000,1000,'',1000)],
        ['uskFly','Fly enabled',toggle],['flyTo','Run to',{options:list(['Keyframe A','Keyframe B','Full screen'],1)}]]]
    ],
    Downstream: [
      ['Downstream key',null,[['dskTie','Tie to transition',toggle],['dskRate','Fade duration',rate], ...key('dsk')],
        'Untie both keys before Mix to source. Use Control for on, off and auto.'],
      ['Key mask',null,mask('dsk')]
    ],
    'Media & macros': [
      ['Media player',numbered('Player',2),[
        ['media','Source',{options:{}}],['playing','Playback',choices('Pause','Play')],
        ['loop','Loop',toggle],['rewind','Cue',{options:{1:'First frame'}}]],
        'Select a stored still or clip. Playback controls require a clip.'],
      ['Switcher macros',null,[
        ['macro','Playback',{options:{}}],['macroRecord','Recording',{options:{}}]],
        'Run a stored macro or record to an empty slot. Recording captures switcher actions until stopped.']
    ],
    Audio: [
      ['Input mixer',audioInputs,[
        ['audioMix','Mode',choices('Off','On','Audio follows video')],['audioGain','Level',gain],['audioPan','Balance',pan]],
        'Only channels reported by the classic ATEM mixer are adjustable.'],
      ['Main mix',null,[['masterGain','Level',gain],['masterPan','Balance',pan]],
        '0 dB is unity gain. −90 dB mutes the level. Balance runs from −50 (left) to +50 (right).']
    ]
  };
  let macroManual = false, macroGen = null, macroPending = false;
  let tab = 'Routing', read = {}, locked = true, hybrid = false, rows = [];
  const body = $('studio-body');
  const nav = $('studio-nav');
  const picked = {};
  function makeSelect(key, names) {
    const select = node('select');
    select.setAttribute('aria-label',key);
    names.forEach((name, i) => select.add(new Option(name, i+1)));
    select.value = picked[key] || '1';
    select.onchange = () => { picked[key] = select.value; rebuild(); };
    return select;
  }

  function optionsFor(name, spec, target) {
    if (name === 'audioMix' && target > 10) return {0:'Off',1:'On'};
    if (name === 'media') {
      const [stills, clips] = read.pool || [];
      return {...list(numbered('Still',Math.min(stills || 0,32)),1),
        ...list(numbered('Clip',Math.min(clips || 0,2)),101)};
    }
    if (name === 'macro' || name === 'macroRecord') {
      const record = name === 'macroRecord';
      if (read[name]?.[0] > 0) {
        if (record) return {0:'Stop recording'};
        return read.macroWaiting?.[0] ? {0:'Stop macro','-1':'Continue'} : {0:'Stop macro'};
      }
      const result = {};
      if (read.macro?.[0] === 0 && read.macroRecord?.[0] === 0) {
        (read.macroSlots || []).forEach((v, i) => {
          if (v === (record ? 1 : 2)) result[i+1] = (record ? 'Empty slot ' : 'Run macro ') + (i+1);
        });
      }
      return result;
    }
    return spec.options;
  }

  function controlRow(card, name, label, spec, target) {
    const row = node('div','studio-row');
    const field = node('label','',label);
    const live = node('output');
    const id = 'studio-' + name + '-' + target;
    const edit = node(spec.options ? 'select' : 'input');
    edit.id = id;
    field.htmlFor = id;
    field.append(live);
    const apply = node('button','button','Apply');
    apply.type = 'button';
    apply.setAttribute('aria-label','Apply ' + label);
    if (!spec.options) {
      edit.type = 'number';
      edit.min = spec.min;
      edit.max = spec.max;
      edit.step = spec.step || 1/spec.scale;
      edit.title = spec.min + ' to ' + spec.max + ' ' + spec.unit;
    }
    const momentary = ['macro','macroRecord','flyTo','rewind'].includes(name);
    let dirty = false, value = null, signature;
    const wire = () => spec.options ? Number(edit.value) : spec.encode ?
      spec.encode(Number(edit.value)) : Math.round(Number(edit.value) * spec.scale);
    function enable() {
      apply.disabled = edit.disabled || !dirty || !edit.value || !edit.validity.valid ||
        (!momentary && wire() === value);
      apply.classList.toggle('accent', !apply.disabled);
    }
    edit.oninput = edit.onchange = () => { dirty = true; enable(); };
    apply.onclick = () => {
      if (apply.disabled || locked) return;
      const next = wire();
      if (name === 'macroRecord' && next > 0 && !window.confirm('Record switcher actions into empty macro slot ' + next + '?')) return;
      if (name === 'macro' && next > 0 && !window.confirm('Run macro ' + next + '? This can change Program.')) return;
      const isMacro = name === 'macro' || name === 'macroRecord';
      mutate('/api/action', {action:'production',control:name,target,value:next,
          ...(isMacro && macroGen != null ? {generation:macroGen} : {})},
        'Change sent. Check switcher feedback.', () => { dirty = false; });
    };
    row.append(field,edit,apply);
    card.append(row);
    rows.push(() => {
      value = read[name]?.[target-1] ?? null;
      const isFly = name === 'flyTo';
      const available = isFly ? read.uskFly?.[target-1] === 1 : value != null;
      const clipOnly = ['playing','loop','rewind'].includes(name);
      let display = '—', current = '';
      if (spec.options) {
        const opts = optionsFor(name,spec,target);
        const key = JSON.stringify(opts);
        if (signature !== key) {
          edit.replaceChildren(new Option(Object.keys(opts).length ? 'Select…' : 'Unavailable',''));
          for (const [v,l] of Object.entries(opts)) edit.add(new Option(l,v));
          signature = key;
          dirty = false;
        }
        if (value != null) {
          display = opts[value] || String(value);
          if (name === 'macro' || name === 'macroRecord') display = value ? 'Slot ' + value : 'Idle';
          if (name === 'rewind') display = value ? 'At start' : 'In clip';
          if (!momentary) current = String(value);
        }
      } else if (value != null) {
        current = String(spec.decode ? spec.decode(value) : value/spec.scale);
        display = (spec === gain && value === 0) ? 'Muted' : current + ' ' + spec.unit;
      }
      if (!available) dirty = false;
      if (!dirty && document.activeElement !== edit) edit.value = current;
      const primaryOnly = hybrid && (name === 'position' || (name.startsWith('dsk') && target === 1));
      const manualLocked = (name === 'macro' || name === 'macroRecord') && (!macroManual || macroPending);
      if (name === 'macro' && value > 0) {
        for (const option of edit.options) option.disabled = manualLocked && option.value === '-1';
        if (manualLocked && edit.value === '-1') { edit.value = ''; dirty = false; }
      }
      edit.disabled = (manualLocked && !(value>0)) || primaryOnly || locked || !available || (clipOnly && !(read.media?.[target-1] > 100)) ||
        (spec.options && edit.options.length < 2);
      live.textContent = display;
      live.classList.toggle('on-air', name === 'uskAir' && value === 1);
      enable();
    });
  }

  function rebuild() {
    body.replaceChildren();
    rows = [];
    for (const button of nav.children) button.setAttribute('aria-pressed', String(button.textContent === tab));
    const keys = tab === 'Upstream' ? 4 : tab === 'Downstream' ? 2 : 0;
    const selector = keys && makeSelect(tab, numbered(tab + ' key',keys));
    if (keys) {
      const bar = node('div','studio-target');
      bar.append(node('span','eyebrow','SELECTED KEY'),selector);
      body.append(bar);
    }
    const grid = node('div','studio-grid');
    for (const [title, targets, fields, help] of groups[tab]) {
      const card = node('section','panel studio-card');
      const heading = node('div','section-title');
      heading.append(node('h2','',title));
      const local = targets && makeSelect(title,targets);
      if (local) heading.append(local);
      card.append(heading);
      if (help) card.append(node('p','studio-help',help));
      for (const [name,label,spec,override] of fields) {
        const target = override || Number(local?.value || selector?.value || 1);
        controlRow(card,name,label,spec,target);
      }
      grid.append(card);
    }
    body.append(grid);
    rows.forEach(refresh => refresh());
  }

  for (const name of Object.keys(groups)) {
    const button = node('button','',name);
    button.type = 'button';
    button.onclick = () => { if (tab !== name) { tab = name; rebuild(); } };
    nav.append(button);
  }

  let usingStationMap = false;
  function update(status, reachable, canControl) {
    const station = status?.config?.port7 === true;
    if (station !== usingStationMap) {
      usingStationMap = station;
      for (let id = 1; id < stationInputs.length; ++id) {
        const label = station ? id + ' · ' + stationInputs[id] : baseSources[id];
        sources[id] = route.options[id] = label;
        audioInputs[id - 1] = station ? label : 'Input ' + id;
      }
      // Rebuild once when switching profiles so any mixer selector gets its new names.
      body.replaceChildren();
      rows = [];
    }
    const atem = status?.atem || {};
    hybrid = atem.hybrid === true;
    macroManual = !status?.macros || status.macros.manual;
    macroGen = atem.keys?.generation;
    macroPending = status?.macros?.pending;
    const serial = atem.transport === 'RS-422' && !hybrid;
    const connected = reachable && atem.connected;
    read = connected && !serial && (!atem.keys || atem.keys.live) ? atem.production || {} : {};
    locked = !canControl || !connected || serial || Boolean(atem.keys && !atem.keys.live);
    if ($('view-production').hidden) {
      if (!connected && rows.length) { body.replaceChildren(); rows = []; }
      return;
    }
    const video = id => !connected || id == null ? '—' : sources[id] || 'Source ' + id;
    $('studio-pgm').textContent = 'PGM · ' + video(atem.program);
    $('studio-pvw').textContent = 'PVW · ' + video(atem.preview);
    const mode = $('studio-mode');
    mode.textContent = !connected ? 'OFFLINE' : serial ? 'RS-422' : status.capabilities?.monitorOnly ?
      'MONITOR ONLY' : atem.pendingCommands ? 'PENDING' : status.mode === 'auto' ? 'AUTO ARMED' : 'MANUAL';
    mode.className = 'badge ' + (locked ? 'warning' : 'good');
    $('studio-note').textContent = hybrid ? (!atem.keys?.live ? 'Ethernet feedback missing. Production controls unavailable.' :
      atem.keys?.aligned === false ? 'Waiting for matching Program and Preview on GVG and Ethernet.' :
      'Hybrid · Upstream keys keep Auto and PTT active. Other edits pause Auto. T-bar and DSK 1 setup require Ethernet primary.') : serial ? 'Select Ethernet or Hybrid in Setup for production controls and KEY 1–4.' :
      !connected ? 'Waiting for switcher feedback.' : status.capabilities?.monitorOnly ? 'Read only · use ATEM Software Control.' :
      'Live feedback · Upstream keys preserve Auto and PTT. Other changes pause Auto.';
    if (!rows.length) rebuild();
    else rows.forEach(refresh => refresh());
  }
  return {update};
};
