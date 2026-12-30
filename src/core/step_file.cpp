#include "core/step_file.h"
#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdint>

namespace archstruct::step {
namespace {

void appendUtf8(std::string& out, uint32_t c) {
  if (c < 0x80) out += static_cast<char>(c);
  else if (c < 0x800) out += static_cast<char>(0xC0 | c >> 6), out += static_cast<char>(0x80 | (c & 63));
  else if (c < 0x10000) out += static_cast<char>(0xE0 | c >> 12), out += static_cast<char>(0x80 | (c >> 6 & 63)), out += static_cast<char>(0x80 | (c & 63));
  else out += static_cast<char>(0xF0 | c >> 18), out += static_cast<char>(0x80 | (c >> 12 & 63)), out += static_cast<char>(0x80 | (c >> 6 & 63)), out += static_cast<char>(0x80 | (c & 63));
}

uint32_t hexOf(std::string_view digits) {
  uint32_t v = 0;
  const auto [end, error] = std::from_chars(digits.data(), digits.data() + digits.size(), v, 16);
  if (error != std::errc() || end != digits.data() + digits.size()) throw Error("Bad character code in a text");
  return v;
}

// Undoes STEP's codes for letters outside plain ASCII: \X2\...\X0\ (16 bits each), \X4\...\X0\, \X\hh, \S\c and \\.
std::string decode(std::string_view s) {
  std::string out;
  for (size_t i = 0; i < s.size();) {
    if (s[i] != '\\') { out += s[i++]; continue; }
    const std::string_view rest = s.substr(i);
    if (rest.starts_with("\\\\")) out += '\\', i += 2;
    else if (rest.starts_with("\\X2\\") || rest.starts_with("\\X4\\")) {
      const size_t width = rest[2] == '2' ? 4 : 8, end = s.find("\\X0\\", i);
      if (end == std::string_view::npos) throw Error("Unfinished character code in a text");
      uint32_t high = 0;   // the first half of a surrogate pair
      for (size_t p = i + 4; p + width <= end; p += width) {
        const uint32_t c = hexOf(s.substr(p, width));
        if (width == 4 && c >= 0xD800 && c < 0xDC00) high = c;
        else if (high) appendUtf8(out, 0x10000 + ((high - 0xD800) << 10) + ((c - 0xDC00) & 0x3FF)), high = 0;
        else appendUtf8(out, c);
      }
      i = end + 4;
    } else if (rest.starts_with("\\X\\") && rest.size() >= 5) appendUtf8(out, hexOf(rest.substr(3, 2))), i += 5;
    else if (rest.starts_with("\\S\\") && rest.size() >= 4) appendUtf8(out, static_cast<unsigned char>(rest[3]) + 128u), i += 4;
    else out += s[i++];
  }
  return out;
}

class Parser {
 public:
  explicit Parser(std::string_view s) : s_(s) {}

  File run() {
    File f;
    if (!word("ISO-10303-21")) throw Error("This is not an IFC file.");
    expect(';');
    section("HEADER");
    while (!word("ENDSEC")) f.header.push_back(entity(0)), expect(';');
    expect(';');
    section("DATA");
    while (!word("ENDSEC")) {
      expect('#');
      const int id = static_cast<int>(digits());
      expect('=');
      f.entities[id] = entity(id);
      expect(';');
    }
    return f;
  }

 private:
  [[noreturn]] void fail(const std::string& what) const {
    const auto line = 1 + std::count(s_.begin(), s_.begin() + static_cast<std::ptrdiff_t>(std::min(at_, s_.size())), '\n');
    throw Error("Line " + std::to_string(line) + ": " + what);
  }
  void skipSpace() {
    while (at_ < s_.size()) {
      if (static_cast<unsigned char>(s_[at_]) <= ' ') ++at_;
      else if (s_.substr(at_).starts_with("/*")) {
        const size_t end = s_.find("*/", at_ + 2);
        at_ = end == std::string_view::npos ? s_.size() : end + 2;
      } else break;
    }
  }
  char peek() { skipSpace(); return at_ < s_.size() ? s_[at_] : '\0'; }
  void expect(char c) {
    if (peek() != c) fail(std::string("expected ") + c);
    ++at_;
  }
  bool word(std::string_view w) {
    skipSpace();
    if (!s_.substr(at_).starts_with(w)) return false;
    at_ += w.size();
    return true;
  }
  void section(std::string_view name) {
    if (!word(name)) fail("expected " + std::string(name));
    expect(';');
  }
  long digits() {
    long v = 0;
    const auto [end, error] = std::from_chars(s_.data() + at_, s_.data() + s_.size(), v);
    if (error != std::errc()) fail("expected a number");
    at_ = static_cast<size_t>(end - s_.data());
    return v;
  }
  std::string name() {
    skipSpace();
    const size_t from = at_;
    while (at_ < s_.size() && (std::isalnum(static_cast<unsigned char>(s_[at_])) || s_[at_] == '_')) ++at_;
    if (at_ == from) fail("expected a name");
    std::string n(s_.substr(from, at_ - from));
    std::transform(n.begin(), n.end(), n.begin(), [](unsigned char c) { return static_cast<char>(std::toupper(c)); });
    return n;
  }
  std::vector<Value> values() {
    if (++depth_ > 100) fail("lists nested too deeply");
    std::vector<Value> v;
    expect('(');
    if (peek() != ')')
      do v.push_back(value());
      while (peek() == ',' && ++at_);
    expect(')');
    --depth_;
    return v;
  }
  Entity entity(int id) {
    std::string type = name();
    return {id, std::move(type), values()};
  }
  Value value() {
    Value v;
    const char c = peek();
    if (c == '$') ++at_;
    else if (c == '*') ++at_, v.kind = Value::Kind::Derived;
    else if (c == '#') ++at_, v.kind = Value::Kind::Reference, v.number = static_cast<double>(digits());
    else if (c == '(') v.kind = Value::Kind::List, v.items = values();
    else if (c == '.') {
      ++at_;
      v.kind = Value::Kind::Enum, v.text = name();
      expect('.');
    } else if (c == '\'') {
      v.kind = Value::Kind::Text;
      std::string raw;
      for (++at_;; ++at_) {
        if (at_ >= s_.size()) fail("a text that never ends");
        if (s_[at_] == '\'' && (at_ + 1 >= s_.size() || s_[at_ + 1] != '\'')) break;
        if (s_[at_] == '\'') ++at_;
        if (s_[at_] != '\n' && s_[at_] != '\r') raw += s_[at_];
      }
      ++at_;
      v.text = decode(raw);
    } else if (c == '-' || c == '+' || (c >= '0' && c <= '9')) {
      if (c == '+') ++at_;
      const size_t from = at_;
      const auto [end, error] = std::from_chars(s_.data() + at_, s_.data() + s_.size(), v.number);
      if (error != std::errc()) fail("expected a number");
      at_ = static_cast<size_t>(end - s_.data());
      v.kind = s_.substr(from, at_ - from).find_first_of(".eE") == std::string_view::npos ? Value::Kind::Integer : Value::Kind::Real;
    } else if (std::isalpha(static_cast<unsigned char>(c))) {
      v.kind = Value::Kind::Typed, v.text = name(), v.items = values();
      if (v.items.size() != 1) fail("expected one value in " + v.text);
    } else fail("unexpected character");
    return v;
  }

  std::string_view s_;
  size_t at_ = 0;
  int depth_ = 0;
};

}  // namespace

File parse(std::string_view text) { return Parser(text).run(); }

std::string text(std::string_view utf8) {
  constexpr char hex[] = "0123456789ABCDEF";
  std::string out = "'";
  bool coded = false;
  const auto unit = [&](uint32_t c) {
    if (!coded) out += "\\X2\\", coded = true;
    for (int shift = 12; shift >= 0; shift -= 4) out += hex[c >> shift & 15];
  };
  for (size_t i = 0; i < utf8.size();) {
    const unsigned char c = static_cast<unsigned char>(utf8[i]);
    if (c >= 32 && c < 127) {
      if (coded) out += "\\X0\\", coded = false;
      if (c == '\'' || c == '\\') out += static_cast<char>(c);   // both are doubled
      out += static_cast<char>(c);
      ++i;
      continue;
    }
    const size_t extra = c >= 0xF0 ? 3 : c >= 0xE0 ? 2 : c >= 0xC0 ? 1 : 0;
    uint32_t code = extra == 3 ? c & 7u : extra == 2 ? c & 15u : extra == 1 ? c & 31u : c;
    for (size_t k = 1; k <= extra && i + k < utf8.size(); ++k) code = code << 6 | (static_cast<unsigned char>(utf8[i + k]) & 63u);
    if (code >= 0x10000) unit(0xD800 + ((code - 0x10000) >> 10)), unit(0xDC00 + ((code - 0x10000) & 0x3FF));
    else unit(code);
    i += extra + 1;
  }
  if (coded) out += "\\X0\\";
  return out + "'";
}

std::string real(double v) {
  if (!std::isfinite(v) || v == 0) return "0.";
  char buffer[40];
  const auto [end, error] = std::to_chars(buffer, buffer + sizeof buffer, v);   // the shortest text that reads back the same
  std::string s(buffer, end);
  const size_t e = s.find('e');
  std::string mantissa = s.substr(0, e);
  if (mantissa.find('.') == std::string::npos) mantissa += '.';
  return e == std::string::npos ? mantissa : mantissa + "E" + s.substr(e + 1);
}

std::string ref(int id) { return "#" + std::to_string(id); }

std::string list(const std::vector<std::string>& items) {
  std::string s = "(";
  for (const std::string& i : items) s += (s.size() > 1 ? "," : "") + i;
  return s + ")";
}

int Writer::add(std::string_view type, const std::vector<std::string>& values) {
  data_ += "#" + std::to_string(++last_) + "=";
  data_ += type;
  data_ += list(values) + ";\n";
  return last_;
}

std::string Writer::finish(std::string_view name, std::string_view date, std::string_view program, std::string_view schema, std::string_view view) const {
  return "ISO-10303-21;\nHEADER;\nFILE_DESCRIPTION((" + text(view) + "),'2;1');\nFILE_NAME(" + text(name) + "," + text(date) + ",(''),('')," + text(program) + "," +
         text(program) + ",'');\nFILE_SCHEMA((" + text(schema) + "));\nENDSEC;\nDATA;\n" + data_ + "ENDSEC;\nEND-ISO-10303-21;\n";
}

}  // namespace archstruct::step
