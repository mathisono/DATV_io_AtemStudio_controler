#include <Arduino.h>
#include <ArduinoJson.h>
#include <ETH.h>
#if defined(DATV_BOARD_S3_W5500)
#include <SPI.h>
#include "S3Role.h"
#include "StationOutput.h"
#include "S3Remote.h"
#include "UsbContacts.h"
#endif
#include <ESPmDNS.h>
#include <WebServer.h>
#include <WiFi.h>
#include <esp_timer.h>
#include <esp_mac.h>
#include <AtemClient.h>
#include "Arbitration.h"
#include "ProgramCoordinator.h"
#include "BoardProfile.h"
#include "Settings.h"
#include "web_assets.h"

namespace {
#if defined(DATV_BOARD_S3_W5500)
StationOutput out1;
bool txSession = false;
bool usbInputsOnly = true;
datv::UsbContacts usbContacts;
constexpr bool wiredOnly = true;
#else
constexpr bool wiredOnly = false;
#endif

Settings settings;
datv::Arbitration controller(datv::ArbitrationConfig{});
datv::ProgramCoordinator programCoordinator;
#if defined(DATV_BOARD_S3_W5500)
S3Switcher atemClient;
#else
AtemClient atemClient;
#endif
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
  releaseTx();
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

void beginAtem() {
  programCoordinator.sessionLost();
  lastConnected = false;
#if defined(DATV_BOARD_S3_W5500)
  if (settings.directRemote) {
    atemClient.beginRemote();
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
    } else if (settings.directRemote) {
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
  controller.sample(raw, now);
  for (size_t i = 0; i < raw.size(); ++i) {
    bool locked = controller.inputs()[i].locked;
    if (locked != previousLocks[i]) {
      previousLocks[i] = locked;
      logEvent(settings.labels[i] + (locked ? ": GPI qualified" : ": GPI not qualified"));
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
  feedback.inFlight = atemClient.pendingCommands();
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
  const auto observation = programCoordinator.observe(programFeedback(), controller.automatic(),
                                                      settings.respectExternalControl);
  if (observation.changed) logEvent(String("ATEM confirms Program ") + observation.program);
  if (observation.external) pauseAutomatic("External Program change; automation paused");
  (void)now;
}

void runAutomatic(uint32_t now) {
  if (!controller.automatic()) return;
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
  if (action != "arm" || !doc["activeHigh"].is<bool>() || !doc["verified"].is<bool>() ||
      !doc["verified"].as<bool>()) {
    jsonError(400, "Select the verified OUT1 active level and confirm the independent cutoff");
    return;
  }
  if (settings.directRemote && (!doc["keyIdVerified"].is<bool>() || !doc["keyIdVerified"].as<bool>())) {
    jsonError(400, "Confirm the preloaded DSK 1 station ID before arming direct RS-422.");
    return;
  }
  if (const char* blocker = armBlocker(out1.status())) {
    jsonError(409, blocker);
    return;
  }
  if (!out1.arm(doc["activeHigh"].as<bool>())) {
    jsonError(409, "OUT1 state changed. Verify release before arming.");
    return;
  }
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
      (!settings.directRemote && (!s.version || !s.idClipLoaded || !s.idClipValid)) ||
      !s.dsk[0].valid || !s.dsk[0].tieValid || s.dsk[0].tied) {
    out1.stop(true);
    pauseAutomatic("W6CX transmitter interlock lost; release OUT1");
  }
}
#endif

void sendStatus() {
  if (!authenticate()) return;
  DynamicJsonDocument doc(24576);
  doc["csrfToken"] = csrfToken;
  doc["uptimeMs"] = static_cast<uint64_t>(esp_timer_get_time() / 1000);
  doc["mode"] = controller.automatic() ? "auto" : "manual";
  doc["board"] = board::name;
  if (wiredOnly) doc["capabilities"]["wiredOnly"] = true;
#if defined(DATV_BOARD_S3_W5500)
  doc["capabilities"]["s3Remote"] = true;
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
  if (settings.directRemote) switcher["maxSource"] = 8;
  auto keys = switcher.createNestedArray("dsk");
  for (const auto& key : state.dsk) {
    if (!atemClient.connected() || !key.valid) { keys.add(nullptr); continue; }
    auto status = keys.createNestedObject();
    status["onAir"] = key.onAir;
    status["inTransition"] = key.transitioning;
    if (key.tieValid) status["tied"] = key.tied;
  }
  if (!settings.directRemote && atemClient.connected()) {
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
  if (desired == datv::kNoSource) automatic["desiredSource"] = nullptr;
  else automatic["desiredSource"] = desired;
  automatic["id"] = programCoordinator.idStatus();
  automatic["idle"] = programCoordinator.idleStatus();
  automatic["idleRemainingMs"] = programCoordinator.idleRemaining(millis());
  automatic["reason"] = selection.reason;
  automatic["eligibleCount"] = selection.eligibleCount;
  automatic["remainingMs"] = selection.remainingMs;
  auto inputs = doc.createNestedArray("inputs");
  for (size_t i = 0; i < datv::kInputCount; ++i) {
    auto input = inputs.createNestedObject();
    const auto& rule = settings.arbitration.inputs[i];
    const auto& sampled = controller.inputs()[i];
    input["index"] = i;
    input["gpio"] = board::alarmPins[i];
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
  for (size_t n = 0; n < eventCount; ++n) {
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

void setMode() {
  DynamicJsonDocument doc(512);
  if (!writeRequest(doc)) return;
  const String mode = doc["mode"].as<String>();
  if (mode != "auto" && mode != "manual") { jsonError(400, "Mode must be auto or manual"); return; }
  if (mode == "auto") {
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

void manualAction() {
  DynamicJsonDocument doc(512);
  if (!writeRequest(doc)) return;
  String action = doc["action"].as<String>();
  if (settings.directRemote && action != "program" && action != "preview" &&
      action != "dsk1_on" && action != "dsk1_off" && action != "dsk1_auto") {
    jsonError(409, "Direct GVG100 supports Program, Preview and DSK 1 only"); return;
  }
  if (action == "production") {
    const auto control = doc["control"].as<JsonString>();
    if (!control.c_str() || control.size() > 32 || strlen(control.c_str()) != control.size() ||
        !doc["target"].is<uint16_t>() || !doc["value"].is<int32_t>()) {
      jsonError(400, "Expected control name, integer target and value"); return;
    }
    const auto result = atemClient.adjust(control.c_str(), doc["target"], doc["value"]);
    if (result == atem::Result::Invalid) {
      jsonError(400, "Invalid production control, target or value"); return;
    }
    if (result != atem::Result::Accepted) {
      jsonError(409, "Not sent: check ATEM feedback, pending commands and slot availability"); return;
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
  Settings next = settings;
  String error;
  if (!settingsFromJson(doc.as<JsonObjectConst>(), next, error)) { jsonError(400, error); return; }
  if (wiredOnly && (!next.wifiSsid.isEmpty() || !next.wifiPassword.isEmpty())) {
    jsonError(400, "This board uses wired Ethernet only");
    return;
  }
  const bool networkChanged = next.hostname != settings.hostname || next.wifiSsid != settings.wifiSsid || next.wifiPassword != settings.wifiPassword;
  const bool passwordChanged = next.adminPassword != settings.adminPassword;
  const bool addressChanged = next.directRemote != settings.directRemote ||
                              (!next.directRemote && next.atemIp != settings.atemIp);
  if (!saveSettings(next)) { ++applicationErrors; jsonError(500, "Settings could not be saved"); return; }
  pauseAutomatic("Settings saved; automation paused for verification");
  settings = next;
  controller.configure(settings.arbitration, millis());
  previousLocks = {};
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

void configureWeb() {
  const char* headers[] = {"X-CSRF-Token", "Content-Type"};
  server.collectHeaders(headers, 2);
  server.on("/", HTTP_GET, [] { serveAsset("text/html; charset=utf-8", INDEX_HTML_GZ, INDEX_HTML_GZ_LEN); });
  server.on("/app.css", HTTP_GET, [] { serveAsset("text/css; charset=utf-8", APP_CSS_GZ, APP_CSS_GZ_LEN); });
  server.on("/production.js", HTTP_GET, [] { serveAsset("application/javascript", PRODUCTION_JS_GZ, PRODUCTION_JS_GZ_LEN); });
  server.on("/app.js", HTTP_GET, [] { serveAsset("application/javascript", APP_JS_GZ, APP_JS_GZ_LEN); });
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
    jsonOk("Restart scheduled; automation will boot paused");
  });
  server.onNotFound([] { if (authenticate()) jsonError(404, "Not found"); });
  server.begin();
}
}  // namespace

void setup() {
  Serial.begin(115200);
#if defined(DATV_BOARD_S3_W5500)
  out1.begin();
  pinMode(board::modeGuard, INPUT_PULLUP);
  pinMode(board::standaloneSelect, INPUT_PULLUP);
  usbInputsOnly = !datv::selectStandalone(board::modeGuard, board::standaloneSelect,
      [](uint8_t pin) { return digitalRead(pin) == HIGH; }, [](unsigned ms) { delay(ms); });
  // USB mode has no arming path. If boot release failed, keep retrying it.
  if (!usbInputsOnly || !out1.status().released) out1.supervise();
  if (usbInputsOnly) {
    configureInputPins();
    return;  // No network, settings, dashboard, credentials or ATEM in USB mode.
  }
#endif
  // Start RF before esp_random() generates credentials and the control token.
  // AP mode is enabled only by softAP() after its password has been supplied.
  WiFi.mode(WIFI_STA);
  settings = defaultSettings();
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
  logEvent("Ready. Automatic switching is paused until explicitly resumed.");
}

void loop() {
  const uint32_t now = millis();
#if defined(DATV_BOARD_S3_W5500)
  if (usbInputsOnly) {
    uint8_t raw = 0;
    for (size_t i = 0; i < board::alarmPins.size(); ++i) {
      if (digitalRead(board::alarmPins[i]) == HIGH) raw |= 1u << i;
    }
    usbContacts.sample(raw, now);
    usbContacts.serve(Serial);
    delay(1);
    return;
  }
  // USB CDC may enumerate long after a headless boot. A local operator can
  // retrieve commissioning details without blocking for a host at startup.
  if (Serial.available() && Serial.read() == '?') {
    Serial.printf("%s\nEthernet: %s\nWeb username: admin\nDevice password: %s\n",
                  board::name, ETH.localIP().toString().c_str(), settings.adminPassword.c_str());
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
  runAutomatic(sampleAt);
#if defined(DATV_BOARD_S3_W5500)
  if (txSession) {
    checkTxSession(millis());
    if (txSession) out1.renew(sampleAt, programCoordinator.requestPtt(), programCoordinator.idleRemaining(sampleAt));
  }
#endif
  server.handleClient();
  if (rebootScheduled && static_cast<uint32_t>(millis() - rebootAt) >= 500) ESP.restart();
  delay(1);
}
