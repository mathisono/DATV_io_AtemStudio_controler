#include <Arduino.h>
#include <ArduinoJson.h>
#include <ETH.h>
#if defined(DATV_BOARD_S3_W5500)
#include <SPI.h>
#include <Preferences.h>
#include <esp_random.h>
#include "PcReady.h"

#include "StationOutput.h"
#include "S3Remote.h"

#endif
#include <ESPmDNS.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_timer.h>
#include <esp_mac.h>
#include <AtemClient.h>
#include "MacroStore.h"
#include "Arbitration.h"
#include "ProgramCoordinator.h"
#include "BoardProfile.h"
#include "Settings.h"
#include "ReceiverDesk.h"
#include "DeskMode.h"
#include "web_assets.h"

namespace {
#if defined(DATV_BOARD_S3_W5500)
StationOutput out1;
datv::PcReady pc2;
String pc2Key;
// A dedicated random credential, never associated with the admin account.
// Fail closed on missing storage. Only the local serial console prints this value.
void loadPc2Key() {
  Preferences nv;
  if (!nv.begin("w6cxPc2",false)) return;
  String key=nv.getString("ready","");
  if (!key.length()) {
    uint8_t seed[32]; esp_fill_random(seed,sizeof(seed));
    for (uint8_t b:seed) {
      key += "0123456789abcdef"[b>>4]; key += "0123456789abcdef"[b&15];
    }
    if (nv.putString("ready",key)!=64) key="";
  }
  nv.end();
  if (key.length()==64 && strspn(key.c_str(),"0123456789abcdef")==64) pc2Key=key;
}
bool txSession = false;
datv::ModeSwitch modeSwitch;
constexpr bool wiredOnly = true;
#else
constexpr bool wiredOnly = false;
#endif

Settings settings;
datv::DeskMode deskMode;
datv::ReceiverDesk desk;
datv::RxStart rxStart;
datv::Locks deskLocks();
datv::DeskDrive drive;
datv::Arbitration controller(datv::ArbitrationConfig{});
datv::ProgramCoordinator programCoordinator;
#if defined(DATV_BOARD_S3_W5500)
S3Switcher atemClient;
#else
AtemClient atemClient;
#endif
atem::Bank bank;
atem::Overlay overlay(atemClient.keys());
atem::Triggers triggers;
bool nativePending=false, nativeRecord=false;
bool manualReleased();
uint32_t nativeGeneration=0, nativeBefore=0;
bool nativeBlocksArm() {
  return nativePending || atemClient.production().nativeActive() || overlay.busy();
}
bool sendNative(const char* control, int value) {
  if (!atem::nativeAllowed(value,manualReleased(),nativePending,overlay.busy())) return false;
  const bool record=!strcmp(control,"macroRecord");
  const auto before=atemClient.production().nativeReports(record);
  const auto generation=atemClient.keys().generation();
  if (atemClient.adjust(control,1,value)!=atem::Result::Accepted) return false;
  nativePending=true;
  nativeBefore=before;
  nativeRecord=record;
  nativeGeneration=generation;
  return true;
}

WebServer server(80);

struct Event { uint32_t uptimeMs = 0; char message[112]{}; };
std::array<Event, 32> events{};
size_t eventHead = 0, eventCount = 0;
String csrfToken, apSsid;
bool apRunning = false, mdnsRunning = false, lastUplink = false;
bool lastConnected = false, lastPreferredEthernet = false;
IPAddress lastUplinkIp;
uint32_t lastInputPoll = 0, noUplinkSince = 0, rebootAt = 0;
bool rebootScheduled = false;
uint32_t acceptedCommands = 0, applicationErrors = 0;
std::array<bool, datv::kInputCount> previousLocks{};

void logEvent(const String& text) {
  auto& entry = events[eventHead];
  entry.uptimeMs = millis();
  strlcpy(entry.message, text.c_str(), sizeof(entry.message));
  eventHead = (eventHead + 1) % events.size();
  eventCount = min(eventCount + 1, events.size());
  Serial.printf("[%lu] %s\n", static_cast<unsigned long>(entry.uptimeMs), entry.message);
}

bool ethernetReady() { return board::ethernet && ETH.linkUp() && static_cast<uint32_t>(ETH.localIP()) != 0; }
bool wifiReady() { return !wiredOnly && WiFi.status() == WL_CONNECTED && static_cast<uint32_t>(WiFi.localIP()) != 0; }
bool uplinkReady() { return ethernetReady() || wifiReady(); }
IPAddress uplinkIP() { return ethernetReady() ? ETH.localIP() : WiFi.localIP(); }

void beginAtem();

void releaseTx() {
#if defined(DATV_BOARD_S3_W5500)
  txSession = false;
  out1.stop();
#endif
}

bool pauseAutomatic(const String& why) {
  deskMode.change("Control");
  releaseTx();
  desk = {}; drive = {};
#if defined(DATV_BOARD_S3_W5500)
  pc2.clear();
#endif
  const bool abandonUnacked = datv::ProgramCoordinator::mustAbandonOnPause(
      controller.automatic(), atemClient.pendingCommands());
  if (controller.automatic()) logEvent(why);
  controller.setAutomatic(false, millis());
  programCoordinator.reset();
  // A reliable sequence cannot drop one packet and retain later packets. End
  // the whole session to stop old automatic commands being retried after Pause.
  // A datagram already received/applied by the switcher cannot be retracted.
  if (abandonUnacked) {
    beginAtem();
    logEvent("Unacknowledged commands abandoned; reconnecting ATEM");
  }
  return abandonUnacked;
}

void startSetupAp() {
  if (wiredOnly || apRunning) return;
  apRunning = WiFi.softAP(apSsid.c_str(), settings.adminPassword.c_str());
  if (apRunning) logEvent(String("Setup AP ") + apSsid + " at " + WiFi.softAPIP().toString());
  else { ++applicationErrors; logEvent("Unable to start setup AP"); }
}

#if defined(DATV_BOARD_S3_W5500)
void startKeyLink() {
  IPAddress ip;
  if (settings.hybrid && ethernetReady() && ip.fromString(settings.atemIp)) {
    if (!atemClient.beginKeys(ip)) logEvent("Key socket unavailable. Retrying independently.");
    else logEvent("Hybrid keys via Ethernet. GVG owns Program, Preview and DSK 1.");
  }
}
#endif

void beginAtem() {
  programCoordinator.sessionLost();
  lastConnected = false;
#if defined(DATV_BOARD_S3_W5500)
  if (settings.directRemote) {
    atemClient.beginRemote(settings.hybrid);
    startKeyLink();
    logEvent("Direct GVG100 / UART2 38400 8O1 / TX IO1, RX IO44");
    return;
  }
#endif
  atemClient.disconnect();
  if (settings.atemIp.isEmpty() || !uplinkReady()) return;
  IPAddress remote;
  if (remote.fromString(settings.atemIp) && !atemClient.begin(remote)) {
    ++applicationErrors;
    logEvent("ATEM UDP socket could not start; retrying in transport");
  }
}

void maintainNetwork(uint32_t now) {
  const bool ready = uplinkReady();
  const bool preferredEthernet = ethernetReady();
  const IPAddress currentIp = ready ? uplinkIP() : IPAddress();
  const bool identityChanged = ready && lastUplink &&
      (currentIp != lastUplinkIp || preferredEthernet != lastPreferredEthernet);
  if (ready != lastUplink || identityChanged) {
    lastUplink = ready;
    lastUplinkIp = currentIp;
    lastPreferredEthernet = preferredEthernet;
    if (ready) {
      logEvent(String(identityChanged ? "Network changed: " : "Network ready: ") +
               (preferredEthernet ? "Ethernet " : "Wi-Fi ") + currentIp.toString());
      if (!mdnsRunning) {
        mdnsRunning = MDNS.begin(settings.hostname.c_str());
        if (mdnsRunning) MDNS.addService("http", "tcp", 80);
      }
      if (!settings.directRemote) beginAtem();
#if defined(DATV_BOARD_S3_W5500)
      else if (settings.hybrid) startKeyLink();
#endif
    } else if (settings.directRemote) {
#if defined(DATV_BOARD_S3_W5500)
      if (settings.hybrid) atemClient.stopKeys();
#endif
      // The UART does not depend on DHCP. An armed transmitter still needs
      // the management link and will trip checkTxSession on network loss.
      logEvent("Dashboard network unavailable. ATEM transport remains RS-422.");
    } else {
      noUplinkSince = now;
      atemClient.disconnect();
      programCoordinator.sessionLost();
      logEvent("Network unavailable; ATEM commands stopped");
    }
  }
  // Leave a started maintenance AP available for this boot so applying network
  // settings does not cut off the operator mid-commissioning. WPA2 uses the
  // generated device password, never an open AP or a shared factory password.
  if (!ready && static_cast<uint32_t>(now - noUplinkSince) >= 15000) startSetupAp();
}

void configureInputPins() {
  for (size_t i = 0; i < datv::kInputCount; ++i) {
    const uint8_t pin = board::alarmPins[i];
#if defined(DATV_BOARD_S3_W5500)
    // An inactive optocoupler needs the same bias whatever "lock" means.
    pinMode(pin, INPUT_PULLUP);
#else
    pinMode(pin, pin >= 34 ? INPUT : settings.arbitration.inputs[i].activeHigh ? INPUT_PULLDOWN : INPUT_PULLUP);
#endif
  }
}

void sampleInputs(uint32_t now) {
  if (static_cast<uint32_t>(now - lastInputPoll) < 10) return;
  lastInputPoll = now;
  std::array<bool, datv::kInputCount> raw{};
  for (size_t i = 0; i < raw.size(); ++i) raw[i] = digitalRead(board::alarmPins[i]) == HIGH;
#if defined(DATV_BOARD_S3_W5500)
  // Exclusive substitution, never OR a faulty physical contact into this input.
  const bool ready=pc2.active(now, settings.receiverDesk && controller.automatic() && ethernetReady(), desk.first!=0);
  if (settings.receiverDesk) raw[1] = ready == settings.arbitration.inputs[1].activeHigh;
#endif
  controller.sample(raw, now);
  if (settings.receiverDesk) rxStart.sample(deskLocks());
  for (size_t i = 0; i < raw.size(); ++i) {
    bool locked = controller.inputs()[i].locked;
    if (locked != previousLocks[i]) {
      previousLocks[i] = locked;
      logEvent(settings.labels[i] + (locked ? ": ready qualified" : ": ready cleared"));
    }
  }
}

datv::ProgramFeedback programFeedback() {
  const auto& state = atemClient.state();
  datv::ProgramFeedback feedback;
  feedback.synchronized = atemClient.connected();
  feedback.valid = state.programValid;
  feedback.program = state.program;
  feedback.generation = state.connectionGeneration;
  feedback.inTransition = state.transitionValid && state.inTransition;
  feedback.inFlight = settings.directRemote ? atemClient.pendingCommands() : atemClient.keys().routingPending();
  feedback.readStation(state);
  if (settings.directRemote) {
    feedback.keyIdleId = true;
    feedback.keyValid = state.dsk[0].valid && state.dsk[0].tieValid && !state.dsk[0].tied;
  }
  return feedback;
}

void observeAtem(uint32_t now) {
  const bool connected = atemClient.connected();
  if (connected != lastConnected) {
    lastConnected = connected;
    if (connected) logEvent(String("ATEM connected: ") + atemClient.state().product);
    else {
      logEvent(atemClient.state().programValid ? "ATEM feedback gap; waiting for missing packets" :
                                               "ATEM disconnected; awaiting fresh feedback");
    }
  }
  if (settings.receiverDesk) return;
  const auto observation = programCoordinator.observe(programFeedback(), controller.automatic(),
                                                      settings.respectExternalControl);
  if (observation.changed) logEvent(String("ATEM confirms Program ") + observation.program);
  if (observation.external) pauseAutomatic("External Program change; automation paused");
  (void)now;
}

const char* deskBlocker(uint32_t now) {
  const auto& s = atemClient.state();
  if (!settings.receiverDesk) return "Apply the six-contact profile in Setup.";
  if (settings.directRemote || !ethernetReady() || !atemClient.connected() || !atemClient.keys().live(now))
    return "Waiting for ATEM Ethernet feedback.";
  if (!s.programValid || !s.previewValid || !s.version || !s.transitionValid)
    return "Waiting for Program, Preview and transition feedback.";
  if (!s.mp1Selected) return "Select a still or clip on MP1 and verify the picture.";
  if (!s.dsk[0].valid || !s.dsk[0].tieValid || s.dsk[0].tied)
    return "Check DSK 1 feedback and untie DSK 1.";
  for (unsigned k=1;k<=4;++k) {
    const auto a=atemClient.keys().air(k);
    if (a!=0 && a!=1) return "Waiting for all four key tallies.";
  }
  if (atemClient.keys().fill(1)!=3)
    return "Verify KEY 1 fill is RX1 (SDI 3) in Setup.";
  if (atemClient.keys().fill(3)!=1)
    return "Verify KEY 3 fill is PC1 (HDMI 1) in Setup.";
  if (s.fadeToBlackValid && (s.fadeToBlack || s.fadeToBlackTransitioning))
    return "Check fade to black and resume manually.";
  if (nativeBlocksArm() || atemClient.keys().busy()) return "Finish manual keys and macros first.";
  if (rebootScheduled) return "Restart pending.";
  return nullptr;
}

datv::Locks deskLocks() {
  datv::Locks locks;
  if (settings.receiverDesk) for (unsigned rank=0; rank<datv::kInputCount; ++rank) {
    const auto port=controller.qualifiedOrder(rank);
    if (!port) break;
    locks.add(settings.arbitration.inputs[port-1].source);
  }
  return locks;
}

void runDesk(uint32_t now) {
  using Drive=datv::DeskDrive;
  if (const auto* why=deskBlocker(now)) {pauseAutomatic(why); return;}
  const auto& s=atemClient.state();
  datv::Picture v{s.program,s.preview,0,s.dsk[0].onAir};
  for (unsigned k=1;k<=4;++k) if (atemClient.keys().air(k)==1) v.keys|=1u<<(k-1);
  desk.tick(now,deskLocks(),rxStart.qualified);
  const bool ready=atemClient.keys().ready(now) && !s.dsk[0].transitioning;
  auto action=drive.next(now,s.connectionGeneration,ready,settings.respectExternalControl,v,desk.target);
  bool sent=false;
  switch (action) {
    case Drive::Done: drive.confirmed(desk); return;
    case Drive::Wait: return;
    case Drive::Failed: pauseAutomatic("ATEM readback timeout or session change. Auto paused."); return;
    case Drive::External: pauseAutomatic("External Program change. Auto paused."); return;
    case Drive::Dsk: sent=atemClient.setDsk(0,drive.sent.dsk); break;
    case Drive::Keys: sent=atemClient.keys().overlay(15,drive.sent.keys,now); break;
    case Drive::Pvw: sent=atemClient.setPreview(drive.sent.pvw); break;
    case Drive::Pgm: sent=atemClient.setProgram(drive.sent.pgm); break;
  }
  if (sent) ++acceptedCommands;
  else { ++applicationErrors; pauseAutomatic("ATEM rejected receiver command. Auto paused."); }
}

void runAutomatic(uint32_t now) {
  if (!controller.automatic()) return;
  if (settings.receiverDesk) {runDesk(now);return;}
  if (settings.directRemote &&
      (!atemClient.connected() || (settings.arbitration.policy == datv::MultiPolicy::W6cx &&
                                    !programFeedback().keyValid))) {
    pauseAutomatic("GVG100 feedback lost or DSK 1 tied. Check switcher and resume manually.");
    return;
  }
  const auto decision = programCoordinator.route(programFeedback(), controller.selection(), settings.arbitration.policy, now);
  if (decision.action == datv::ProgramAction::None) return;
  if (decision.action == datv::ProgramAction::RestartSession) {
    if (settings.directRemote) {
      pauseAutomatic(decision.reason);
      return;
    }
    logEvent(decision.reason);
    beginAtem();
    return;
  }
  if (decision.action == datv::ProgramAction::PauseUnconfirmed) {
    ++applicationErrors;
    pauseAutomatic(decision.reason);
    return;
  }
  if (decision.action != datv::ProgramAction::Request) {
    const bool accepted = decision.action == datv::ProgramAction::FadeId
        ? atemClient.autoDsk(0)
        : atemClient.stationClip(decision.action == datv::ProgramAction::PlayClip);
    if (accepted) { ++acceptedCommands; logEvent(decision.reason); }
    else { ++applicationErrors; pauseAutomatic("W6CX ID command rejected; automation paused"); }
    return;
  }
  const bool accepted = atemClient.setProgram(decision.source);
  programCoordinator.recordAttempt(decision.source, accepted, now);
  if (accepted) {
    ++acceptedCommands;
    logEvent(String("Auto requests Program ") + decision.source + " (" + controller.selection().reason + ")");
  } else {
    ++applicationErrors;
    if (settings.directRemote) pauseAutomatic("GVG100 request failed. Check Program before resuming.");
    else logEvent("ATEM rejected automatic request; waiting before retry");
  }
}

void commonHeaders() {
  server.sendHeader("Cache-Control", "no-store");
  server.sendHeader("X-Content-Type-Options", "nosniff");
  server.sendHeader("X-Frame-Options", "DENY");
}

void jsonError(int status, const String& error) {
  DynamicJsonDocument doc(512);
  doc["ok"] = false;
  doc["error"] = error;
  String body;
  serializeJson(doc, body);
  commonHeaders();
  server.send(status, "application/json", body);
}

bool authenticate() {
  if (server.authenticate("admin", settings.adminPassword.c_str())) return true;
  commonHeaders();
  server.requestAuthentication(BASIC_AUTH, "DATV ATEM controller");
  return false;
}

bool writeRequest(DynamicJsonDocument& doc) {
  if (!authenticate()) return false;
  if (server.header("X-CSRF-Token") != csrfToken) { jsonError(403, "Missing or stale control token; reload the page"); return false; }
  if (!server.header("Content-Type").startsWith("application/json")) { jsonError(415, "Use application/json"); return false; }
  if (!server.hasArg("plain") || server.arg("plain").length() > 8192) { jsonError(413, "JSON body missing or too large"); return false; }
  if (deserializeJson(doc, server.arg("plain")) || !doc.is<JsonObject>()) { jsonError(400, "Invalid JSON object"); return false; }
  return true;
}

void jsonOk(const char* message) {
  DynamicJsonDocument doc(512);
  doc["ok"] = true;
  doc["message"] = message;
  String body;
  serializeJson(doc, body);
  commonHeaders();
  server.send(200, "application/json", body);
}

#if defined(DATV_BOARD_S3_W5500)
// The dashboard and the arm endpoint use the same checks. A previous fault
// stays visible until the operator explicitly arms after a verified release.
const char* armBlocker(const StationOutput::Status& output) {
  const auto f = programFeedback();
  const auto& s = atemClient.state();
  if (nativeBlocksArm()) return "Wait for overlays and native macro feedback.";
  if (!output.available) return "OUT1 unavailable. Check the independent cutoff and I2C expander.";
  if (output.guard.armed) return "OUT1 is already armed.";
  if (!output.canArm()) return "Waiting for P0 input-mode readback. Verify physical release.";
  if (rebootScheduled) return "Controller restart pending.";
  if (settings.arbitration.policy != datv::MultiPolicy::W6cx) return "Select the W6CX policy.";
  if (controller.automatic()) return "Pause video automation before arming PTT.";
  if (!ethernetReady() || !f.synchronized || !f.valid || millis() - s.lastRxMs >= 1000)
    return settings.directRemote ? "Check the dashboard LAN and GVG100 Program feedback." :
                                   "Waiting for fresh ATEM Program feedback over Ethernet.";
  if (datv::TxGuard::staleInputs(millis(), lastInputPoll)) return "Receiver input polling is stale.";
  if (f.inTransition || f.inFlight) return "Wait for ATEM commands and transitions to finish.";
  if (!s.dsk[0].valid || !s.dsk[0].tieValid || (!settings.directRemote && !s.version))
    return "Waiting for DSK 1 status, tie and protocol feedback.";
  if (s.dsk[0].tied) return "Untie DSK 1 in ATEM Software Control.";
  if (settings.receiverDesk) {
    if (f.keyMoving || atemClient.pendingCommands()) return "Wait for key or routing changes.";
    return deskBlocker(millis());
  }
  if (f.keyMoving || f.keyOn) return "Take DSK 1 off air and wait for the fade to finish.";
  if (!settings.directRemote && !f.clipReady) return "Select a clip in Media Player 2 and check playback feedback.";
  return nullptr;
}

void pttAction() {
  DynamicJsonDocument doc(256);
  if (!writeRequest(doc)) return;
  const String action = doc["action"].as<String>();
  if (action == "release") {
    pauseAutomatic("Operator requested OUT1 release and paused Auto");
    jsonOk("Release requested. Check the physical transmitter.");
    return;
  }
  if ((doc["receiverDesk"] | false) != settings.receiverDesk || (settings.receiverDesk && !(doc["deskRevision"]=="M"))) {
    jsonError(409,"Automation profile changed. Use the appropriate dashboard."); return;
  }
  if (action != "arm" || !doc["activeHigh"].is<bool>() || !doc["verified"].is<bool>() ||
      !doc["verified"].as<bool>()) {
    jsonError(400, "Select the verified OUT1 active level and confirm the independent cutoff");
    return;
  }
  if (settings.directRemote && (!doc["keyIdVerified"].is<bool>() || !doc["keyIdVerified"].as<bool>())) {
    jsonError(400, "Confirm the preloaded DSK 1 station ID before arming direct RS-422.");
    return;
  }
  if (deskMode.pending) { jsonError(409,"Switch to Manual before arming."); return; }
  if (const char* blocker = armBlocker(out1.status())) {
    jsonError(409, blocker);
    return;
  }
  if (!out1.arm(doc["activeHigh"].as<bool>())) {
    jsonError(409, "OUT1 state changed. Verify release before arming.");
    return;
  }
  deskMode.change("Web");
  txSession = true;
  programCoordinator.reset();
  controller.setAutomatic(true, millis());
  logEvent("Operator armed W6CX automatic switching with OUT1 PTT");
  jsonOk("Auto and PTT armed. A qualified receiver requests OUT1.");
}

void checkTxSession(uint32_t now) {
  if (!txSession) return;
  if (datv::TxGuard::staleInputs(now, lastInputPoll)) {
    out1.stop(true);
    pauseAutomatic("Receiver polling stalled; check OUT1 release before rearming");
    controller.configure(settings.arbitration, now);
    previousLocks = {};
    rxStart={};
    return;
  }
  const auto tx = out1.status();
  if (tx.guard.fault) {
    pauseAutomatic("OUT1 supervision fault; verify physical release before rearming");
    return;
  }
  if (!tx.guard.armed) {
    logEvent("No lock timeout: OUT1 release requested; PTT disarmed");
    txSession = false;
    return;
  }
  const auto& s = atemClient.state();
  if (!controller.automatic() || !ethernetReady() || !atemClient.connected() ||
      now - s.lastRxMs >= 1000 || !s.programValid ||
      (!settings.directRemote && (!s.version || (settings.receiverDesk ? !s.mp1Selected : (!s.idClipLoaded || !s.idClipValid)))) ||
      !s.dsk[0].valid || !s.dsk[0].tieValid || s.dsk[0].tied) {
    out1.stop(true);
    pauseAutomatic("W6CX transmitter interlock lost; release OUT1");
  }
}
#endif

bool keyLinkEnabled() { return !settings.directRemote || settings.hybrid; }

bool linksAgree() {
  return !settings.hybrid || (atemClient.connected() && atemClient.keys().sameBuses(atemClient.state()));
}

bool freeForKeyFade() {
  const auto& s = atemClient.state();
  if (!atemClient.connected() || !linksAgree() || atemClient.pendingCommands() || !s.transitionValid ||
      s.inTransition || !s.dsk[0].valid || s.dsk[0].transitioning) return false;
  // During a live handoff the receiver wins. Never touch the router or OUT1.
  const auto& sel = controller.selection();
  return !controller.automatic() || !sel.eligibleCount || sel.source == s.program;
}

void keyStatus(JsonObject out) {
  auto& keys = atemClient.keys();
  const uint32_t now = millis();
  const bool live = keys.live(now);
  out["live"] = live;
  out["generation"] = keys.generation();
  out["aligned"] = linksAgree();
  out["ready"] = keys.ready(now) && atemClient.connected() && linksAgree();
  out["fadeReady"] = keys.ready(now) && freeForKeyFade() && keys.canFade();
  out["target"] = keys.target();
  out["phase"] = keys.phase();
  out["error"] = keys.error();
  auto air = out.createNestedArray("air");
  auto fill = out.createNestedArray("fill");
  for (unsigned k=1; k<=4; ++k) {
    const int32_t a = keys.air(k), f = keys.fill(k);
    if (live && (a == 0 || a == 1)) air.add(a == 1); else air.add(nullptr);
    if (live && f != atem::Production::unknown) fill.add(f); else fill.add(nullptr);
  }
}

// Native ATEM slots can contain arbitrary recorded operations. They never
// inherit overlay privileges from a name, button number or client flag.
bool manualReleased() {
  if (controller.automatic() || rebootScheduled) return false;
#if defined(DATV_BOARD_S3_W5500)
  const auto out=out1.status();
  if (txSession || out.guard.armed || out.applied || !out.released) return false;
#endif
  return true;
}

bool canOverlay(uint32_t now) {
  return keyLinkEnabled() && atemClient.connected() && linksAgree() &&
      !atemClient.pendingCommands() && atemClient.keys().ready(now) &&
      !nativePending && atemClient.production().nativeIdle() && !rebootScheduled;
}

void bankStatus(JsonObject out) {
  datv::writeBank(out,bank);
  out["active"]=overlay.active();
  out["token"]=overlay.token();
  out["detail"]=overlay.detail();
  out["remainingMs"]=overlay.remaining(millis());
  out["manual"]=manualReleased();
  out["pending"]=nativePending;
  out["ready"]=canOverlay(millis()) && !overlay.busy();
  if (!keyLinkEnabled() || !atemClient.keys().live(millis())) return;
  auto names=out.createNestedObject("names");
  const auto& p=atemClient.production();
  for (int i=1;i<=p.slotCount();++i)
    if (*p.slotName(i)) names[String(i)]=p.slotName(i);
}

void macroRequest(JsonObjectConst in) {
  if (in["op"]=="stop") {
    if (!in["token"].is<uint32_t>() || !overlay.stop(in["token"].as<uint32_t>())) {
      jsonError(409,"No matching timed overlay"); return;
    }
    jsonOk("Removing timed keys. Check tally."); return;
  }
  if (!in["revision"].is<uint32_t>() || in["revision"].as<uint32_t>()!=bank.revision) {
    jsonError(409,"Shortcuts changed. Reload the assignment."); return;
  }
  unsigned id=in["pad"].as<unsigned>();
  if (!in["pad"].is<uint8_t>() || !id || id>8) {
    jsonError(400,"Select a shortcut from 1 to 8"); return;
  }
  if (in["op"]=="save") {
    if (!manualReleased() || overlay.busy() || nativePending || atemClient.production().nativeActive()) {
      jsonError(409,"Save assignments while idle with Auto paused and PTT released"); return;
    }
    auto next=bank;
    if (!datv::readPad(in["assignment"].as<JsonObjectConst>(),next.pads[id-1]) || !next.valid()) {
      jsonError(400,"Check shortcut label, actions and trigger. Each event can have one assignment."); return;
    }
    if (++next.revision==0) ++next.revision;
    if (!datv::saveBank(next)) { jsonError(500,"Could not store assignment"); return; }
    bank=next;
    logEvent(String("Saved shortcut ")+id);
    jsonOk("Shortcut saved on the controller."); return;
  }
  if (in["op"]!="run" || !in["generation"].is<uint32_t>() ||
      in["generation"].as<uint32_t>()!=atemClient.keys().generation() ||
      !canOverlay(millis()) || overlay.busy()) {
    jsonError(409,"Wait for current key and macro feedback"); return;
  }
  const auto& pad=bank.pads[id-1];
  if (pad.slot) {
    if (!in["confirmSlot"].is<uint8_t>() ||
        in["confirmSlot"].as<unsigned>()!=pad.slot ||
        !sendNative("macro",pad.slot)) {
      jsonError(409,"Native macro requires a confirmed slot, manual mode and PTT released"); return;
    }
  } else if (!overlay.start(pad,id,millis())) {
    jsonError(409,"Check assignment, switcher feedback and key availability"); return;
  }
  ++acceptedCommands;
  logEvent(String("Shortcut ")+id+" requested");
  jsonOk("Shortcut requested. Check live feedback.");
}

// The routing and OUT1 passes have already run. No sleeps, switcher macros,
// Program writes, PTT operations or calls to pauseAutomatic on this path.
void serviceMacros(uint32_t now) {
  const auto& prod=atemClient.production();
  auto& keys=atemClient.keys();
  if (nativePending && keys.live(now) && keys.idleWire() &&
      (keys.generation()!=nativeGeneration || prod.nativeReports(nativeRecord)!=nativeBefore) &&
      (prod.nativeIdle() || prod.nativeActive())) nativePending=false;
  const bool live=keyLinkEnabled() && atemClient.connected() && keys.live(now);
  const auto was=overlay.active();
  overlay.tick(now,live && canOverlay(now),prod.nativeActive());
  if (was && !overlay.busy()) logEvent(String("Shortcut ")+was+" "+overlay.detail());
  const auto& s=atemClient.state();
  const auto& sel=controller.selection();
  uint16_t levels=0;
  for (unsigned i=0;i<4;++i)
    if (controller.inputs()[i].locked && settings.arbitration.inputs[i].enabled &&
        s.programValid && s.program==settings.arbitration.inputs[i].source && sel.eligibleCount)
      levels |= 1u << (i+1);
  const uint32_t left=programCoordinator.idleRemaining(now);
  if (!sel.eligibleCount) levels |= 1u<<5;
  if (left && left<=240000u) levels |= 1u<<6;
  if (s.dsk[0].valid && s.dsk[0].onAir) levels |= 1u<<7;
  if (left && left<=180000u) levels |= 1u<<8;
  const bool enabled=!settings.receiverDesk && controller.automatic() && live && !nativePending && prod.nativeIdle();
  const uint16_t edges=triggers.sample(enabled,keys.generation(),levels);
  // A bus change can reach GVG and UDP a few polls apart. Allow a short
  // alignment window only while the original condition is still true.
  static uint32_t deadlineStart=0, queuedGeneration=0;
  static unsigned queued=0;
  if (!enabled || queuedGeneration!=keys.generation()) queued=0;
  if (edges) {
    for (unsigned i=0;i<8;++i) {
      const auto& pad=bank.pads[i];
      if (!pad.trigger || !(edges & (1u<<pad.trigger))) continue;
      if (overlay.busy() || queued) { logEvent(String("Busy. Skipped shortcut ")+(i+1)); continue; }
      queued=i+1;
      queuedGeneration=keys.generation();
      deadlineStart=now;
    }
  }
  if (!queued) return;
  const auto& pad=bank.pads[queued-1];
  if (!(levels & (1u<<pad.trigger)) || now-deadlineStart>=1200u || overlay.busy()) {
    logEvent(String("Expired shortcut ")+queued); queued=0; return;
  }
  if (!canOverlay(now)) return;
  const bool ok=overlay.start(pad,queued,now);
  if (ok) ++acceptedCommands;
  logEvent(String(ok ? "Triggered shortcut " : "Skipped shortcut ")+queued);
  queued=0;
}

void sendStatus() {
  if (!authenticate()) return;
  const bool compact = server.uri()=="/api/desk";
  DynamicJsonDocument doc(compact ? 12288 : 32768);
  if (!compact) bankStatus(doc.createNestedObject("macros"));
  const auto now=millis();
  auto d=doc.createNestedObject("desk");
  const auto* why=deskBlocker(now);
  d["blockedBy"]=why ? why : "";
  d["phase"]=desk.phase();
  d["autoPending"]=deskMode.pending;
  d["modeOrigin"]=deskMode.origin;
  d["modeRevision"]=deskMode.revision;
#if defined(DATV_BOARD_S3_W5500)
  d["in8Known"]=modeSwitch.ready;
  d["in8Closed"]=modeSwitch.closed;
#endif
  d["pending"]=drive.waiting;
  d["returnMs"]=desk.returnLeft(now);
  d["session"]=desk.first!=0;
  d["rxStarted"]=rxStart.qualified;
  d["key3Ready"]=atemClient.keys().live(now) && atemClient.keys().fill(3)==1;
  d["key1Ready"]=atemClient.keys().live(now) && atemClient.keys().fill(1)==3;
  d["txMs"]=desk.txLeft(now);
  d["targetProgram"]=desk.target.pgm;
  d["targetPreview"]=desk.target.pvw;
  d["targetKeys"]=desk.target.keys;
  d["targetDsk"]=desk.target.dsk;
  d["mp1Selected"]=atemClient.connected() && atemClient.state().mp1Selected;
  auto order=d.createNestedArray("order");
  const auto locks=deskLocks();
  for (unsigned i=0;i<locks.count;++i) order.add(locks.src[i]);
  doc["csrfToken"] = csrfToken;
  doc["uptimeMs"] = static_cast<uint64_t>(esp_timer_get_time() / 1000);
  doc["mode"] = controller.automatic() ? "auto" : "manual";
  doc["board"] = board::name;
  if (wiredOnly) doc["capabilities"]["wiredOnly"] = true;
#if defined(DATV_BOARD_S3_W5500)
  doc["capabilities"]["s3Remote"] = true;
  d["pc2TCP"]=settings.receiverDesk;
  d["pc2KeyReady"]=pc2Key.length()==64;
  d["pc2LeaseMs"]=pc2.held && now-pc2.last<pc2.ttl ? pc2.ttl-(now-pc2.last) : 0;
  auto tx = doc.createNestedObject("ptt");
  const auto output = out1.status();
  const char* blocker = armBlocker(output);
  tx["ready"] = !blocker;
  tx["blockedBy"] = blocker ? blocker : "";
  tx["armed"] = output.guard.armed;
  tx["applied"] = output.applied;
  tx["released"] = output.released;
  tx["fault"] = output.guard.fault || !output.available;
#endif
  auto network = doc.createNestedObject("network");
  network["link"] = uplinkReady();
  network["ip"] = uplinkReady() ? uplinkIP().toString() : String();
  network["interface"] = ethernetReady() ? "Ethernet" : wifiReady() ? "Wi-Fi" : wiredOnly ? "No link" : "Setup AP";
  network["apSsid"] = apRunning ? apSsid : String();
  network["apIp"] = apRunning ? WiFi.softAPIP().toString() : String();
  auto switcher = doc.createNestedObject("atem");
  const auto& state = atemClient.state();
  const auto& stats = atemClient.stats();
  switcher["configured"] = settings.directRemote || !settings.atemIp.isEmpty();
  switcher["connected"] = atemClient.connected();
  switcher["status"] = atemClient.statusText();
  switcher["error"] = atemClient.errorText();
  if (atemClient.connected() && state.programValid) switcher["program"] = state.program;
  else switcher["program"] = nullptr;
  if (atemClient.connected() && state.previewValid) switcher["preview"] = state.preview;
  else switcher["preview"] = nullptr;
  switcher["inTransition"] = atemClient.connected() && state.transitionValid && state.inTransition;
  if (atemClient.connected() && state.fadeToBlackValid) switcher["fadeToBlack"] = state.fadeToBlack;
  else switcher["fadeToBlack"] = nullptr;
  switcher["transport"] = settings.directRemote ? "RS-422" : "Ethernet";
  switcher["hybrid"] = settings.hybrid;
  if (keyLinkEnabled()) keyStatus(switcher.createNestedObject("keys"));
  if (settings.directRemote) switcher["maxSource"] = 8;
  auto keys = switcher.createNestedArray("dsk");
  for (unsigned i=0; i<2; ++i) {
#if defined(DATV_BOARD_S3_W5500)
    const auto& key = atemClient.dskState(i);
    if (i == 1 && settings.hybrid && !atemClient.keys().live(millis())) { keys.add(nullptr); continue; }
#else
    const auto& key = state.dsk[i];
#endif
    if (!atemClient.connected() || !key.valid) { keys.add(nullptr); continue; }
    auto status = keys.createNestedObject();
    status["onAir"] = key.onAir;
    status["inTransition"] = key.transitioning;
    if (key.tieValid) status["tied"] = key.tied;
  }
  if (!compact && keyLinkEnabled() && atemClient.keys().live(millis())) {
    auto production = switcher.createNestedObject("production");
    atemClient.production().visit([](void* ctx, const char* name, const int32_t* values, size_t count) {
      auto field = static_cast<JsonObject*>(ctx)->createNestedArray(name);
      for (size_t i = 0; i < count; ++i) {
        if (values[i] == atem::Production::unknown) field.add(nullptr);
        else field.add(values[i]);
      }
    }, &production);
  }
  switcher["product"] = state.product;
  switcher["version"] = state.version;
  switcher["lastRxMs"] = state.lastRxMs;
  switcher["commandsSent"] = acceptedCommands;
  switcher["errors"] = applicationErrors + stats.malformedPackets + stats.sendErrors + stats.droppedCommands;
  switcher["pendingCommands"] = atemClient.pendingCommands();
  switcher["retransmissions"] = stats.retransmissions;
  auto automatic = doc.createNestedObject("automatic");
  const auto& selection = controller.selection();
  const auto desired = settings.arbitration.policy == datv::MultiPolicy::W6cx ?
      programCoordinator.desiredSource() : selection.source;
  if (settings.receiverDesk && desk.initialized) automatic["desiredSource"]=desk.target.pgm;
  else if (desired == datv::kNoSource) automatic["desiredSource"] = nullptr;
  else automatic["desiredSource"] = desired;
  automatic["id"] = programCoordinator.idStatus();
  automatic["idle"] = programCoordinator.idleStatus();
  automatic["idleRemainingMs"] = programCoordinator.idleRemaining(millis());
  automatic["reason"] = settings.receiverDesk ? desk.phase() : selection.reason;
  if (settings.receiverDesk) {
    automatic["idleRemainingMs"]=desk.txLeft(now);
    automatic["idle"]=desk.phase();
    automatic["id"]="MP1";
  }
  automatic["eligibleCount"] = selection.eligibleCount;
  automatic["remainingMs"] = selection.remainingMs;
  auto inputs = doc.createNestedArray("inputs");
  for (size_t i = 0; i < datv::kInputCount; ++i) {
    auto input = inputs.createNestedObject();
    const auto& rule = settings.arbitration.inputs[i];
    const auto& sampled = controller.inputs()[i];
    input["index"] = i;
    input["gpio"] = board::alarmPins[i];
#if defined(DATV_BOARD_S3_W5500)
    if (settings.receiverDesk && i==1) {input["gpio"]=nullptr; input["transport"]="tcp";}
#endif
    input["label"] = settings.labels[i];
    input["source"] = rule.source;
    input["enabled"] = rule.enabled;
    input["activeHigh"] = rule.activeHigh;
    input["priority"] = rule.priority;
    input["rawHigh"] = sampled.rawHigh;
    input["known"] = true;
    input["asserted"] = sampled.rawHigh == rule.activeHigh;
    input["locked"] = sampled.locked;
    input["qualifying"] = sampled.qualifying;
    input["remainingMs"] = sampled.remainingMs;
  }
  auto eventJson = doc.createNestedArray("events");
  for (size_t n = 0; n < eventCount && (!compact || n<1); ++n) {
    const auto& entry = events[(eventHead + events.size() - n - 1) % events.size()];
    auto event = eventJson.createNestedObject();
    event["uptimeMs"] = entry.uptimeMs;
    event["message"] = entry.message;
  }
  settingsToJson(settings, doc.createNestedObject("config"));
  if (doc.overflowed()) { jsonError(500, "Status buffer exhausted"); return; }
  String body;
  serializeJson(doc, body);
  commonHeaders();
  server.send(200, "application/json", body);
}

// Only the commissioned desk can start at boot. Legacy maps stay manual.
void requestDesk(bool automatic, const char *origin) {
  if (!automatic) {
    pauseAutomatic("Manual mode requested. OUT1 release requested.");
    deskMode.change(origin);
  } else if (controller.automatic()) {
    deskMode.change(origin); // same mode, new authority; never re-arm
  } else {
    deskMode.change(origin,true);
    logEvent("Auto requested. Waiting for desk feedback.");
  }
}
void serviceDeskMode(uint32_t now) {
#if defined(DATV_BOARD_S3_W5500)
  const bool changed=modeSwitch.changed(now,digitalRead(board::modeSwitch)==LOW);
  if (!settings.receiverDesk || rebootScheduled) return;
  if (changed) requestDesk(modeSwitch.closed,"IN8");
  if (!deskMode.pending || controller.automatic() || deskBlocker(now) ||
      atemClient.pendingCommands() || datv::TxGuard::staleInputs(now,lastInputPoll)) return;
  const auto feedback=programFeedback();
  if (!feedback.keyValid || feedback.keyMoving || !atemClient.keys().ready(now)) return;
  programCoordinator.reset();
  controller.setAutomatic(true,now);
  deskMode.change(deskMode.origin);
  logEvent("Automatic video switching active. PTT remains disarmed.");
#else
  (void)now;
#endif
}

void setMode() {
  DynamicJsonDocument doc(512);
  if (!writeRequest(doc)) return;
  const String mode = doc["mode"].as<String>();
  if (mode != "auto" && mode != "manual") { jsonError(400, "Mode must be auto or manual"); return; }
  if (settings.receiverDesk && (doc["receiverDesk"] | false) && doc["deskRevision"]=="M") {
    if (doc.containsKey("expectedRevision") && (!doc["expectedRevision"].is<uint32_t>() ||
        doc["expectedRevision"].as<uint32_t>()!=deskMode.revision)) {
      jsonError(409,"Mode changed at the controller. Check the current mode."); return;
    }
    requestDesk(mode=="auto","Web");
    jsonOk("Mode request processed. Check the controller readback.");
    return;
  }
  if (mode == "auto") {
    if ((doc["receiverDesk"] | false) != settings.receiverDesk || (settings.receiverDesk && !(doc["deskRevision"]=="M"))) {
      jsonError(409,"Start the selected profile on its own dashboard."); return;
    }
    if (settings.receiverDesk) {
      if (const auto* why=deskBlocker(millis())) {jsonError(409,why);return;}
    }
    if (nativeBlocksArm()) { jsonError(409,"Wait for overlays and native macros to finish"); return; }
    if (!atemClient.connected()) { jsonError(409, "Connect to the ATEM and receive feedback before resuming Auto"); return; }
    if (!controller.automatic()) {
      if (settings.arbitration.policy == datv::MultiPolicy::W6cx &&
          (!programFeedback().keyValid || programFeedback().keyMoving)) {
        jsonError(409, "Verify DSK 1 and protocol feedback before arming W6CX"); return;
      }
      if (atemClient.pendingCommands() > 0) { jsonError(409, "Wait for pending manual commands before resuming Auto"); return; }
      programCoordinator.reset();
      controller.setAutomatic(true, millis());
      logEvent("Operator resumed automatic switching");
    }
  } else pauseAutomatic("Operator paused automatic switching");
  jsonOk(mode == "auto" ? "Automatic switching resumed" : "Automatic switching paused");
}

void keyAction(JsonObjectConst in) {
  if (!keyLinkEnabled() || !atemClient.connected()) {
    jsonError(409, "Enable Hybrid or Ethernet and wait for ATEM feedback"); return;
  }
  if (!linksAgree()) {
    jsonError(409, "Wait for matching GVG and Ethernet Program and Preview feedback"); return;
  }
  using Op = atem::Upstream::Op;
  Op op;
  if (in["op"] == "cut") op = Op::Cut;
  else if (in["op"] == "fill") op = Op::Fill;
  else if (in["op"] == "fade") op = Op::Fade;
  else { jsonError(400, "Unknown key operation"); return; }
  if (!in["target"].is<uint8_t>() || !in["value"].is<int32_t>() ||
      !in["expected"].is<int32_t>() || !in["generation"].is<uint32_t>() ||
      (op == Op::Fade && !in["frames"].is<uint8_t>())) {
    jsonError(400, "Missing or invalid key operation parameters"); return;
  }
  const auto result = atemClient.keys().start(op, in["target"].as<unsigned>(),
      in["value"].as<int32_t>(), in["expected"].as<int32_t>(), in["frames"].as<unsigned>(),
      in["generation"].as<uint32_t>(), millis(), freeForKeyFade());
  if (result == atem::Result::Invalid) { jsonError(400, "Invalid key, fill or duration"); return; }
  if (result != atem::Result::Accepted) {
    jsonError(409, "Key busy or feedback changed. Check tally and transition settings."); return;
  }
  ++acceptedCommands;
  logEvent(String("KEY ") + in["target"].as<unsigned>() + " " + in["op"].as<String>() +
           " requested. Waiting for Ethernet feedback.");
  jsonOk("Key requested. Check ATEM tally.");
}

void manualAction() {
  DynamicJsonDocument doc(1536);
  if (!writeRequest(doc)) return;
  String action = doc["action"].as<String>();
  if (settings.receiverDesk && deskMode.requested(controller.automatic())) {
    jsonError(409,"Pause receiver automation before manual commands"); return;
  }
  if (action=="key" && settings.receiverDesk && doc["op"]=="fill" &&
      (doc["target"].as<unsigned>()==1 || doc["target"].as<unsigned>()==3) &&
      (!manualReleased() || atemClient.keys().air(doc["target"].as<unsigned>())!=0)) {
    jsonError(409,"Pause, release OUT1 and take the selected key off air before changing its fill.");return;
  }
  if (action == "macroPad") { macroRequest(doc.as<JsonObjectConst>()); return; }
  if (overlay.busy() && (action=="key" || action=="production")) {
    jsonError(409,"Wait for overlay feedback or end the timed overlay"); return;
  }
  if (action == "key") {
    keyAction(doc.as<JsonObjectConst>());
    return;
  }
  if (atemClient.keys().busy() && action != "preview") {
    jsonError(409, "Wait for key feedback before manual switcher changes"); return;
  }
  const bool hybridEdit = settings.hybrid && (action == "production" || action == "dsk2_on" ||
                          action == "dsk2_off" || action == "dsk2_auto");
  if (hybridEdit && (!linksAgree() || !atemClient.connected() || !atemClient.keys().ready(millis()) || atemClient.pendingCommands())) {
    jsonError(409, "Wait for both hybrid links and switcher feedback"); return;
  }
  if (settings.directRemote && !hybridEdit && action != "program" && action != "preview" &&
      action != "dsk1_on" && action != "dsk1_off" && action != "dsk1_auto") {
    jsonError(409, "Direct GVG100 supports Program, Preview and DSK 1 only"); return;
  }
  if (action == "production") {
    const auto control = doc["control"].as<JsonString>();
    if (!control.c_str() || control.size() > 32 || strlen(control.c_str()) != control.size() ||
        !doc["target"].is<uint16_t>() || !doc["value"].is<int32_t>()) {
      jsonError(400, "Expected control name, integer target and value"); return;
    }
    // The GVG station ID and primary bus must never acquire a second writer.
    if (settings.hybrid && (!strcmp(control.c_str(), "position") ||
        (!strncmp(control.c_str(), "dsk", 3) && doc["target"].as<uint16_t>() == 1))) {
      jsonError(409, "Use Ethernet primary for the T-bar or DSK 1 setup"); return;
    }
    if (!strcmp(control.c_str(),"macro") || !strcmp(control.c_str(),"macroRecord")) {
      const int value=doc["value"].as<int32_t>();
      const bool stopping=value==0;
      if (!keyLinkEnabled() || !atemClient.keys().live(millis()) || doc["target"].as<unsigned>()!=1 ||
          (!stopping && (!doc["generation"].is<uint32_t>() ||
            doc["generation"].as<uint32_t>()!=atemClient.keys().generation())) ||
          !sendNative(control.c_str(),value)) {
        jsonError(409,"Check native slot, feedback, manual mode and PTT release"); return;
      }
      ++acceptedCommands;
      logEvent("ATEM macro command requested");
      jsonOk("Native command requested. Verify macro status."); return;
    }
    const bool upstream = atem::Production::isUpstream(control.c_str());
    if (upstream && !atemClient.keys().ready(millis())) {
      jsonError(409, "Wait for current key feedback"); return;
    }
    const auto result = atemClient.adjust(control.c_str(), doc["target"], doc["value"]);
    if (result == atem::Result::Invalid) {
      jsonError(400, "Invalid production control, target or value"); return;
    }
    if (result != atem::Result::Accepted) {
      jsonError(409, "Not sent: check ATEM feedback, pending commands and slot availability"); return;
    }
    if (upstream) {
      ++acceptedCommands;
      logEvent(String("Upstream key adjustment requested: ") + control.c_str());
      jsonOk("Key requested. Verify switcher feedback.");
      return;
    }
    // No older packet was pending. Keep the newly sent manual command alive.
    releaseTx();
    controller.setAutomatic(false, millis());
    programCoordinator.reset();
    ++acceptedCommands;
    logEvent(String("Production: ") + control.c_str() + " " + doc["target"].as<uint16_t>() +
             " = " + doc["value"].as<int32_t>() + "; automation paused");
    jsonOk("Sent. Check switcher feedback before continuing.");
    return;
  }
  const bool hasSource = action == "program" || action == "preview" || action == "mix";
  const bool keyAction = action == "dsk1_on" || action == "dsk1_off" || action == "dsk1_auto" ||
                         action == "dsk2_on" || action == "dsk2_off" || action == "dsk2_auto";
  if (!hasSource && !keyAction && action != "cut" && action != "auto" && action != "ftb") {
    jsonError(400, "Unknown ATEM action"); return;
  }
  uint16_t source = 0;
  if (hasSource) {
    if (!doc["source"].is<uint16_t>() || doc["source"].as<uint16_t>() > datv::kAtemInputCount) {
      jsonError(400, "Source must be Black (0) or input 1–10"); return;
    }
    source = doc["source"].as<uint16_t>();
    if (settings.directRemote && source > 8) {
      jsonError(400, "GVG100 requires Black or input 1-8"); return;
    }
  }
  const bool reconnecting = action != "preview" && pauseAutomatic("Manual on-air control; automation paused");
  if (!atemClient.connected()) {
    jsonError(409, reconnecting ? "Auto paused; previous unacknowledged commands abandoned. ATEM reconnecting: retry after feedback returns." : "ATEM is disconnected; command was not queued");
    return;
  }
  const uint8_t key = keyAction && action[3] == '2' ? 1 : 0;
  bool accepted = keyAction ? (action.endsWith("_auto") ? atemClient.autoDsk(key) :
                              atemClient.setDsk(key, action.endsWith("_on"))) :
                  action == "mix" ? atemClient.mixTo(source) :
                  action == "program" ? atemClient.setProgram(source) :
                  action == "preview" ? atemClient.setPreview(source) :
                  action == "cut" ? atemClient.cut() :
                  action == "auto" ? atemClient.autoTransition() : atemClient.fadeToBlack();
  if (!accepted) { ++applicationErrors; jsonError(503, "Command rejected; check pending work, feedback, DSK ties and transitions"); return; }
  ++acceptedCommands;
  logEvent(String("Manual ATEM action: ") + action + (hasSource ? String(" ") + source : String()));
  jsonOk("Command accepted; on-air indication updates from ATEM feedback");
}

void setConfig() {
  DynamicJsonDocument doc(8192);
  if (!writeRequest(doc)) return;
  if (nativeBlocksArm()) { jsonError(409,"Finish the macro before changing setup"); return; }
  Settings next = settings;
  String error;
  if (!settingsFromJson(doc.as<JsonObjectConst>(), next, error)) { jsonError(400, error); return; }
  if ((settings.receiverDesk || next.receiverDesk) && !manualReleased()) {
    jsonError(409,"Pause and verify OUT1 release before changing profiles"); return;
  }
  if (settings.receiverDesk && !doc.containsKey("receiverDesk")) {
    jsonError(409,"Use Receiver desk Setup to leave the station profile first"); return;
  }
  if (wiredOnly && (!next.wifiSsid.isEmpty() || !next.wifiPassword.isEmpty())) {
    jsonError(400, "This board uses wired Ethernet only");
    return;
  }
  const bool networkChanged = next.hostname != settings.hostname || next.wifiSsid != settings.wifiSsid || next.wifiPassword != settings.wifiPassword;
  const bool passwordChanged = next.adminPassword != settings.adminPassword;
  const bool addressChanged = next.directRemote != settings.directRemote ||
                              next.hybrid != settings.hybrid ||
                              ((!next.directRemote || next.hybrid) && next.atemIp != settings.atemIp);
  if (!saveSettings(next)) { ++applicationErrors; jsonError(500, "Settings could not be saved"); return; }
  pauseAutomatic("Settings saved; automation paused for verification");
  settings = next;
  controller.configure(settings.arbitration, millis());
  previousLocks = {};
  rxStart={};
  if (addressChanged) beginAtem();
  // Updating polarity never changes a pin to OUTPUT; field wiring remains read-only.
  configureInputPins();
  logEvent("Configuration applied");
  DynamicJsonDocument response(512);
  response["ok"] = true;
  response["rebootRequired"] = networkChanged || passwordChanged;
  response["reauthRequired"] = passwordChanged;
  response["message"] = networkChanged || passwordChanged ? "Saved. Reboot to apply network/setup AP settings. Auto is paused." : "Saved and applied. Auto is paused.";
  String body;
  serializeJson(response, body);
  commonHeaders();
  server.send(200, "application/json", body);
}

void serveAsset(const char* mime, const uint8_t* bytes, size_t size) {
  if (!authenticate()) return;
  commonHeaders();
  server.sendHeader("Content-Encoding", "gzip");
  server.sendHeader("Content-Security-Policy", "default-src 'self'; object-src 'none'; base-uri 'none'; frame-ancestors 'none'");
  server.send_P(200, mime, reinterpret_cast<const char*>(bytes), size);
}

#if defined(DATV_BOARD_S3_W5500)
void pc2ReadyPost() {
  // No selector, arm, route or arbitrary GPIO parameters. One publisher only.
  const String h=server.header("X-W6CX-Ready");
  if (pc2Key.length()!=64 || h.length()!=64) { jsonError(403,"Denied"); return; }
  unsigned diff=0;
  for (size_t i=0;i<64;i++) diff|=h[i]^pc2Key[i];
  if (diff) { jsonError(403,"Denied"); return; }
  const String body=server.arg("plain");
  if (server.header("Content-Type")!="text/plain" || (body!="on" && body!="off")) {
    jsonError(400,"Expected text/plain on or off"); return;
  }
  if (body=="off") pc2.clear();
  else if (!pc2.pulse(millis(),settings.receiverDesk && controller.automatic() && ethernetReady(),desk.first!=0)) {
    jsonError(409,"Waiting for an RX1 or PC1 session"); return;
  }
  server.send(200,"text/plain",body);
}
#endif

void configureWeb() {
  const char* headers[] = {"X-CSRF-Token", "Content-Type", "X-W6CX-Ready"};
  server.collectHeaders(headers, 3);
#if defined(DATV_BOARD_S3_W5500)
  server.on("/api/pc2-ready", HTTP_POST, pc2ReadyPost);
#endif
#if defined(DATV_BOARD_S3_W5500)
  server.on("/", HTTP_GET, [] { serveAsset("text/html; charset=utf-8", STATION_HTML_GZ, STATION_HTML_GZ_LEN); });
  server.on("/station.css", HTTP_GET, [] { serveAsset("text/css; charset=utf-8", STATION_CSS_GZ, STATION_CSS_GZ_LEN); });
  server.on("/station.js", HTTP_GET, [] { serveAsset("application/javascript", STATION_JS_GZ, STATION_JS_GZ_LEN); });
#else
  server.on("/", HTTP_GET, [] { serveAsset("text/html; charset=utf-8", INDEX_HTML_GZ, INDEX_HTML_GZ_LEN); });
#endif
  server.on("/advanced", HTTP_GET, [] { serveAsset("text/html; charset=utf-8", INDEX_HTML_GZ, INDEX_HTML_GZ_LEN); });
  server.on("/app.css", HTTP_GET, [] { serveAsset("text/css; charset=utf-8", APP_CSS_GZ, APP_CSS_GZ_LEN); });
  server.on("/production.js", HTTP_GET, [] { serveAsset("application/javascript", PRODUCTION_JS_GZ, PRODUCTION_JS_GZ_LEN); });
  server.on("/app.js", HTTP_GET, [] { serveAsset("application/javascript", APP_JS_GZ, APP_JS_GZ_LEN); });
  server.on("/api/desk", HTTP_GET, sendStatus);
  server.on("/api/status", HTTP_GET, sendStatus);
  server.on("/api/mode", HTTP_POST, setMode);
#if defined(DATV_BOARD_S3_W5500)
  server.on("/api/ptt", HTTP_POST, pttAction);
#endif
  server.on("/api/action", HTTP_POST, manualAction);
  server.on("/api/config", HTTP_POST, setConfig);
  server.on("/api/reboot", HTTP_POST, [] {
    DynamicJsonDocument doc(256);
    if (!writeRequest(doc)) return;
    pauseAutomatic("Operator requested controller restart");
    rebootScheduled = true;
    rebootAt = millis();
    jsonOk("Restart scheduled. The configured desk will request video Auto.");
  });
  server.onNotFound([] { if (authenticate()) jsonError(404, "Not found"); });
  server.begin();
}
}  // namespace

void setup() {
  Serial.begin(115200);
#if defined(DATV_BOARD_S3_W5500)
  out1.begin();
  pinMode(board::modeSwitch, INPUT_PULLUP);
  out1.supervise();
#endif
  // Start RF before esp_random() generates credentials and the control token.
  // AP mode is enabled only by softAP() after its password has been supplied.
  WiFi.mode(WIFI_STA);
#if defined(DATV_BOARD_S3_W5500)
  loadPc2Key();
#endif
  settings = defaultSettings();
  datv::loadBank(bank);
  if (!loadSettings(settings)) {
    if (!saveSettings(settings)) logEvent("Settings storage unavailable; credentials will change after restart");
    logEvent("Factory configuration created");
  }
  controller.configure(settings.arbitration, millis());
  configureInputPins();
  char suffix[7];
  uint8_t baseMac[6] = {};
  esp_efuse_mac_get_default(baseMac);
  snprintf(suffix, sizeof(suffix), "%02X%02X%02X", baseMac[3], baseMac[4], baseMac[5]);
  apSsid = String("DATV-ATEM-") + suffix;
  char token[33];
  snprintf(token, sizeof(token), "%08lx%08lx%08lx%08lx", static_cast<unsigned long>(esp_random()),
           static_cast<unsigned long>(esp_random()), static_cast<unsigned long>(esp_random()), static_cast<unsigned long>(esp_random()));
  csrfToken = token;
#if defined(DATV_BOARD_S3_W5500)
  // STA supplied entropy for the credentials above. Don't join Wi-Fi, start
  // a fallback AP, or silently switch the ATEM session away from Ethernet.
  WiFi.mode(WIFI_OFF);
  SPI.begin(board::ethSck, board::ethMiso, board::ethMosi);
  if (!ETH.begin(ETH_PHY_W5500, 1, board::ethCs, board::ethIrq, board::ethReset, SPI)) {
    logEvent("W5500 initialization failed");
  } else {
    ETH.setHostname(settings.hostname.c_str());
  }
#else
  Serial.printf("\nDATV ATEM controller\nBoard: %s\nWeb username: admin\nDevice password: %s\nSetup AP: %s\n", board::name, settings.adminPassword.c_str(), apSsid.c_str());
  WiFi.setHostname(settings.hostname.c_str());
  WiFi.setSleep(false);
  if (!settings.wifiSsid.isEmpty()) {
    WiFi.setAutoReconnect(true);
    WiFi.begin(settings.wifiSsid.c_str(), settings.wifiPassword.c_str());
  }
#if defined(DATV_BOARD_POE_ISO)
  if (!ETH.begin(0, 12, 23, 18, ETH_PHY_LAN8720, ETH_CLOCK_GPIO17_OUT)) logEvent("Ethernet initialization failed");
  ETH.setHostname(settings.hostname.c_str());
#endif
  if (!board::ethernet && settings.wifiSsid.isEmpty()) startSetupAp();
#endif
  noUplinkSince = millis();
  if (settings.directRemote) beginAtem();
  configureWeb();
#if defined(DATV_BOARD_S3_W5500)
  deskMode.boot(settings.receiverDesk);
  logEvent(deskMode.pending ? "Boot Auto pending ATEM verification. OUT1 disarmed." :
                             "Apply the Ethernet desk profile before automatic operation.");
#endif
}

void loop() {
  const uint32_t now = millis();
#if defined(DATV_BOARD_S3_W5500)
  // USB CDC may enumerate long after a headless boot. A local operator can
  // retrieve commissioning details without blocking for a host at startup.
  if (Serial.available() && Serial.read() == '?') {
    Serial.printf("%s\nEthernet: %s\nWeb username: admin\nDevice password: %s\n",
                  board::name, ETH.localIP().toString().c_str(), settings.adminPassword.c_str());
    Serial.printf("PC2 ready key: %s\n",pc2Key.length()==64 ? pc2Key.c_str() : "unavailable");
  }
#endif
  maintainNetwork(now);
  atemClient.tick();
  const uint32_t sampleAt = millis();
#if defined(DATV_BOARD_S3_W5500)
  // Check the *previous* poll before sampleInputs overwrites its timestamp.
  checkTxSession(sampleAt);
#endif
  sampleInputs(sampleAt);
  observeAtem(sampleAt);
  serviceDeskMode(sampleAt);
  runAutomatic(sampleAt);
#if defined(DATV_BOARD_S3_W5500)
  if (txSession) {
    checkTxSession(millis());
    if (txSession && settings.receiverDesk) out1.renew(sampleAt,drive.permit(desk,sampleAt),drive.hasRoute ? desk.txLeft(sampleAt) : 0);
    else if (txSession) out1.renew(sampleAt, programCoordinator.requestPtt(), programCoordinator.idleRemaining(sampleAt));
  }
#endif
  // Run after GPIO, routing and watchdog service. The overlay transaction never
  // holds a loop pass waiting for a tally or delays sampling with a sleep.
  atemClient.keys().tick(millis(), freeForKeyFade());
  serviceMacros(millis());
  server.handleClient();
  if (rebootScheduled && static_cast<uint32_t>(millis() - rebootAt) >= 500) ESP.restart();
  delay(1);
}
