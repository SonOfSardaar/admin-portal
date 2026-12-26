#include "admin_portal_core.h"
#include "portal_assets.h"

namespace admin_portal {

AdminPortal::AdminPortal(WebServer& server, const char* title, const char* description)
    : server_(server), registry_(server), title_(title), description_(description) {
  registry_.addPage("/", kPortalIndex);
  registry_.addPage("/portal.css", kPortalCss);
  registry_.addPage("/portal.js", kPortalJs);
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
  if (!registry_.valid()) {
    Serial.println("ERROR: invalid portal registration; check tabs and routes");
    return false;
  }
  server_.onNotFound([this]() { sendText(server_, 404, "Not found."); });
  server_.begin();
  return true;
}

}  // namespace admin_portal
