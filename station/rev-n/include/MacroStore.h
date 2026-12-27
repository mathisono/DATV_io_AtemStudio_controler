#pragma once
#include <ArduinoJson.h>
#include <Preferences.h>
#include <MacroBank.h>
#include <cstring>

namespace datv {
inline bool readPad(JsonObjectConst in, atem::Pad& out) {
  if (in.size()!=7 || !in["name"].is<const char*>()) return false;
  const auto name=in["name"].as<JsonString>();
  if (!name.c_str() || name.size()>32 || strlen(name.c_str())!=name.size()) return false;
  bool visible=false;
  for (size_t i=0;i<name.size();++i) {
    const auto ch=uint8_t(name.c_str()[i]);
    if (ch<32 || ch==127) return false;
    visible |= ch>32;
  }
  if (name.size() && !visible) return false;
  for (auto id: {"show","hide","pulse","seconds","slot","trigger"})
    if (!in[id].is<uint8_t>()) return false;
  atem::Pad p;
  memcpy(p.name,name.c_str(),name.size());
  p.show=in["show"]; p.hide=in["hide"]; p.pulse=in["pulse"];
  p.seconds=in["seconds"]; p.slot=in["slot"]; p.trigger=in["trigger"];
  if (!p.valid()) return false;
  out=p;
  return true;
}

inline void writeBank(JsonObject doc, const atem::Bank& bank) {
  doc["revision"]=bank.revision;
  auto pads=doc.createNestedArray("pads");
  for (const auto& p: bank.pads) {
    auto item=pads.createNestedObject();
    item["name"]=static_cast<const char*>(p.name);
    item["show"]=p.show; item["hide"]=p.hide; item["pulse"]=p.pulse;
    item["seconds"]=p.seconds; item["slot"]=p.slot; item["trigger"]=p.trigger;
  }
}
inline bool saveBank(const atem::Bank& bank) {
  if (!bank.valid()) return false;
  DynamicJsonDocument json(4096);
  writeBank(json.to<JsonObject>(),bank);
  String body;
  if (json.overflowed() || !serializeJson(json,body) || body.length()!=measureJson(json)) return false;
  Preferences prefs;
  if (!prefs.begin("w6cxMacros",false)) return false;
  const auto written=prefs.putString("bank",body);
  prefs.end();
  return written>0 && size_t(written)==body.length();
}
inline bool loadBank(atem::Bank& bank) {
  Preferences prefs;
  if (!prefs.begin("w6cxMacros",true)) return false;
  const String stored=prefs.getString("bank","");
  prefs.end();
  DynamicJsonDocument doc(4096);
  if (deserializeJson(doc,stored) || !doc["revision"].is<uint32_t>() ||
      !doc["pads"].is<JsonArrayConst>() || doc["pads"].size()!=8) return false;
  atem::Bank next;
  next.revision=doc["revision"];
  for (unsigned i=0;i<8;++i)
    if (!readPad(doc["pads"][i].as<JsonObjectConst>(),next.pads[i])) return false;
  if (!next.valid()) return false;
  bank=next;
  return true;
}
}  // namespace datv
