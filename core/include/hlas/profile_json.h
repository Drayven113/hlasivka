// Profile = named ChainParams + metadata, with strict JSON (de)serialisation (no external libs).
#pragma once
#include <string>
#include <vector>

#include "hlas/params.h"

namespace hlas {

struct Profile {
  std::string name;
  ProfileKind kind = ProfileKind::Speaking;
  ChainParams params;
  std::string createdIso;  // e.g. 2026-12-07T10:00:00Z
  std::string micNote;
};

std::string profileToJson(const Profile& p);
// Strict parse. Unknown keys are ignored, missing keys keep their defaults, out-of-range values are clamped.
// Returns false (and leaves `out` untouched) on malformed JSON or a non-object root. Never throws.
bool profileFromJson(const std::string& text, Profile& out);

// Factory profiles: Zpev (Singing), Mluveni (Speaking), Stream. Czech names with diacritics.
std::vector<Profile> builtinProfiles();

}  // namespace hlas
