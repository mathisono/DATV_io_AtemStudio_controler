/* Local dashboard. All live state comes from /api/status. No external assets. */
(() => {
  'use strict';
  const $ = (id) => document.getElementById(id);
  const form = $('settings-form');
  const state = { status: null, reachable: false, busy: false, polling: false,
    dirty: false, formReady: false, configSignature: '', eventSignature: '',
    rebootRequired: false, reauthRequired: false };
  const production = window.createProductionPanel($, mutate);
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

  function sourceOptions(select, firstSource) {
    for (let source = firstSource; source <= ATEM_INPUT_COUNT; source++) {
      const option = document.createElement('option');
      option.value = String(source);
      option.textContent = source === 0 ? 'Black' : source === 1 ? 'Input 1 · Raspberry Pi' : `Input ${source}`;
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
    if (!['control', 'setup', 'production'].includes(tab)) return;
    $('view-production').hidden = tab !== 'production';
    document.querySelector('.page-heading h1').textContent =
      tab === 'production' ? 'Production' : tab === 'setup' ? 'Controller setup' : 'Receiver routing';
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

  function updateAvailability() {
    const status = state.status;
    const canWrite = state.reachable && Boolean(status && status.csrfToken) && !state.busy && !state.reauthRequired;
    const canControl = canWrite && !status.capabilities?.monitorOnly && Boolean(status.atem?.connected);
    const atem = status?.atem || {};
    const direct = atem.transport === 'RS-422';
    const s3 = status?.capabilities?.s3Remote === true;
    const serialS3 = direct && s3;
    $('atem-transport-field').hidden = !s3;
    field('atemTransport').disabled = !s3;
    production.update(status, state.reachable, canControl && !direct && !atem.pendingCommands);
    const limit = atem.maxSource ?? ATEM_INPUT_COUNT;
    $('manual-source').disabled = !canControl;
    for (const option of $('manual-source').options) option.disabled = Number(option.value) > limit;
    document.querySelectorAll('[data-action]').forEach((button) => {
      const action = button.dataset.action;
      const source = actionSource(button);
      const key = action.startsWith('dsk') ? atem.dsk?.[Number(action[3]) - 1] : null;
      button.hidden = (direct && ['cut', 'auto', 'ftb'].includes(action)) ||
        (serialS3 && (action === 'mix' || action.startsWith('dsk2')));
      button.disabled = !canControl || button.hidden ||
        (serialS3 && (atem.pendingCommands || atem.inTransition || (key && key.tied !== false))) ||
        (needsSource(action) && (!Number.isInteger(source) || source < 0 || source > limit)) ||
        (action === 'mix' && Boolean(atem.inTransition)) ||
        (action.startsWith('dsk') && (!key || key.inTransition));
    });
    const usb = usbTransport(status);
    const station = status?.config?.multiPolicy === 'w6cx';
    $('resume-auto').textContent = station && status.ptt ? 'Video auto only' : 'Resume auto';
    $('resume-auto').disabled = !canControl || status.mode === 'auto' || usb?.fresh === false ||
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
    $('settings-fields').disabled = !canWrite || !state.formReady;
    $('save-settings').disabled = !canWrite || !state.dirty;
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
      $('atem-address').textContent = atem.transport === 'RS-422' ? 'RS-422 · Black + inputs 1–8' : status.config?.atemIp ? `${status.config.atemIp}${version ? ` · Protocol ${version}` : ''}` : 'Switcher address not configured';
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
    const remote = state.status?.capabilities?.s3Remote && field('atemTransport').value === 'rs422';
    field('atemIp').closest('label').hidden = Boolean(remote);
    $('atem-transport-help').textContent = remote ?
      'IO1 TX · GPIO44 RX · 38400 8O1. Use Black or inputs 1–8. Ethernet serves the dashboard only.' :
      'The W5500 serves this dashboard in both modes.';
    $('policy-help').textContent = remote && policy === 'w6cx' ?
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
    $('mode-badge').textContent = monitorOnly ? 'MONITOR ONLY' : isAuto ? (status.ptt ? 'VIDEO AUTO' : 'ARMED') : 'PAUSED';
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
        (automatic.idle || (keyId && policy === 'w6cx' ? 'Direct GVG100 · IDs via DSK 1 over M/E 1' : '')),
      idle > 0 ? (status.ptt?.armed ? 'PTT release in ' : 'Idle ends in ') + duration(idle) : ''].filter(Boolean).join(' · ');
    $('eligible-count').textContent = `${eligible} eligible ${eligible === 1 ? 'input' : 'inputs'}`;
    const remaining = number(automatic.remainingMs);
    $('policy-timer').hidden = !isAuto || eligible < 2 || remaining <= 0 || policy === 'priority';
    $('policy-timer').textContent = `${policy === 'conflict' ? 'Multiple-lock delay' : 'Rotation in'} ${duration(remaining)}`;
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
    if (field('multiPolicy').value === 'w6cx' && enabledSources.includes('10')) throw new Error('W6CX reserves SDI 10 for the multiview return.');
    const port = state.status?.capabilities?.s3Remote ? field('atemTransport').value : '';
    if (port === 'rs422' && (enabledSources.some(s => Number(s) > 8) ||
        Number(field('fallbackSource').value) > 8 ||
        (field('multiPolicy').value === 'conflict' && Number(field('conflictSource').value) > 8)))
      throw new Error('Direct RS-422 supports Black and inputs 1–8. Check receiver and fallback selections.');
    if (new Set(enabledSources).size !== enabledSources.length) throw new Error('Enabled receivers must map to different ATEM inputs.');
    return {
      ...(port ? {atemTransport:port} : {}),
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
  window.setInterval(() => { if (!document.hidden) poll(); }, 1000);
})();
