/*
 * DOM integration checks for the real dashboard assets. No hardware is contacted.
 * Install jsdom 26.x as a development dependency, then run:
 *   node test/web/dashboard.test.cjs
 * This checks interactions and request/feedback behavior, not visual rendering.
 */
'use strict';
const assert = require('node:assert/strict');
const fs = require('node:fs');
const path = require('node:path');
const { JSDOM, VirtualConsole } = require('jsdom');

const root = path.resolve(__dirname, '../..');
const html = fs.readFileSync(path.join(root, 'web/index.html'), 'utf8');
const script = fs.readFileSync(path.join(root, 'web/app.js'), 'utf8');
const config = {
  atemIp: '192.168.1.240', hostname: 'datv-controller', wifiSsid: 'DATV', wifiPasswordSet: true,
  acquireMs: 1000, releaseMs: 1500, switchIntervalSec: 300, multiPolicy: 'conflict',
  conflictSource: 9, fallbackSource: 1, respectExternalControl: true,
  inputs: Array.from({ length: 6 }, (_, index) => ({ label: `Receiver ${index + 1}`,
    source: [2, 3, 10, 5, 6, 7][index], enabled: index !== 5, activeHigh: true, priority: index + 1 }))
};
config.inputs[1].label = '<img src=x onerror=alert(1)>';
let status = {
  csrfToken: 'fixture-token-a', uptimeMs: 150000, mode: 'manual', board: 'ESP32 test fixture',
  network: { ip: '192.168.1.230', interface: 'Ethernet', link: true },
  atem: { configured: true, connected: true, program: 1, preview: 2, inTransition: false,
    fadeToBlack: false, product: 'ATEM 1 M/E Production Studio 4K', version: '2.16', lastRxMs: 2, commandsSent: 0, errors: 0 },
  automatic: { desiredSource: 1, reason: 'manual', eligibleCount: 2, remainingMs: 120000 },
  inputs: config.inputs.map((input, index) => ({ ...input, index, gpio: 32 + index, rawHigh: index < 2, locked: index < 2, qualifying: false, remainingMs: 0 })),
  events: [{ uptimeMs: 12000, message: 'Connected to ATEM' }], config
};
const requests = [];
let unavailable = false;
let authenticated = true;
let configResponse = { ok: true, rebootRequired: false };
const errors = [];
const virtualConsole = new VirtualConsole();
virtualConsole.on('jsdomError', (error) => errors.push(error));
const dom = new JSDOM(html, { url: 'http://192.168.1.230/', runScripts: 'outside-only', pretendToBeVisual: true, virtualConsole });
const { window } = dom;
const document = window.document;
const get = (id) => document.getElementById(id);
const field = (name) => get('settings-form').elements.namedItem(name);
window.fetch = async (url, options = {}) => {
  if (url === '/api/status') {
    if (unavailable) throw new Error('Network unavailable');
    if (!authenticated) return { ok: false, status: 401, json: async () => ({ ok: false }) };
    return { ok: true, status: 200, json: async () => JSON.parse(JSON.stringify(status)) };
  }
  assert.equal(options.method, 'POST', 'Mutations use POST');
  requests.push({ url, ...options, body: JSON.parse(options.body) });
  let response = { ok: true };
  if (url === '/api/mode') {
    status.mode = JSON.parse(options.body).mode;
    status.automatic.reason = status.mode === 'auto' ? 'conflict_wait' : 'manual';
  }
  if (url === '/api/config') {
    const { wifiPassword, adminPassword, clearWifiPassword, ...publicConfig } = JSON.parse(options.body);
    status.config = { ...status.config, ...publicConfig };
    if (clearWifiPassword) status.config.wifiPasswordSet = false;
    else if (wifiPassword) status.config.wifiPasswordSet = true;
    response = configResponse;
  }
  return { ok: true, status: 200, json: async () => response };
};
window.confirm = () => true;
const settle = () => new Promise((resolve) => setTimeout(resolve, 30));
async function refresh() { document.dispatchEvent(new window.Event('visibilitychange')); await settle(); }
function edit(input, value) { input.value = value; input.dispatchEvent(new window.Event('input', { bubbles: true })); }
function submit() { get('settings-form').dispatchEvent(new window.Event('submit', { bubbles: true, cancelable: true })); }

(async () => {
  try {
    assert.ok([...document.querySelectorAll('[data-action]')].every((button) => button.disabled), 'No live actions are enabled before initial status');
    window.eval(fs.readFileSync(path.join(root, 'web/production.js'), 'utf8'));
    window.eval(script);
    await settle();
    assert.equal(document.querySelectorAll('.input-card').length, 6);
    assert.equal(get('program-source').textContent, 'Input 1');
    assert.equal(get('preview-source').textContent, 'Input 2');
    assert.match(get('program-label').textContent, /Raspberry Pi/);
    const options = (select) => [...select.options].map((o) => o.value);
    const sources = Array.from({ length: 11 }, (_, i) => String(i));
    assert.deepEqual(options(document.querySelector('.map-source')), sources.slice(2));
    assert.deepEqual(options(field('fallbackSource')), sources);
    assert.deepEqual(options(field('conflictSource')), sources);
    assert.deepEqual(options(get('manual-source')), ['', ...sources]);
    assert.equal(get('manual-take').disabled, true, 'An empty source choice cannot take Black');
    assert.equal(document.querySelectorAll('.input-card img').length, 0, 'Receiver labels cannot inject HTML');
    assert.equal(document.querySelectorAll('.input-card')[1].querySelector('.input-label').textContent, config.inputs[1].label);
    assert.equal(get('resume-auto').disabled, false);
    assert.equal(get('pause-auto').disabled, true);
    assert.match(get('automation-reason').textContent, /Automatic routing is paused/);
    for (const reason of ['single_lock', 'round_robin', 'conflict_wait', 'conflict_output', 'no_lock_fallback', 'priority', 'manual']) {
      status.automatic.reason = reason;
      await refresh();
      assert.notEqual(get('automation-reason').textContent, reason, `Operator text replaces ${reason}`);
      assert.match(get('automation-reason').textContent, / /);
    }
    assert.match(document.querySelector('.map-active-high').closest('label').textContent, /GPIO HIGH means asserted/);
    const diagnostic = (row, column) => get('gpio-diagnostics').rows[row].cells[column].textContent;
    assert.equal(get('gpio-diagnostics').rows.length, 6);
    assert.equal(diagnostic(0, 2), 'HIGH');
    assert.equal(diagnostic(0, 4), 'YES');
    assert.equal(diagnostic(0, 5), 'QUALIFIED');
    assert.equal(get('gpio-diagnostics').querySelectorAll('img').length, 0, 'Diagnostics escape receiver labels');
    status.inputs[2].activeHigh = false;
    status.inputs[2].qualifying = true;
    status.inputs[2].remainingMs = 500;
    status.inputs[5].activeHigh = false;
    await refresh();
    assert.equal(diagnostic(2, 2), 'LOW');
    assert.equal(diagnostic(2, 4), 'YES', 'Active-low electrical state is asserted before qualification');
    assert.equal(diagnostic(2, 5), 'Acquiring · 500 ms');
    assert.equal(diagnostic(5, 4), 'YES', 'Disabled input can still be electrically asserted');
    assert.equal(diagnostic(5, 5), 'DISABLED');
    document.querySelector('.map-active-high').click();
    await refresh();
    assert.equal(diagnostic(0, 3), 'HIGH', 'Unsaved polarity does not affect diagnostic interpretation');
    get('discard-settings').click();

    document.querySelectorAll('.input-card')[2].querySelector('[data-action="program"]').click();
    await settle();
    assert.equal(requests.at(-1).url, '/api/action');
    assert.deepEqual(requests.at(-1).body, { action: 'program', source: 10 }, 'Manual Take uses configured ATEM mapping');
    assert.equal(requests.at(-1).headers['X-CSRF-Token'], 'fixture-token-a');
    assert.equal(requests.at(-1).headers['Content-Type'], 'application/json');
    assert.equal(get('program-source').textContent, 'Input 1', 'Accepted commands do not invent on-air feedback');
    status.atem.program = 10;
    await refresh();
    assert.equal(get('program-source').textContent, 'Input 10', 'Actual feedback updates Program');

    const chooseSource = (value) => {
      get('manual-source').value = value;
      get('manual-source').dispatchEvent(new window.Event('change'));
    };
    chooseSource('8');
    get('manual-preview').click();
    await settle();
    assert.deepEqual(requests.at(-1).body, { action: 'preview', source: 8 });
    chooseSource('1');
    get('manual-take').click();
    await settle();
    assert.deepEqual(requests.at(-1).body, { action: 'program', source: 1 });
    assert.equal(get('program-source').textContent, 'Input 10');
    assert.equal(get('save-settings').disabled, true, 'Manual selection does not edit settings');

    get('resume-auto').click();
    await settle();
    assert.equal(status.mode, 'auto');
    assert.equal(get('mode-badge').textContent, 'ARMED');
    assert.equal(get('policy-timer').textContent, 'Multiple-lock delay 2:00');

    edit(field('hostname'), 'unsaved-name');
    status.config.hostname = 'changed-elsewhere';
    await refresh();
    assert.equal(field('hostname').value, 'unsaved-name', 'Polling preserves unsaved form edits');
    get('discard-settings').click();
    assert.equal(field('hostname').value, 'changed-elsewhere');
    assert.equal(get('save-settings').disabled, true);

    edit(field('atemIp'), '192.168.400.1');
    const beforeInvalid = requests.length;
    submit();
    await settle();
    assert.equal(requests.length, beforeInvalid, 'Invalid IPv4 is not sent');
    assert.match(get('notification-text').textContent, /between 0 and 255/);
    get('discard-settings').click();
    configResponse = { ok: true, rebootRequired: true };
    edit(field('wifiSsid'), 'DATV New');
    submit();
    await settle();
    assert.equal(requests.at(-1).url, '/api/config');
    assert.equal(requests.at(-1).body.wifiPassword, '', 'Blank passwords preserve stored credentials');
    assert.equal(requests.at(-1).body.adminPassword, '');
    assert.equal(requests.at(-1).body.clearWifiPassword, false);
    assert.equal(requests.at(-1).body.inputs.length, 6);
    assert.equal(requests.at(-1).body.inputs[2].source, 10);
    assert.equal(requests.at(-1).body.fallbackSource, 1);
    assert.equal(requests.at(-1).body.switchIntervalSec, 300);
    assert.ok(get('restart-controller').closest('.restart-panel').classList.contains('reboot-needed'));

    field('clearWifiPassword').click();
    assert.equal(field('wifiPassword').disabled, true, 'Clearing credentials disables the new password input');
    submit();
    await settle();
    assert.equal(requests.at(-1).body.clearWifiPassword, true, 'Open-network migration sends an explicit clear flag');
    assert.equal(requests.at(-1).body.wifiPassword, '');
    assert.equal(status.config.wifiPasswordSet, false);

    assert.equal(get('dsk-1').textContent, 'DSK 1 · —', 'Unknown DSK is not OFF');
    status.atem.dsk = [{ onAir: true, inTransition: false }, { onAir: false, inTransition: true }];
    await refresh();
    assert.equal(get('dsk-1').textContent, 'DSK 1 · ON AIR');
    assert.equal(get('dsk-2').textContent, 'DSK 2 · MOVING');
    status.atem.transport = 'RS-422';
    status.atem.maxSource = 8;
    status.atem.dsk[1] = null;
    await refresh();
    assert.equal(get('ftb-button').hidden, true);
    assert.equal(document.querySelector('[data-action="dsk2_on"]').disabled, true);
    chooseSource('10');
    assert.equal(get('manual-mix').disabled, true);
    chooseSource('7');
    get('manual-mix').click();
    await settle();
    assert.deepEqual(requests.at(-1).body, { action: 'mix', source: 7 });
    document.querySelector('[data-action="dsk1_off"]').click();
    await settle();
    assert.deepEqual(requests.at(-1).body, { action: 'dsk1_off' });
    assert.equal(get('dsk-1').textContent, 'DSK 1 · ON AIR', 'No invented key tally');
    delete status.atem.transport;
    delete status.atem.maxSource;
    status.atem.connected = false;
    await refresh();
    assert.ok([...document.querySelectorAll('[data-action]')].every((button) => button.disabled), 'ATEM disconnection disables all manual switcher commands');
    assert.equal(document.querySelectorAll('.tally.active').length, 0, 'Stale tally indicators are removed');
    assert.equal(get('settings-fields').disabled, false, 'Local setup remains usable when the ATEM is disconnected');
    assert.equal(get('dsk-1').textContent, 'DSK 1 · —');
    assert.equal(diagnostic(0, 2), 'HIGH', 'ATEM loss does not invalidate GPIO diagnostics');
    status.atem.connected = true;
    await refresh();
    unavailable = true;
    await refresh();
    assert.equal(get('connection-alert').hidden, false);
    assert.equal(get('settings-fields').disabled, true, 'Controller loss disables configuration writes');
    assert.equal(document.querySelectorAll('.tally.active').length, 0);
    assert.match(get('program-feedback').textContent, /UNAVAILABLE/);
    assert.equal(get('dsk-2').textContent, 'DSK 2 · —');
    assert.equal(diagnostic(0, 2), 'UNKNOWN', 'Controller loss invalidates old GPIO levels');
    assert.equal(diagnostic(0, 4), 'UNKNOWN');
    assert.equal(document.querySelector('.lock-badge').textContent, 'UNKNOWN');

    unavailable = false;
    status.csrfToken = 'fixture-token-b';
    await refresh();
    get('pause-auto').click();
    await settle();
    assert.equal(requests.at(-1).headers['X-CSRF-Token'], 'fixture-token-b', 'Reconnection uses the current CSRF token');
    status.capabilities = { osNetworking: true, restart: false };
    status.arduino = { fresh: false };
    status.inputs.forEach((input) => { input.known = false; input.rawHigh = null; input.locked = null; });
    await refresh();
    assert.equal(get('resume-auto').disabled, true, 'Unknown Arduino state prevents arming');
    assert.equal(document.querySelector('.lock-badge').textContent, 'UNKNOWN');
    assert.equal(document.querySelector('.raw-level').textContent, 'GPIO status unknown');
    assert.equal(field('wifiSsid').closest('label').hidden, true, 'Linux networking controls belong to the OS');
    assert.equal(field('wifiPassword').disabled, true);
    assert.equal(get('restart-controller').closest('.restart-panel').hidden, true);
    assert.match(get('arduino-status').textContent, /unknown/);
    assert.equal(diagnostic(0, 4), 'UNKNOWN');
    assert.equal(document.querySelector('[data-action="program"]').disabled, false, 'Manual ATEM control still works without Arduino');
    status.arduino.fresh = true;
    status.inputs.forEach((input) => { input.known = true; input.rawHigh = true; input.locked = true; });
    await refresh();
    assert.equal(get('resume-auto').disabled, false, 'Recovered inputs allow explicit rearming');
    assert.equal(status.mode, 'manual', 'Recovery does not arm from the browser');
    assert.equal(diagnostic(0, 4), 'YES');
    status.capabilities.monitorOnly = true;
    status.atem.program = 7;
    status.atem.preview = 1;
    status.atem.dsk = [{ onAir: false }, { onAir: true }];
    await refresh();
    assert.equal(get('mode-badge').textContent, 'MONITOR ONLY');
    assert.equal(get('resume-auto').disabled, true);
    assert.equal(get('manual-source').disabled, true);
    assert.ok([...document.querySelectorAll('[data-action]')].every(button => button.disabled));
    assert.equal(get('program-source').textContent, 'Input 7');
    assert.equal(get('preview-source').textContent, 'Input 1');
    assert.equal(get('dsk-2').textContent, 'DSK 2 · ON AIR');
    assert.equal(get('settings-fields').disabled, false, 'Can still configure local settings');
    assert.equal(diagnostic(0, 5), 'QUALIFIED');
    delete status.arduino;
    status.capabilities.monitorOnly = false;
    status.esp32s3 = { fresh: false, device: 'ttyACM1' };
    await refresh();
    assert.match(get('arduino-status').textContent, /ESP32-S3 status unknown/);
    assert.equal(get('resume-auto').disabled, true);
    assert.equal(diagnostic(0, 4), 'UNKNOWN');
    status.esp32s3.fresh = true;
    await refresh();
    assert.equal(get('resume-auto').disabled, false);
    assert.match(get('gpio-transport').textContent, /ttyACM1/);
    delete status.esp32s3;
    status.capabilities = { wiredOnly: true };
    await refresh();
    assert.equal(get('arduino-status').hidden, true);
    assert.equal(field('wifiSsid').closest('label').hidden, true);
    assert.equal(field('hostname').disabled, false);
    delete status.capabilities;
    await refresh();
    assert.equal(field('wifiSsid').closest('label').hidden, false, 'ESP32 setup remains available');
    status.config.multiPolicy = 'w6cx';
    status.atem.version = 0x2001c;
    status.mode = 'auto';
    status.atem.program = 2;
    status.automatic.reason = 'first_lock';
    status.automatic.eligibleCount = 2;
    status.automatic.remainingMs = 0;
    await refresh();
    assert.match(get('automation-reason').textContent, /first qualified receiver/);
    assert.equal(get('program-source').textContent, 'Input 2');
    assert.equal(get('policy-timer').hidden, true);
    status.atem.program = 10;
    status.automatic.reason = 'manual';
    status.ptt = {ready:false, armed:false, applied:false, released:true, fault:false,
      blockedBy:'Untie DSK 1 in ATEM Software Control.'};
    status.mode = 'manual';
    await refresh();
    assert.match(get('program-label').textContent, /Multiview/);
    assert.match(get('atem-address').textContent, /Protocol 2.28/);
    assert.equal(get('tx-arm').disabled, true);
    assert.match(get('tx-note').textContent, /Untie DSK 1/);
    assert.equal(get('tx-level').disabled, true);
    assert.equal(get('bench-panel').hidden, false);
    const beforeCapture = requests.length;
    let captured, download;
    window.URL.createObjectURL = (blob) => { captured = blob; return 'blob:test'; };
    window.URL.revokeObjectURL = () => {};
    window.HTMLAnchorElement.prototype.click = function () { download = this.download; };
    get('bench-toggle').click();
    status.atem.production = {playing:[0, 1]};
    status.automatic.idleRemainingMs = 153000;
    status.inputs[0].known = false;
    await refresh();
    unavailable = true;
    await refresh();
    unavailable = false;
    await refresh();
    get('bench-toggle').click();
    assert.equal(get('bench-state').textContent, 'STOPPED');
    get('bench-save').click();
    assert.match(download, /^W6CX-bench-.*Z\.csv$/);
    const csv = await new Promise((resolve, reject) => {
      const reader = new window.FileReader();
      reader.onload = () => resolve(reader.result);
      reader.onerror = reject;
      reader.readAsText(captured);
    });
    assert.doesNotMatch(csv, /fixture-token|192\.168|<img|Receiver|password/i);
    const [columns, ...rows] = csv.trim().split('\r\n').map(row => row.split(','));
    assert(rows.every(row => row.length === columns.length));
    const first = Object.fromEntries(columns.map((name, i) => [name, rows[0][i]]));
    assert.equal(first.program, '10');
    assert.equal(first.mp2_playing, '1');
    assert.equal(first.in1_high, '');
    assert.equal(first.in1_qualified, '');
    assert.equal(first.idle_left_ms, '153000');
    assert.equal(first.p0_released, '1');
    assert.equal(first.ptt_armed, '0');
    const lost = rows.find(row => row[2] === 'offline');
    assert(lost && lost.slice(3).every(cell => cell === ''), 'No stale values in offline rows');
    assert.equal(rows.at(-1)[2], 'ok');
    assert.equal(requests.length, beforeCapture, 'Bench logging never sends a command');
    delete status.atem.production;
    status.inputs[0].known = true;
    status.ptt.ready = true;
    status.ptt.blockedBy = '';
    await refresh();
    get('tx-level').value = 'low';
    get('tx-level').dispatchEvent(new window.Event('change'));
    get('tx-arm').click();
    await settle();
    assert.deepEqual(requests.at(-1).body, {action:'arm', activeHigh:false, verified:true});
    assert.equal(requests.at(-1).url, '/api/ptt');
    assert.equal(get('tx-state').textContent, 'DISARMED', 'Only reported status can show armed');
    status.ptt = {ready:false, armed:true, applied:true, fault:false};
    status.automatic.reason = 'no_lock_fallback';
    status.automatic.idleRemainingMs = 245000;
    status.mode = 'auto';
    await refresh();
    assert.equal(get('mode-badge').textContent, 'VIDEO AUTO');
    assert.doesNotMatch(get('automation-reason').textContent, /Using the fallback/);
    assert.match(get('station-sequence').textContent, /Holding picture.*4:05/);
    get('tx-release').click();
    await settle();
    assert.deepEqual(requests.at(-1).body, {action:'release'});
    status.mode = 'manual';
    status.ptt = {ready:false, armed:false, applied:true, released:false, fault:false};
    await refresh();
    assert.equal(get('tx-state').textContent, 'RELEASING');
    assert.equal(get('tx-arm').disabled, true);
    status.ptt.fault = true;
    status.ptt.applied = false;
    await refresh();
    assert.equal(get('tx-state').textContent, 'CHECK OUTPUT');
    assert.match(get('tx-note').textContent, /Release unconfirmed/);
    assert.equal(get('tx-release').disabled, false);
    status.ptt.ready = status.ptt.released = true;
    await refresh();
    assert.match(get('tx-note').textContent, /Previous fault/);
    assert.equal(get('tx-arm').disabled, true, 'Fresh polarity selection required after a fault');
    get('tx-level').value = 'high';
    get('tx-level').dispatchEvent(new window.Event('change'));
    unavailable = true;
    await refresh();
    assert.equal(get('tx-level').value, '');
    assert.match(get('tx-note').textContent, /unknown/);
    unavailable = false;
    await refresh();
    assert.equal(get('tx-arm').disabled, true);
    delete status.ptt;
    status.mode = 'manual';
    status.config.multiPolicy = 'conflict';
    await refresh();
    assert.equal(get('tx-bar').hidden, true);
    const prod = status.atem.production = {
      aux: [2, null, 1], mixRate: [25], dskLeft: [0, -1000], audioGain: [32768],
      macro: [0], macroRecord: [0], macroSlots: [1, 2, 3, 0]
    };
    await refresh();
    document.querySelector('[data-tab="production"]').click();
    const section = name => [...get('studio-nav').children].find(b => b.textContent === name).click();
    const aux = get('studio-aux-1');
    assert.equal(aux.value, '2');
    assert.equal(get('studio-aux-2').disabled, true, 'Unknown output stays locked');
    edit(aux, '10010');
    prod.aux[0] = 4;
    await refresh();
    assert.equal(aux.value, '10010', 'An external route does not overwrite a pending edit');
    assert.equal(aux.closest('.studio-row').querySelector('output').textContent, 'SDI 4');
    aux.nextElementSibling.click();
    await settle();
    assert.deepEqual(requests.at(-1).body, {action:'production', control:'aux', target:1, value:10010});
    assert.equal(aux.value, '4', 'No invented Aux feedback');
    status.atem.pendingCommands = 1;
    await refresh();
    assert.equal(aux.disabled, true);
    status.atem.pendingCommands = 0;
    status.capabilities = {monitorOnly:true};
    await refresh();
    assert.equal(aux.disabled, true);
    assert.equal(get('studio-mode').textContent, 'MONITOR ONLY');
    delete status.capabilities;
    status.atem.transport = 'RS-422';
    await refresh();
    assert.equal(aux.disabled, true);
    delete status.atem.transport;
    await refresh();
    section('Transitions');
    const rate = get('studio-mixRate-1');
    edit(rate, '251');
    assert.equal(rate.nextElementSibling.disabled, true);
    section('Downstream');
    const selector = document.querySelector('.studio-target select');
    selector.value = '2';
    selector.dispatchEvent(new window.Event('change'));
    const left = get('studio-dskLeft-2');
    assert.equal(left.value, '-1');
    edit(left, '-2.5');
    left.nextElementSibling.click();
    await settle();
    assert.deepEqual(requests.at(-1).body, {action:'production', control:'dskLeft', target:2, value:-2500});
    section('Media & macros');
    assert.deepEqual(options(get('studio-macro-1')), ['', '2']);
    assert.deepEqual(options(get('studio-macroRecord-1')), ['', '1']);
    section('Audio');
    const gain = get('studio-audioGain-1');
    assert.equal(gain.value, '0');
    edit(gain, '-90');
    gain.nextElementSibling.click();
    await settle();
    assert.deepEqual(requests.at(-1).body, {action:'production', control:'audioGain', target:1, value:0});
    status.atem.connected = false;
    await refresh();
    assert.equal(gain.disabled, true);
    assert.equal(gain.value, '');
    status.atem.connected = true;
    document.querySelector('[data-tab="setup"]').click();
    await refresh();
    configResponse = { ok: true, rebootRequired: false, reauthRequired: true };
    edit(field('adminPassword'), 'test-password-only');
    submit();
    await settle();
    assert.equal(field('adminPassword').value, '', 'A saved password is cleared from the input');
    assert.equal(get('reload-dashboard').hidden, false);
    assert.equal(get('settings-fields').disabled, true, 'Password changes stop writes until sign-in is refreshed');
    assert.match(get('connection-alert-text').textContent, /Administrator password changed/);
    assert.equal(errors.length, 0, errors.map((error) => error.message).join('\n'));
    console.log('PASS: dashboard mapping, real feedback, CSRF, unsaved edits, validation, reconnect, and reauthentication');
  } finally { window.close(); }
})().catch((error) => { console.error(error); process.exitCode = 1; });
