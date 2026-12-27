#pragma once
#include "Arbitration.h"

namespace datv {
// W6CX station profile with the ATEM Multi View output returned to SDI 7.
// This is an ATEM crosspoint. IN8 controls the shared Auto and Manual mode.
constexpr uint16_t kStationReturn = 7;
// Revision N keeps SDI 7 for Multi View. Only this profile permits PC1 (HDMI 1)
// on a contact. Preserve the legacy receiver-only map for the other modes.
inline bool validDeskMap(const ArbitrationConfig& cfg) {
  if (cfg.policy!=MultiPolicy::W6cx || cfg.fallbackSource || cfg.conflictSource) return false;
  for (unsigned i=0;i<6;++i) {
    const auto& input=cfg.inputs[i];
    const auto expected=i+1;
    if (!input.enabled || input.source!=expected) return false;
  }
  return true;
}
inline bool validStationMap(const ArbitrationConfig& cfg) {
  if (cfg.policy != MultiPolicy::W6cx || cfg.fallbackSource == kStationReturn ||
      cfg.conflictSource == kStationReturn) return false;
  for (std::size_t i = 0; i < cfg.inputs.size(); ++i) {
    const auto& input = cfg.inputs[i];
    if (input.enabled && (i >= 4 || input.source != i + 3)) return false;
  }
  return true;
}
}  // namespace datv
