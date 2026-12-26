#pragma once

#include <cstdint>
#include <cstdio>
#include <functional>
#include <map>
#include <string>
#include <utility>
#include "ArduinoJson.h"

enum HTTPMethod { HTTP_ANY, HTTP_GET, HTTP_POST };
enum HTTPAuthMethod { BASIC_AUTH };

struct SerialStub {
  template <typename... Args> void printf(const char*, Args...) {}
  void println(const char*) {}
};
static SerialStub Serial;

class WebServer {
 public:
  using THandlerFunction = std::function<void()>;
  struct Route { THandlerFunction handler, upload; };
  std::map<std::pair<std::string, HTTPMethod>, Route> routes;
  std::map<std::string, String> arguments;
  String username, password;
  int status = 0;
  bool started = false;
  THandlerFunction notFound;

  void on(const char* path, HTTPMethod method, THandlerFunction handler, THandlerFunction upload) {
    routes[{path, method}] = {handler, upload};
  }
  void onNotFound(THandlerFunction handler) { notFound = handler; }
  void begin() { started = true; }
  void handleClient() {}
  bool authenticate(const char* user, const char* pass) { return username == user && password == pass; }
  void requestAuthentication(HTTPAuthMethod, const char*) { status = 401; }
  void sendHeader(const char*, const char*) {}
  void send_P(int code, const char*, const char*, size_t) { status = code; }
  void send(int code, const char*, const char*) { status = code; }
  void send(int code, const char*, const String&) { status = code; }
  String arg(const char* name) { return arguments[name]; }
};
