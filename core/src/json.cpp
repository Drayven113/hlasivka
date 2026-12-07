#include "hlas/json.h"

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace hlas {

namespace {
// Strict recursive-descent parser. Depth-limited; any error -> false.
class Parser {
 public:
  explicit Parser(const std::string& s) : s_(s) {}
  bool parse(Json& out) {
    ws();
    if (!value(out, 0)) return false;
    ws();
    return pos_ == s_.size();
  }

 private:
  static constexpr int kMaxDepth = 32;
  const std::string& s_;
  size_t pos_ = 0;

  void ws() { while (pos_ < s_.size() && (s_[pos_] == ' ' || s_[pos_] == '\t' || s_[pos_] == '\n' || s_[pos_] == '\r')) ++pos_; }
  bool lit(const char* w) {
    const size_t n = std::strlen(w);
    if (s_.compare(pos_, n, w) != 0) return false;
    pos_ += n; return true;
  }
  bool value(Json& v, int depth) {
    if (depth > kMaxDepth || pos_ >= s_.size()) return false;
    const char c = s_[pos_];
    if (c == '{') return object(v, depth);
    if (c == '[') return array(v, depth);
    if (c == '"') { v.type = Json::Str; return string(v.str); }
    if (c == 't') { v.type = Json::Bool; v.b = true; return lit("true"); }
    if (c == 'f') { v.type = Json::Bool; v.b = false; return lit("false"); }
    if (c == 'n') { v.type = Json::Null; return lit("null"); }
    return number(v);
  }
  bool number(Json& v) {
    const size_t start = pos_;
    if (pos_ < s_.size() && s_[pos_] == '-') ++pos_;
    const size_t digits = pos_;
    while (pos_ < s_.size() && std::strchr("0123456789.eE+-", s_[pos_]) && s_[pos_]) ++pos_;
    if (pos_ == digits || !(s_[digits] >= '0' && s_[digits] <= '9')) return false;
    if (s_[digits] == '0' && pos_ - digits > 1 && s_[digits + 1] >= '0' && s_[digits + 1] <= '9') return false;  // leading zero
    double d = 0.0;
    const auto r = std::from_chars(s_.data() + start, s_.data() + pos_, d);
    if (r.ec != std::errc() || r.ptr != s_.data() + pos_ || !std::isfinite(d)) return false;
    v.type = Json::Num; v.num = d;
    return true;
  }
  static void utf8(std::string& o, unsigned cp) {
    if (cp < 0x80) o += static_cast<char>(cp);
    else if (cp < 0x800) { o += static_cast<char>(0xC0 | (cp >> 6)); o += static_cast<char>(0x80 | (cp & 0x3F)); }
    else if (cp < 0x10000) { o += static_cast<char>(0xE0 | (cp >> 12)); o += static_cast<char>(0x80 | ((cp >> 6) & 0x3F)); o += static_cast<char>(0x80 | (cp & 0x3F)); }
    else { o += static_cast<char>(0xF0 | (cp >> 18)); o += static_cast<char>(0x80 | ((cp >> 12) & 0x3F)); o += static_cast<char>(0x80 | ((cp >> 6) & 0x3F)); o += static_cast<char>(0x80 | (cp & 0x3F)); }
  }
  bool hex4(unsigned& cp) {
    if (pos_ + 4 > s_.size()) return false;
    cp = 0;
    for (int i = 0; i < 4; ++i) {
      const char h = s_[pos_++];
      cp <<= 4;
      if (h >= '0' && h <= '9') cp |= static_cast<unsigned>(h - '0');
      else if (h >= 'a' && h <= 'f') cp |= static_cast<unsigned>(h - 'a' + 10);
      else if (h >= 'A' && h <= 'F') cp |= static_cast<unsigned>(h - 'A' + 10);
      else return false;
    }
    return true;
  }
  bool string(std::string& out) {
    ++pos_;  // opening quote
    out.clear();
    while (pos_ < s_.size()) {
      const unsigned char c = static_cast<unsigned char>(s_[pos_++]);
      if (c == '"') return true;
      if (c < 0x20) return false;
      if (c != '\\') { out += static_cast<char>(c); continue; }
      if (pos_ >= s_.size()) return false;
      switch (s_[pos_++]) {
        case '"': out += '"'; break;
        case '\\': out += '\\'; break;
        case '/': out += '/'; break;
        case 'b': out += '\b'; break;
        case 'f': out += '\f'; break;
        case 'n': out += '\n'; break;
        case 'r': out += '\r'; break;
        case 't': out += '\t'; break;
        case 'u': {
          unsigned cp;
          if (!hex4(cp)) return false;
          if (cp >= 0xD800 && cp < 0xDC00) {  // high surrogate needs a low one
            unsigned lo;
            if (!lit("\\u") || !hex4(lo) || lo < 0xDC00 || lo > 0xDFFF) return false;
            cp = 0x10000 + ((cp - 0xD800) << 10) + (lo - 0xDC00);
          } else if (cp >= 0xDC00 && cp <= 0xDFFF) return false;
          utf8(out, cp);
          break;
        }
        default: return false;
      }
    }
    return false;  // unterminated
  }
  bool array(Json& v, int depth) {
    v.type = Json::Arr; ++pos_; ws();
    if (pos_ < s_.size() && s_[pos_] == ']') { ++pos_; return true; }
    for (;;) {
      v.arr.emplace_back();
      ws();
      if (!value(v.arr.back(), depth + 1)) return false;
      ws();
      if (pos_ >= s_.size()) return false;
      if (s_[pos_] == ',') { ++pos_; continue; }
      if (s_[pos_] == ']') { ++pos_; return true; }
      return false;
    }
  }
  bool object(Json& v, int depth) {
    v.type = Json::Obj; ++pos_; ws();
    if (pos_ < s_.size() && s_[pos_] == '}') { ++pos_; return true; }
    for (;;) {
      ws();
      if (pos_ >= s_.size() || s_[pos_] != '"') return false;
      std::string key;
      if (!string(key)) return false;
      ws();
      if (pos_ >= s_.size() || s_[pos_++] != ':') return false;
      ws();
      v.obj.emplace_back(std::move(key), Json{});
      if (!value(v.obj.back().second, depth + 1)) return false;
      ws();
      if (pos_ >= s_.size()) return false;
      if (s_[pos_] == ',') { ++pos_; continue; }
      if (s_[pos_] == '}') { ++pos_; return true; }
      return false;
    }
  }
};

void writeString(std::string& o, const std::string& s) {
  o += '"';
  for (const unsigned char c : s) {
    switch (c) {
      case '"': o += "\\\""; break;
      case '\\': o += "\\\\"; break;
      case '\n': o += "\\n"; break;
      case '\r': o += "\\r"; break;
      case '\t': o += "\\t"; break;
      default:
        if (c < 0x20) { char b[8]; std::snprintf(b, sizeof b, "\\u%04x", c); o += b; }
        else o += static_cast<char>(c);
    }
  }
  o += '"';
}

}  // namespace

void writeJson(std::string& o, const Json& j, int indent) {
  const std::string pad(static_cast<size_t>(indent) * 2, ' '), pad2(static_cast<size_t>(indent + 1) * 2, ' ');
  switch (j.type) {
    case Json::Null: o += "null"; break;
    case Json::Bool: o += j.b ? "true" : "false"; break;
    case Json::Num: {
      char b[40];
      const auto r = std::to_chars(b, b + sizeof b, static_cast<float>(j.num));  // all stored numbers are floats/small ints: shortest round-trip, locale independent
      o.append(b, r.ptr);
      break;
    }
    case Json::Str: writeString(o, j.str); break;
    case Json::Arr:
      o += '[';
      for (size_t i = 0; i < j.arr.size(); ++i) { if (i) o += ", "; writeJson(o, j.arr[i], indent + 1); }
      o += ']';
      break;
    case Json::Obj:
      if (j.obj.empty()) { o += "{}"; break; }
      o += "{\n";
      for (size_t i = 0; i < j.obj.size(); ++i) {
        o += pad2; writeString(o, j.obj[i].first); o += ": "; writeJson(o, j.obj[i].second, indent + 1);
        o += i + 1 < j.obj.size() ? ",\n" : "\n";
      }
      o += pad + "}";
      break;
  }
}

bool parseJson(const std::string& text, Json& out) { return Parser(text).parse(out); }

}  // namespace hlas
