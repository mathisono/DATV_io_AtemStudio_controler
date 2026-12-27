#include "Settings.h"
#include "BoardProfile.h"
#include "W6cxLayout.h"
#include <Preferences.h>
#include <cstring>

namespace {
constexpr uint8_t kSettingsVersion = 2;

String randomPassword() {
  const char alphabet[] = "ABCDEFGHJKLMNPQRSTUVWXYZabcdefghijkmnopqrstuvwxyz23456789";
  String value;
  value.reserve(20);
  for (int i = 0; i < 20; ++i) value += alphabet[esp_random() % (sizeof(alphabet) - 1)];
  return value;
}
bool integerIn(JsonVariantConst value, uint32_t low, uint32_t high) {
  return value.is<uint32_t>() && value.as<uint32_t>() >= low && value.as<uint32_t>() <= high;
}
// The previous switcher's six external feeds move together from 1–6 to 2–7.
bool upgradeSource(JsonVariant value) {
  if (!integerIn(value, 0, 6)) return false;
  const uint16_t source = value.as<uint16_t>();
  if (source != 0) value.set(source + 1);  // Black stays Black.
  return true;
}
bool textIn(JsonVariantConst value, size_t low, size_t high) {
  if (!value.is<const char*>()) return false;
  const char* p = value.as<const char*>();
  const size_t len = strlen(p);
  if (len < low || len > high) return false;
  for (size_t i = 0; i < len; ++i) if (static_cast<unsigned char>(p[i]) < 32) return false;
  return true;
}
}  // namespace

Settings defaultSettings() {
  Settings out;
  out.adminPassword = randomPassword();
  out.arbitration.policy = datv::MultiPolicy::W6cx;
  for (size_t i = 0; i < datv::kInputCount; ++i) {
    out.labels[i] = String("Receiver ") + (i + 1);
    out.arbitration.inputs[i].source = i + datv::kFirstReceiverSource;
    out.arbitration.inputs[i].priority = i + 1;
    out.arbitration.inputs[i].activeHigh = board::activeHigh;
  }
  return out;
}

const char* policyName(datv::MultiPolicy policy) {
  switch (policy) {
    case datv::MultiPolicy::Priority: return "priority";
    case datv::MultiPolicy::Conflict: return "conflict";
    case datv::MultiPolicy::W6cx: return "w6cx";
    default: return "round_robin";
  }
}

void settingsToJson(const Settings& settings, JsonObject out, bool withSecrets) {
  out["atemIp"] = settings.atemIp;
#if defined(DATV_BOARD_S3_W5500)
  out["receiverDesk"] = settings.receiverDesk;
  if (settings.receiverDesk) {
    out["deskRevision"]="M";
  }
  out["port7"] = settings.port7;
  out["atemTransport"] = settings.hybrid ? "hybrid" : settings.directRemote ? "rs422" : "ethernet";
#endif
  out["hostname"] = settings.hostname;
  out["wifiSsid"] = settings.wifiSsid;
  out["wifiPasswordSet"] = !settings.wifiPassword.isEmpty();
  if (withSecrets) {
    out["version"] = kSettingsVersion;
    out["wifiPassword"] = settings.wifiPassword;
    out["adminPassword"] = settings.adminPassword;
  }
  const auto& a = settings.arbitration;
  out["acquireMs"] = a.acquireMs;
  out["releaseMs"] = a.releaseMs;
  out["switchIntervalSec"] = a.switchIntervalMs / 1000;
  out["multiPolicy"] = policyName(a.policy);
  out["conflictSource"] = a.conflictSource;
  out["fallbackSource"] = a.fallbackSource;
  out["respectExternalControl"] = settings.respectExternalControl;
  auto inputs = out.createNestedArray("inputs");
  for (size_t i = 0; i < datv::kInputCount; ++i) {
    auto input = inputs.createNestedObject();
    input["label"] = settings.labels[i];
    input["enabled"] = a.inputs[i].enabled;
    input["source"] = a.inputs[i].source;
    input["activeHigh"] = a.inputs[i].activeHigh;
    input["priority"] = a.inputs[i].priority;
  }
}

bool settingsFromJson(JsonObjectConst in, Settings& next, String& error, bool loading) {
  if (in.isNull()) { error = "Expected a JSON object"; return false; }
  if (!textIn(in["atemIp"], 0, 15)) { error = "ATEM IP must be a numeric IPv4 address or empty"; return false; }
  const String ipText = in["atemIp"].as<String>();
  IPAddress ip;
  if (!ipText.isEmpty() && (!ip.fromString(ipText) || ip[0] == 0 || ip[0] == 127 || ip[0] >= 224 || ip == IPAddress(255,255,255,255))) {
    error = "ATEM IP must be a unicast IPv4 address"; return false;
  }
  if (!textIn(in["hostname"], 1, 31)) { error = "Hostname must contain 1–31 letters, digits or hyphens"; return false; }
  String host = in["hostname"].as<String>();
  for (size_t i = 0; i < host.length(); ++i) {
    char c = host[i];
    if (!((c >= 'a' && c <= 'z') || (c >= 'A' && c <= 'Z') || (c >= '0' && c <= '9') || (c == '-' && i > 0 && i + 1 < host.length()))) {
      error = "Invalid hostname"; return false;
    }
  }
  if (!textIn(in["wifiSsid"], 0, 32)) { error = "Wi-Fi SSID must be at most 32 bytes"; return false; }
  for (const char* key : {"wifiPassword", "adminPassword"}) {
    if (!in[key].isNull() && !textIn(in[key], 0, 63)) { error = String(key) + " must be a string of at most 63 bytes"; return false; }
  }
  String wifi = in["wifiPassword"].isNull() ? String() : in["wifiPassword"].as<String>();
  String admin = in["adminPassword"].isNull() ? String() : in["adminPassword"].as<String>();
  if (!in["clearWifiPassword"].isNull() && !in["clearWifiPassword"].is<bool>()) {
    error = "clearWifiPassword must be boolean"; return false;
  }
  const bool clearWifi = in["clearWifiPassword"] | false;
  if (clearWifi && !wifi.isEmpty()) { error = "Choose either a new Wi-Fi password or clear the saved password"; return false; }
  if (!wifi.isEmpty() && wifi.length() < 8) { error = "Wi-Fi password must contain 8–63 characters"; return false; }
  if ((!admin.isEmpty() || loading) && admin.length() < 12) { error = "Admin password must contain 12–63 characters"; return false; }
  if (!integerIn(in["acquireMs"], 0, 60000) || !integerIn(in["releaseMs"], 0, 60000)) {
    error = "Qualification times must be integers from 0 to 60000 ms"; return false;
  }
  if (!integerIn(in["switchIntervalSec"], 1, 86400)) { error = "Switch interval must be 1–86400 seconds"; return false; }
  if (!integerIn(in["fallbackSource"], 0, datv::kAtemInputCount) ||
      !integerIn(in["conflictSource"], 0, datv::kAtemInputCount)) {
    error = "Fallback and conflict outputs must be Black (0) or input 1–10"; return false;
  }
  if (!in["respectExternalControl"].is<bool>()) { error = "respectExternalControl must be boolean"; return false; }
  String policy = in["multiPolicy"].as<String>();
  if (policy != "round_robin" && policy != "priority" && policy != "conflict" && policy != "w6cx") {
    error = "Unknown multiple-lock policy"; return false;
  }
#if defined(DATV_BOARD_S3_W5500)
  // Partial saves from older clients must not silently turn the guard off.
  if (in.containsKey("port7")) {
    if (!in["port7"].is<bool>()) { error = "port7 must be boolean"; return false; }
    next.port7 = in["port7"].as<bool>();
  } else if (loading) next.port7 = false;
#endif
  if (in.containsKey("receiverDesk") && !in["receiverDesk"].is<bool>()) {
    error = "receiverDesk must be boolean"; return false;
  }
  next.receiverDesk = in["receiverDesk"] | false;
  if (next.receiverDesk && !(in["deskRevision"]=="M")) {
    // L used four contacts. Retain those settings and credentials at upgrade,
    // but do not turn spare inputs into triggers until an explicit profile save.
    if (loading && !in.containsKey("deskRevision")) next.receiverDesk=false;
    else { error="Use the Rev M receiver desk to apply the six-input profile"; return false; }
  }
#if !defined(DATV_BOARD_S3_W5500)
  if (next.receiverDesk) { error="Receiver desk requires the Waveshare"; return false; }
#endif
  JsonArrayConst inputs = in["inputs"].as<JsonArrayConst>();
  if (inputs.size() != datv::kInputCount) { error = "Exactly six input configurations are required"; return false; }
  std::array<bool, datv::kAtemInputCount + 1> used{};
  for (size_t i = 0; i < datv::kInputCount; ++i) {
    auto input = inputs[i].as<JsonObjectConst>();
    if (!integerIn(input["source"], next.receiverDesk ? 1 : datv::kFirstReceiverSource, datv::kAtemInputCount)) {
      error = "Receiver sources must be SDI 2–10"; return false;
    }
    if (!textIn(input["label"], 1, 32) || !integerIn(input["priority"], 1, datv::kInputCount) ||
        !input["enabled"].is<bool>() || !input["activeHigh"].is<bool>()) {
      error = String("Invalid configuration for alarm ") + (i + 1); return false;
    }
    auto& rule = next.arbitration.inputs[i];
    rule.enabled = input["enabled"].as<bool>();
    rule.source = input["source"].as<uint16_t>();
    rule.priority = input["priority"].as<uint8_t>();
    rule.activeHigh = input["activeHigh"].as<bool>();
    if (!next.port7 && policy == "w6cx" && rule.enabled && rule.source == datv::kMultiviewSource) {
      error = "W6CX reserves SDI 10 for the multiview return"; return false;
    }
    if (rule.enabled && used[rule.source]) { error = "Enabled alarms must map to distinct ATEM inputs"; return false; }
    if (rule.enabled) used[rule.source] = true;
    next.labels[i] = input["label"].as<String>();
  }
  if (in.containsKey("atemTransport")) {
    next.hybrid = false;
    if (in["atemTransport"] == "ethernet") next.directRemote = false;
#if defined(DATV_BOARD_S3_W5500)
    else if (in["atemTransport"] == "rs422") next.directRemote = true;
    else if (in["atemTransport"] == "hybrid") next.directRemote = next.hybrid = true;
#endif
    else { error = "Unsupported ATEM control transport"; return false; }
  }
  if (next.hybrid && ipText.isEmpty()) {
    error = "Hybrid control requires the ATEM IPv4 address"; return false;
  }
  if (next.directRemote) {
    if (in["fallbackSource"].as<uint16_t>() > 8 ||
        (policy == "conflict" && in["conflictSource"].as<uint16_t>() > 8)) {
      error = "Use Black or inputs 1-8 for GVG100 routing"; return false;
    }
    for (const auto& input : next.arbitration.inputs) {
      if (input.enabled && input.source > 8) {
        error = "GVG100 receivers require inputs 2-8"; return false;
      }
    }
  }
  next.atemIp = ipText;
  next.hostname = host;
  next.wifiSsid = in["wifiSsid"].as<String>();
  if (loading || clearWifi || !wifi.isEmpty()) next.wifiPassword = wifi;
  if (!admin.isEmpty()) next.adminPassword = admin;
  next.arbitration.acquireMs = in["acquireMs"].as<uint32_t>();
  next.arbitration.releaseMs = in["releaseMs"].as<uint32_t>();
  next.arbitration.switchIntervalMs = in["switchIntervalSec"].as<uint32_t>() * 1000;
  next.arbitration.fallbackSource = in["fallbackSource"].as<uint16_t>();
  next.arbitration.conflictSource = in["conflictSource"].as<uint16_t>();
  next.arbitration.policy = policy == "w6cx" ? datv::MultiPolicy::W6cx :
                            policy == "priority" ? datv::MultiPolicy::Priority :
                            policy == "conflict" ? datv::MultiPolicy::Conflict : datv::MultiPolicy::RoundRobin;
  if (!next.receiverDesk && next.port7 && !datv::validStationMap(next.arbitration)) {
    error = "Use first lock, IN1–4 on SDI 3–6 and IN5–6 disabled. Reserve SDI 7 for Multi View.";
    return false;
  }
  if (next.receiverDesk) {
    if (!next.port7 || next.directRemote || next.hybrid || ipText.isEmpty() ||
        next.arbitration.acquireMs != 50 || next.arbitration.releaseMs != 50 ||
        !in["respectExternalControl"].as<bool>()) {
      error = "Receiver desk requires the Ethernet station profile and 50 ms contact filters"; return false;
    }
    if (!datv::validDeskMap(next.arbitration)) {
      error="Use IN1–6 in order PC1, PC2, RX1, RX2, RX3, RX4"; return false;
    }
  }
  next.respectExternalControl = in["respectExternalControl"].as<bool>();
  return true;
}

bool saveSettings(const Settings& settings) {
  DynamicJsonDocument doc(8192);
  settingsToJson(settings, doc.to<JsonObject>(), true);
  if (doc.overflowed()) return false;
  String serialized;
  serializeJson(doc, serialized);
  Preferences store;
  if (!store.begin("datv-atem", false)) return false;
  bool ok = store.putString("settings", serialized) > 0;
  store.end();
  return ok;
}

bool loadSettings(Settings& settings) {
  Preferences store;
  if (!store.begin("datv-atem", true)) return false;
  String serialized = store.getString("settings", "");
  store.end();
  if (serialized.isEmpty() || serialized.length() > 8192) return false;
  DynamicJsonDocument doc(8192);
  if (deserializeJson(doc, serialized)) return false;
  if (doc["version"] == 1) {
    if (!upgradeSource(doc["fallbackSource"]) || !upgradeSource(doc["conflictSource"])) return false;
    for (JsonObject input : doc["inputs"].as<JsonArray>()) {
      if (!upgradeSource(input["source"])) return false;
    }
  } else if (doc["version"] != kSettingsVersion) return false;
  Settings next = settings;
  String error;
  if (!settingsFromJson(doc.as<JsonObjectConst>(), next, error, true)) return false;
  settings = next;
  return true;
}
