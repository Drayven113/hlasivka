// Minimal strict JSON tree + parser + writer (no external libs). Numbers are written as shortest round-trip floats.
#pragma once
#include <string>
#include <utility>
#include <vector>

namespace hlas {


struct Json {
  enum Type { Null, Bool, Num, Str, Arr, Obj } type = Null;
  bool b = false;
  double num = 0.0;
  std::string str;
  std::vector<Json> arr;
  std::vector<std::pair<std::string, Json>> obj;

  Json* find(const char* key) {
    for (auto& kv : obj) if (kv.first == key) return &kv.second;
    return nullptr;
  }
  Json& set(const char* key, Type t) { obj.emplace_back(key, Json{}); obj.back().second.type = t; return obj.back().second; }
};

// Strict parse (depth-limited). Returns false on any error. Never throws.
bool parseJson(const std::string& text, Json& out);
// Pretty-prints objects (2-space indent), arrays inline.
void writeJson(std::string& out, const Json& j, int indent = 0);

}  // namespace hlas
