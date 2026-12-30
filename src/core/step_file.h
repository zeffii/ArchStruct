// Reads and writes the STEP text format that .ifc files use (ISO 10303-21). It knows nothing about buildings: an
// entity is a number, a type name and a list of values. What they mean is in ifc_write.cpp and ifc_read.cpp.
#pragma once
#include <map>
#include <stdexcept>
#include <string>
#include <string_view>
#include <vector>

namespace archstruct::step {

struct Value {
  enum class Kind { Null, Derived, Integer, Real, Text, Enum, Reference, List, Typed };
  Kind kind = Kind::Null;      // $
  double number = 0;           // Integer, Real, and Reference (the entity's number)
  std::string text;            // Text, Enum, and the type name of Typed
  std::vector<Value> items;    // List, and the one value inside Typed
};

struct Entity { int id = 0; std::string type; std::vector<Value> values; };

struct File {
  std::vector<Entity> header;
  std::map<int, Entity> entities;
};

struct Error : std::runtime_error { using std::runtime_error::runtime_error; };
File parse(std::string_view text);   // throws Error, naming the line

// Values as they are written.
std::string text(std::string_view utf8);
std::string real(double v);
std::string ref(int id);
std::string list(const std::vector<std::string>& items);

class Writer {
 public:
  // Adds #n=TYPE(values...); and returns n.
  int add(std::string_view type, const std::vector<std::string>& values);
  std::string finish(std::string_view name, std::string_view date, std::string_view program, std::string_view schema, std::string_view view) const;

 private:
  std::string data_;
  int last_ = 0;
};

}  // namespace archstruct::step
