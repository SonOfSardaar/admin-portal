#include "admin_portal_core.h"
#include "portal_assets.h"

namespace admin_portal {

namespace {
bool validPassword(const String& password) {
  if (password.length() < 8 || password.length() > 64) return false;
  for (size_t i = 0; i < password.length(); ++i)
    if (password[i] < 32 || password[i] > 126) return false;
  return true;
}
}

AdminPortal::AdminPortal(WebServer& server, const char* title, const char* description,
                         const char* defaultPassword, SavePassword savePassword,
                         const char* savedPassword)
    : server_(server), password_(savedPassword ? savedPassword : (defaultPassword ? defaultPassword : "")),
      registry_(server, password_), title_(title), description_(description),
      savePassword_(savePassword) {
  registry_.addPage("/", kPortalIndex);
  registry_.addPage("/portal.css", kPortalCss);
  registry_.addPage("/portal.js", kPortalJs);
  registry_.addPage("/pages/admin", kAdminPage);
  registry_.addPage("/scripts/admin.js", kAdminScript);
  registry_.addRoute("/api/admin/password", HTTP_POST, [this]() { changePassword(); });
  registry_.addRoute("/api/admin/status", HTTP_GET, [this]() { sendAdminStatus(); });
  registry_.addRoute("/api/portal/tabs", HTTP_GET, [this]() {
    JsonDocument doc;
    doc["title"] = title_;
    doc["description"] = description_;
    JsonArray tabs = doc["tabs"].to<JsonArray>();
    for (const auto& tab : registry_.tabs()) {
      JsonObject item = tabs.add<JsonObject>();
      item["id"] = tab.id.c_str();
      item["title"] = tab.title.c_str();
      item["page"] = tab.page.c_str();
      item["script"] = tab.script.c_str();
    }
    String response;
    serializeJson(doc, response);
    server_.sendHeader("Cache-Control", "no-store");
    server_.send(200, "application/json", response);
  });
}

bool AdminPortal::begin() {
  if (!adminTabRegistered_) {
    if (!registry_.addTab("admin", "Admin password", "/pages/admin", "/scripts/admin.js")) return false;
    adminTabRegistered_ = true;
  }
  if (!registry_.valid() || (password_.length() && !validPassword(password_)) || !savePassword_) {
    Serial.println("ERROR: invalid portal registration, admin password, or password persistence callback");
    return false;
  }
  server_.onNotFound([this]() {
    if (registry_.authenticate()) sendText(server_, 404, "Not found.");
  });
  server_.begin();
  return true;
}

void AdminPortal::changePassword() {
  const String current = server_.arg("currentPassword");
  const String password = server_.arg("newPassword");
  if (!current.equalsConstantTime(password_)) {
    sendText(server_, 403, "Current password is incorrect.");
  } else if (!validPassword(password)) {
    sendText(server_, 400, "Password must be 8-64 printable ASCII characters.");
  } else if (password != server_.arg("confirmPassword")) {
    sendText(server_, 400, "New passwords do not match.");
  } else if (!savePassword_(password.c_str())) {
    Serial.println("ERROR: could not persist admin password");
    sendText(server_, 500, "Could not save password.");
  } else {
    password_ = password;
    sendText(server_, 200, "Password updated. Sign in with the new password.");
  }
}

void AdminPortal::sendAdminStatus() {
  JsonDocument doc;
  doc["passwordConfigured"] = password_.length() != 0;
  String response;
  serializeJson(doc, response);
  server_.sendHeader("Cache-Control", "no-store");
  server_.send(200, "application/json", response);
}

}  // namespace admin_portal
