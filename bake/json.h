// A small JSON reader for scene files. Reports the line of a mistake, and which keys nobody asked for (usually typing errors).
#pragma once
#include "geometry.h"
#include <memory>
#include <stdexcept>

namespace cinema::bake {
struct Json {
  enum Kind { NONE, BOOL, NUMBER, STRING, ARRAY, OBJECT } kind = NONE;
  double number = 0;
  std::string text;
  vector<Json> list;
  vector<std::string> names; // of an object, in the order of the file ...
  vector<Json> values;       // ... and what they hold. Not a vector of pairs: std::pair needs the finished type
  struct Field {
    const std::string &first;
    const Json &second;
  };
  int line = 0;
  mutable bool used = false;

  explicit operator bool() const { return kind != NONE; }
  size_t size() const { return list.size(); }
  const Json &operator[](int i) const { return (*this)[(size_t)i]; }
  const Json &operator[](size_t i) const { return i < list.size() ? list[i] : nothing(); }
  const Json &operator[](const char *key) const {
    for (size_t i = 0; i < names.size(); i++)
      if (names[i] == key) return values[i].used = true, values[i];
    return nothing();
  }
  vector<Field> fields() const {
    vector<Field> r;
    for (size_t i = 0; i < names.size(); i++) r.push_back({names[i], values[i]});
    return r;
  }
  float num(float otherwise) const {
    if (kind == NONE) return otherwise;
    if (kind == BOOL) return number;
    if (kind != NUMBER) fail("a number is needed here");
    return number;
  }
  std::string str(const char *otherwise = "") const {
    if (kind == NONE) return otherwise;
    if (kind != STRING) fail("a text in quotes is needed here");
    return text;
  }
  V vec(V otherwise) const {
    if (kind == NONE) return otherwise;
    if (kind == NUMBER) return V(number, number, number);
    if (kind != ARRAY || list.size() != 3) fail("three numbers [x, y, z] are needed here");
    return V(list[0].num(0), list[1].num(0), list[2].num(0));
  }
  V rgb(V otherwise) const { // display colour 0..1: "#ff8040" or [r, g, b], which may exceed 1
    if (kind != STRING) return vec(otherwise);
    char *end;
    const unsigned long h = strtoul(text.c_str() + (text[0] == '#'), &end, 16);
    if (*end || text.size() != 7) fail("a colour looks like \"#ff8040\"");
    return V((h >> 16) / 255.f, (h >> 8 & 255) / 255.f, (h & 255) / 255.f);
  }
  V albedo(uint32_t otherwise) const { return kind == NONE ? hexc(otherwise) : lin(rgb(V())); }
  [[noreturn]] void fail(const std::string &why) const { throw std::runtime_error("line " + std::to_string(line) + ": " + why); }
  void unused(const std::string &path, const std::function<void(std::string)> &say) const {
    for (auto &f : fields()) {
      const std::string p = path.empty() ? f.first : path + "." + f.first;
      if (!f.second.used && f.first[0] != '_') say("line " + std::to_string(f.second.line) + ": \"" + p + "\" is not known and does nothing");
      else f.second.unused(p, say);
    }
    for (size_t i = 0; i < list.size(); i++) list[i].unused(path + "[" + std::to_string(i) + "]", say);
  }
  static const Json &nothing() {
    static const Json n;
    return n;
  }
  static Json parse(const char *s) {
    Reader r{s};
    Json j = r.value();
    r.space();
    if (*r.p) r.fail("text after the end");
    return j;
  }

private:
  struct Reader {
    const char *p;
    int line = 1, depth = 0;
    [[noreturn]] void fail(const std::string &why) { throw std::runtime_error("line " + std::to_string(line) + ": " + why); }
    void space() {
      for (;; p++) {
        if (*p == '\n') line++;
        else if (*p == '/' && p[1] == '/') { // comments are welcome
          while (p[1] && p[1] != '\n') p++;
        } else if (*p != ' ' && *p != '\t' && *p != '\r') return;
      }
    }
    std::string string() {
      std::string s;
      for (p++; *p != '"'; p++) {
        if (!*p || *p == '\n') fail("a text is not closed");
        if (*p != '\\') {
          s += *p;
          continue;
        }
        p++;
        if (*p == 'u') {
          unsigned c = 0;
          for (int i = 0; i < 4; i++) {
            if (!isxdigit((unsigned char)p[1])) fail("bad \\u");
            p++, c = c * 16 + (*p <= '9' ? *p - '0' : (*p | 32) - 'a' + 10);
          }
          if (c < 0x80) s += c;
          else if (c < 0x800) s += 0xc0 | c >> 6, s += 0x80 | (c & 63);
          else s += 0xe0 | c >> 12, s += 0x80 | (c >> 6 & 63), s += 0x80 | (c & 63);
        } else if (*p) s += *p == 'n' ? '\n' : *p == 't' ? '\t' : *p;
        else fail("a text is not closed");
      }
      p++;
      return s;
    }
    Json value() {
      space();
      if (++depth > 40) fail("too deeply nested");
      Json j;
      j.line = line;
      const char open = *p;
      if (open == '{' || open == '[') {
        j.kind = open == '{' ? OBJECT : ARRAY;
        const char close = open == '{' ? '}' : ']';
        for (p++, space(); *p != close; space()) {
          if (open == '{') {
            if (*p != '"') fail("a name in quotes is needed here");
            std::string k = string();
            space();
            if (*p++ != ':') fail("\":\" is missing after \"" + k + "\"");
            j.names.push_back(k), j.values.push_back(value());
          } else j.list.push_back(value());
          space();
          if (*p == ',') p++;
          else if (*p != close) fail(std::string("\",\" or \"") + close + "\" is missing");
        }
        p++;
      } else if (open == '"') j.kind = STRING, j.text = string();
      else if (!strncmp(p, "true", 4)) j.kind = BOOL, j.number = 1, p += 4;
      else if (!strncmp(p, "false", 5)) j.kind = BOOL, p += 5;
      else if (!strncmp(p, "null", 4)) p += 4;
      else {
        char *end;
        j.kind = NUMBER, j.number = strtod(p, &end);
        if (end == p || !std::isfinite(j.number)) fail("a value is missing");
        p = end;
      }
      depth--;
      return j;
    }
  };
};
} // namespace cinema::bake
