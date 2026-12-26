#pragma once

#include <ArduinoJson.h>
#include <WebServer.h>
#include <functional>
#include "portal_catalog.h"

namespace admin_portal {

struct PortalAsset {
  const uint8_t* data;
  size_t size;
  const char* contentType;
};

class PortalRegistry {
 public:
  PortalRegistry(WebServer& server, const String& password) : server_(server), password_(password) {}
  bool addTab(const char* id, const char* title, const char* page, const char* script) {
    return check(catalog_.addTab(id, title, page, script));
  }
  bool addRoute(const char* path, HTTPMethod method, WebServer::THandlerFunction handler,
                WebServer::THandlerFunction upload = nullptr) {
    if (!check(catalog_.addRoute(path, static_cast<int>(method)))) return false;
    server_.on(path, method, [this, handler]() {
      if (!authenticate()) return;
      handler();
    }, upload ? WebServer::THandlerFunction([this, upload]() {
      if (authenticate()) upload();
    }) : nullptr);
    return true;
  }
  bool addPage(const char* path, PortalAsset asset) {
    return addRoute(path, HTTP_GET, [this, asset]() {
      server_.sendHeader("Cache-Control", "no-store");
      server_.sendHeader("Content-Encoding", "gzip");
      server_.send_P(200, asset.contentType, reinterpret_cast<const char*>(asset.data), asset.size);
    });
  }
  bool valid() const { return catalog_.valid(); }
  const std::vector<Tab>& tabs() const { return catalog_.tabs(); }
  bool authenticate() {
    if (!password_.length()) return true;
    if (server_.authenticate("admin", password_.c_str())) return true;
    server_.requestAuthentication(BASIC_AUTH, "AdminPortal");
    return false;
  }

 private:
  bool check(bool result) {
    if (!result) Serial.printf("ERROR: %s\n", catalog_.error().c_str());
    return result;
  }
  WebServer& server_;
  const String& password_;
  PortalCatalog catalog_;
};

class PortalExtension {
 public:
  virtual ~PortalExtension() = default;
  virtual bool registerWith(PortalRegistry& registry) = 0;
};

class AdminPortal {
 public:
  using SavePassword = std::function<bool(const char*)>;
  AdminPortal(WebServer& server, const char* title, const char* description,
              const char* defaultPassword, SavePassword savePassword,
              const char* savedPassword = nullptr);
  bool add(PortalExtension& extension) { return extension.registerWith(registry_); }
  bool begin();
  void poll() { server_.handleClient(); }
  PortalRegistry& registry() { return registry_; }

 private:
  void changePassword();
  void sendAdminStatus();
  WebServer& server_;
  String password_;
  PortalRegistry registry_;
  const char* title_;
  const char* description_;
  SavePassword savePassword_;
  bool adminTabRegistered_ = false;
};

inline void sendText(WebServer& server, int status, const char* text) {
  server.sendHeader("Cache-Control", "no-store");
  server.send(status, "text/plain; charset=utf-8", text);
}

}  // namespace admin_portal
