#pragma once

#include <string>

class String : public std::string {
 public:
  using std::string::string;
  String() = default;
  String(const std::string& value) : std::string(value) {}
  bool equalsConstantTime(const String& other) const { return *this == other; }
};

struct JsonObject;
struct JsonArray {
  template <typename T> T add() { return T(); }
};
struct JsonValue {
  template <typename T> T to() { return T(); }
  template <typename T> void operator=(const T&) {}
};
struct JsonObject {
  JsonValue operator[](const char*) { return {}; }
};
struct JsonDocument {
  JsonValue operator[](const char*) { return {}; }
};
inline void serializeJson(const JsonDocument&, String&) {}
