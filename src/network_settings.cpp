#include "network_settings.h"
#include "portal_assets.h"
#include <ESPmDNS.h>

namespace admin_portal {

namespace {
IPAddress asIp(const uint8_t bytes[4]) {
  return IPAddress(bytes[0], bytes[1], bytes[2], bytes[3]);
}

bool configureIp(const WifiStaticIp& ip) {
  if (!ip.enabled) return WiFi.config(IPAddress(), IPAddress(), IPAddress());
  return WiFi.config(asIp(ip.address), asIp(ip.gateway), asIp(ip.subnet), asIp(ip.dns));
}

bool parseIp(const String& text, uint8_t out[4]) {
  unsigned part = 0, index = 0, digits = 0;
  for (size_t i = 0; i <= text.length(); ++i) {
    const char c = i == text.length() ? '.' : text[i];
    if (c >= '0' && c <= '9') {
      if (++digits > 3) return false;
      part = part * 10 + c - '0';
      if (part > 255) return false;
    } else if (c == '.' && digits && index < 4) {
      out[index++] = part;
      part = digits = 0;
    } else return false;
  }
  return index == 4;
}

bool validHostname(const String& name) {
  if (!name.length() || name.length() > 24 || name[0] == '-' ||
      name[name.length() - 1] == '-') return false;
  for (size_t i = 0; i < name.length(); ++i) {
    const char c = name[i];
    if (!((c >= 'a' && c <= 'z') || (c >= '0' && c <= '9') || c == '-')) return false;
  }
  return true;
}

bool validApPassword(const String& password) {
  if (!password.length()) return true;
  if (password.length() < 8 || password.length() > 63) return false;
  for (size_t i = 0; i < password.length(); ++i)
    if (password[i] < 32 || password[i] > 126) return false;
  return true;
}
}

bool connectSavedNetworks(const WifiList& list, unsigned long timeoutMs) {
  if (!WiFi.setAutoReconnect(false)) Serial.println("ERROR: could not disable Wi-Fi reconnect");
  bool connected = false;
  for (size_t i = 0; i < list.count && !connected; ++i) {
    const WifiNetwork& network = list.networks[i];
    if (!network.enabled) continue;
    WiFi.disconnect();
    if (!configureIp(network.ip)) {
      Serial.println("ERROR: could not apply Wi-Fi IP settings");
      continue;
    }
    WiFi.begin(network.config.ssid, network.config.password);
    const unsigned long started = millis();
    while (millis() - started < timeoutMs) {
      if (WiFi.status() == WL_CONNECTED && WiFi.SSID() == network.config.ssid &&
          WiFi.localIP() != IPAddress(0, 0, 0, 0)) { connected = true; break; }
      delay(100);
    }
  }
  if (!connected) WiFi.disconnect();
  if (!WiFi.setAutoReconnect(true)) Serial.println("ERROR: could not enable Wi-Fi reconnect");
  return connected;
}

bool NetworkSettings::begin(const char* hostname) {
  if (!validWifiList(wifiList) || !save_ || !blocked_ || !status_ || !progress_ ||
      !hostname || !validHostname(hostname) || !apName_ || !*apName_ ||
      !validApPassword(apPassword_)) {
    Serial.println("ERROR: invalid network settings dependencies or Wi-Fi list");
    return false;
  }
  if (!WiFi.mode(WIFI_STA) || !WiFi.setHostname(hostname)) {
    Serial.println("ERROR: could not initialize admin Wi-Fi");
    progress_("Could not initialize Wi-Fi");
    return false;
  }
  bool connected = false;
  if (hasEnabledWifi(wifiList)) {
    progress_("Connecting to saved Wi-Fi...");
    connected = connectSavedNetworks(wifiList, timeoutMs_);
  }
  if (!connected && !startFallbackAp()) return false;
  if (connected) status_("Connected to Wi-Fi");
  hostname_ = hostname;
  if (!MDNS.begin(hostname)) Serial.println("ERROR: mDNS discovery unavailable");
  else if (!MDNS.addService("http", "tcp", 80))
    Serial.println("ERROR: could not advertise admin HTTP service");
  if (!WiFi.setAutoReconnect(true)) Serial.println("ERROR: could not enable Wi-Fi reconnect");
  return true;
}

bool NetworkSettings::registerWith(PortalRegistry& registry) {
  return registry.addPage("/pages/networks", kNetworksPage) &&
      registry.addPage("/scripts/networks.js", kNetworksScript) &&
      registry.addTab("networks", "Wi-Fi networks", "/pages/networks", "/scripts/networks.js") &&
      registry.addRoute("/api/networks", HTTP_GET, [this]() {
        JsonDocument doc;
        appendConfig(doc);
        String response;
        serializeJson(doc, response);
        server.sendHeader("Cache-Control", "no-store");
        server.send(200, "application/json", response);
      }) &&
      registry.addRoute("/save", HTTP_POST, [this]() { saveVerifiedWifi(); }) &&
      registry.addRoute("/wifi", HTTP_POST, [this]() { changeWifiNetwork(); }) &&
      registry.addRoute("/api/networks/scan", HTTP_POST, [this]() { startScan(); }) &&
      registry.addRoute("/api/networks/scan", HTTP_GET, [this]() { scanResult(); }) &&
      registry.addRoute("/api/hostname", HTTP_POST, [this]() { saveHostname(); }) &&
      registry.addRoute("/api/ap-password", HTTP_POST, [this]() { saveApPassword(); }) &&
      registry.addRoute("/status", HTTP_GET, [this]() {
        adminText(verification != Verification::Idle ? 202 : succeeded() ? 200 : 409, verificationMessage);
      });
}

void NetworkSettings::poll() {
  if (apPasswordChangePending_ &&
      static_cast<long>(millis() - apPasswordApplyAt_) >= 0) {
    apPasswordChangePending_ = false;
    if (!applyFallbackApPassword()) {
      Serial.println("ERROR: could not apply saved access point password");
      progress_("Could not apply access point password; restart the device to retry");
    }
  }
  if (scanning_ && millis() - scanStarted_ >= 30000) {
    WiFi.scanComplete();
    WiFi.scanDelete();
    scanning_ = false;
    Serial.println("ERROR: Wi-Fi scan timed out");
  }
  checkVerification();
  checkAdminConnection();
}

void NetworkSettings::startScan() {
  if (busy() || blocked_()) {
    adminText(409, "Another operation is in progress.");
    return;
  }
  WiFi.scanDelete();
  const int result = WiFi.scanNetworks(true);
  if (result != WIFI_SCAN_RUNNING) {
    Serial.println("ERROR: could not start Wi-Fi scan");
    adminText(500, "Could not start Wi-Fi scan.");
    return;
  }
  scanning_ = true;
  scanStarted_ = millis();
  adminText(202, "Scanning Wi-Fi networks.");
}

void NetworkSettings::scanResult() {
  if (!scanning_) {
    adminText(409, "No Wi-Fi scan is running.");
    return;
  }
  const int count = WiFi.scanComplete();
  if (count == WIFI_SCAN_RUNNING) {
    adminText(202, "Scanning Wi-Fi networks.");
    return;
  }
  scanning_ = false;
  if (count < 0) {
    WiFi.scanDelete();
    Serial.println("ERROR: Wi-Fi scan failed");
    adminText(500, "Wi-Fi scan failed.");
    return;
  }
  JsonDocument doc;
  JsonArray results = doc["networks"].to<JsonArray>();
  const int limit = count < 64 ? count : 64;
  for (int i = 0; i < limit; ++i) {
    if (!WiFi.SSID(i).length()) continue;
    JsonObject item = results.add<JsonObject>();
    item["ssid"] = WiFi.SSID(i);
    item["rssi"] = WiFi.RSSI(i);
    item["open"] = WiFi.encryptionType(i) == WIFI_AUTH_OPEN;
  }
  doc["truncated"] = count > limit;
  String response;
  serializeJson(doc, response);
  WiFi.scanDelete();
  server.sendHeader("Cache-Control", "no-store");
  server.send(200, "application/json", response);
}

void NetworkSettings::saveHostname() {
  if (busy() || blocked_()) {
    adminText(409, "Another operation is in progress.");
    return;
  }
  if (!saveHostname_) {
    adminText(501, "Hostname changes are not configured.");
    return;
  }
  const String name = server.arg("hostname");
  if (!validHostname(name)) {
    adminText(400, "Hostname must use 1-24 lowercase letters, digits or hyphens, and cannot start or end with a hyphen.");
    return;
  }
  if (!saveHostname_(name.c_str())) {
    Serial.println("ERROR: could not save hostname");
    adminText(500, "Could not save hostname.");
    return;
  }
  adminText(200, "Hostname saved. Reboot and re-enter admin mode to apply.");
}

void NetworkSettings::appendConfig(JsonDocument& doc) const {
  JsonArray networks = doc["networks"].to<JsonArray>();
  for (size_t i = 0; i < wifiList.count; ++i) {
    JsonObject network = networks.add<JsonObject>();
    network["ssid"] = wifiList.networks[i].config.ssid;
    network["enabled"] = wifiList.networks[i].enabled != 0;
    network["passwordSaved"] = wifiList.networks[i].config.password[0] != '\0';
    const WifiStaticIp& ip = wifiList.networks[i].ip;
    network["staticIp"] = ip.enabled != 0;
    if (ip.enabled) {
      network["address"] = asIp(ip.address).toString();
      network["gateway"] = asIp(ip.gateway).toString();
      network["subnet"] = asIp(ip.subnet).toString();
      network["dns"] = asIp(ip.dns).toString();
    }
  }
  doc["maxNetworks"] = kMaxWifiNetworks;
  doc["hostname"] = hostname_;
  doc["hostnameEditable"] = static_cast<bool>(saveHostname_);
  doc["apPasswordEditable"] = static_cast<bool>(saveApPassword_);
}

bool NetworkSettings::startFallbackAp(const char* message) {
  const bool started = WiFi.mode(WIFI_AP_STA) &&
      (apPassword_.length() ? WiFi.softAP(apName_, apPassword_.c_str()) : WiFi.softAP(apName_));
  if (!started) {
    Serial.println("ERROR: could not start fallback access point");
    progress_("Could not start access point");
    return false;
  }
  apActive = true;
  status_(message);
  return true;
}

void NetworkSettings::saveApPassword() {
  if (!saveApPassword_) {
    adminText(404, "Access point password changes are not enabled.");
    return;
  }
  if (busy() || blocked_()) {
    adminText(409, "Another operation is in progress.");
    return;
  }
  const String password = server.arg("newPassword");
  if (!server.hasArg("newPassword") || !validApPassword(password)) {
    adminText(400, "Access point password must be empty or 8-63 printable ASCII characters.");
    return;
  }
  if (password != server.arg("confirmPassword")) {
    adminText(400, "Access point passwords do not match.");
    return;
  }
  if (!saveApPassword_(password.c_str())) {
    Serial.println("ERROR: could not save access point password");
    adminText(500, "Could not save access point password.");
    return;
  }
  apPassword_ = password;
  if (apActive) {
    apPasswordChangePending_ = true;
    apPasswordApplyAt_ = millis() + 1500;
    adminText(200, password.length()
        ? "Access point password saved. The access point will restart shortly; reconnect with the new password."
        : "Access point password removed. The access point will restart shortly and become open.");
  } else {
    adminText(200, "Access point password saved. It will apply the next time the setup access point starts.");
  }
}

bool NetworkSettings::applyFallbackApPassword() {
  if (!apActive) return true;
  const bool applied = apPassword_.length()
      ? WiFi.softAP(apName_, apPassword_.c_str())
      : WiFi.softAP(apName_);
  if (!applied) return false;
  return true;
}

void NetworkSettings::tryNextRestore() {
  while (restoreIndex < wifiList.count && !wifiList.networks[restoreIndex].enabled) ++restoreIndex;
  if (restoreIndex == wifiList.count) {
    verification = Verification::Idle;
    startFallbackAp("Wi-Fi test failed");
    return;
  }
  WiFi.disconnect();
  const WifiNetwork& entry = wifiList.networks[restoreIndex];
  if (!configureIp(entry.ip)) {
    Serial.println("ERROR: could not restore Wi-Fi IP settings");
    ++restoreIndex;
    tryNextRestore();
    return;
  }
  const WifiConfig& wifi = entry.config;
  WiFi.begin(wifi.ssid, wifi.password);
  verificationStarted = millis();
  verification = Verification::Restoring;
}

void NetworkSettings::restoreSavedConnection() {
  if (apActive) {
    WiFi.disconnect();
    verification = Verification::Idle;
    status_("Wi-Fi test failed");
    return;
  }
  restoreIndex = 0;
  tryNextRestore();
}

bool NetworkSettings::wifiIndex(size_t& index, bool allowNew) {
  if (!server.hasArg("index")) return false;
  const String value = server.arg("index");
  if (allowNew && value == "new") {
    index = wifiList.count;
    return true;
  }
  if (!value.length()) return false;
  for (size_t i = 0; i < value.length(); ++i) {
    if (value[i] < '0' || value[i] > '9') return false;
  }
  if (value.length() > 2) return false;
  index = static_cast<size_t>(value.toInt());
  return index < wifiList.count && server.hasArg("originalSsid") &&
         server.arg("originalSsid") == wifiList.networks[index].config.ssid;
}

bool NetworkSettings::saveWifiList(const WifiList& updated) {
  if (!save_(updated)) {
    Serial.println("ERROR: could not save Wi-Fi list");
    return false;
  }
  wifiList = updated;
  return true;
}

void NetworkSettings::saveVerifiedWifi() {
  if (!server.hasArg("ssid") || !server.hasArg("password") || !server.hasArg("open")) {
    adminText(400, "SSID and password are required.");
    return;
  }
  if (busy() || blocked_()) {
    adminText(409, "Another operation is in progress.");
    return;
  }
  size_t index;
  if (!wifiIndex(index, true) || index >= kMaxWifiNetworks ||
      (server.arg("open") != "0" && server.arg("open") != "1")) {
    adminText(400, "Invalid or outdated Wi-Fi entry; reload the list.");
    return;
  }
  const String ssid = server.arg("ssid");
  String password = server.arg("password");
  if (server.arg("open") == "1" && password.length()) {
    adminText(400, "An open network cannot have a password.");
    return;
  }
  if (!password.length() && server.arg("open") == "0" && index < wifiList.count)
    password = wifiList.networks[index].config.password;
  if (!password.length() && server.arg("open") == "0") {
    adminText(400, "Enter a password or select an open network.");
    return;
  }
  WifiNetwork candidate;
  if (!setWifiConfig(candidate.config, ssid.c_str(), ssid.length(), password.c_str(), password.length())) {
    adminText(400, "SSID must be 1-32 printable ASCII characters; password must be empty or 8-63 printable ASCII characters.");
    return;
  }
  WifiList updated = wifiList;
  candidate.enabled = index < wifiList.count ? wifiList.networks[index].enabled : 1;
  if (!server.hasArg("ipMode") && index < wifiList.count)
    candidate.ip = wifiList.networks[index].ip;
  if (server.hasArg("ipMode") && server.arg("ipMode") == "static") {
    candidate.ip.enabled = 1;
    if (!parseIp(server.arg("address"), candidate.ip.address) ||
        !parseIp(server.arg("gateway"), candidate.ip.gateway) ||
        !parseIp(server.arg("subnet"), candidate.ip.subnet) ||
        !parseIp(server.arg("dns"), candidate.ip.dns) || !validWifiStaticIp(candidate.ip)) {
      adminText(400, "Invalid static IP, gateway, subnet or DNS.");
      return;
    }
  } else if (server.hasArg("ipMode") && server.arg("ipMode") != "dhcp") {
    adminText(400, "Invalid IP mode.");
    return;
  }
  if (!setWifiNetwork(updated, index, candidate)) {
    adminText(400, "Wi-Fi name already exists or the list is full.");
    return;
  }
  candidateIndex = index;
  candidateWifi = candidate;
  candidateEnabled = candidate.enabled;
  verificationSucceeded = false;
  verificationMessage = "Testing Wi-Fi; the browser may disconnect. Check the device display.";
  verificationStarted = millis();
  verification = Verification::Pending;
  adminText(202, verificationMessage);
}

void NetworkSettings::changeWifiNetwork() {
  if (busy() || blocked_()) {
    adminText(409, "Another operation is in progress.");
    return;
  }
  size_t index;
  if (!wifiIndex(index, false) || !server.hasArg("action")) {
    adminText(400, "Invalid or outdated Wi-Fi entry; reload the list.");
    return;
  }
  WifiList updated = wifiList;
  const String action = server.arg("action");
  if (action == "remove") removeWifiNetwork(updated, index);
  else if (action == "enable") updated.networks[index].enabled = 1;
  else if (action == "disable") updated.networks[index].enabled = 0;
  else {
    adminText(400, "Invalid Wi-Fi action.");
    return;
  }
  if (!saveWifiList(updated)) {
    adminText(500, "Could not save Wi-Fi list.");
    return;
  }
  adminText(200, "Wi-Fi list updated. Changes apply on the next connection.");
}

void NetworkSettings::checkVerification() {
  const unsigned long now = millis();
  if (verification == Verification::Pending && now - verificationStarted >= 1000) {
    progress_("Testing Wi-Fi; browser may disconnect");
    if (!WiFi.setAutoReconnect(false)) {
      Serial.println("ERROR: could not disable Wi-Fi reconnect");
      verificationMessage = "Could not test Wi-Fi; saved settings were not changed.";
      verification = Verification::Idle;
      status_("Wi-Fi test failed");
      return;
    }
    if (!WiFi.disconnect()) Serial.println("ERROR: could not disconnect station Wi-Fi");
    verificationStarted = millis();
    verification = Verification::Disconnecting;
  } else if (verification == Verification::Disconnecting) {
    if (WiFi.status() != WL_CONNECTED) {
      if (!configureIp(candidateWifi.ip)) {
        verificationMessage = "Could not apply IP settings; saved settings were not changed.";
        restoreSavedConnection();
        return;
      }
      WiFi.begin(candidateWifi.config.ssid, candidateWifi.config.password);
      verificationStarted = now;
      verification = Verification::Testing;
    } else if (now - verificationStarted >= timeoutMs_) {
      verificationMessage = "Could not disconnect from previous network; settings unchanged.";
      restoreSavedConnection();
    }
  } else if (verification == Verification::Testing) {
    if (WiFi.status() == WL_CONNECTED && WiFi.SSID() == candidateWifi.config.ssid &&
        WiFi.localIP() != IPAddress(0, 0, 0, 0)) {
      WifiList updated = wifiList;
      WifiNetwork network;
      network = candidateWifi;
      network.enabled = candidateEnabled;
      if (setWifiNetwork(updated, candidateIndex, network) && saveWifiList(updated)) {
        verificationSucceeded = true;
        verificationMessage = "Wi-Fi verified and saved. Reboot without holding the admin button.";
        verification = Verification::Idle;
        if (!WiFi.setAutoReconnect(true)) Serial.println("ERROR: could not enable Wi-Fi reconnect");
        status_("Wi-Fi saved");
      } else {
        Serial.println("ERROR: could not save verified Wi-Fi settings");
        verificationMessage = "Wi-Fi connected, but settings could not be saved.";
        restoreSavedConnection();
      }
    } else if (now - verificationStarted >= timeoutMs_) {
      Serial.println("ERROR: candidate Wi-Fi connection timed out; settings unchanged");
      verificationMessage = "Wi-Fi connection failed; saved settings were not changed.";
      WiFi.disconnect();
      restoreSavedConnection();
    }
  } else if (verification == Verification::Restoring) {
    if (WiFi.status() == WL_CONNECTED && WiFi.SSID() == wifiList.networks[restoreIndex].config.ssid &&
        WiFi.localIP() != IPAddress(0, 0, 0, 0)) {
      verification = Verification::Idle;
      if (!WiFi.setAutoReconnect(true)) Serial.println("ERROR: could not enable Wi-Fi reconnect");
      status_("Wi-Fi test failed");
    } else if (now - verificationStarted >= timeoutMs_) {
      ++restoreIndex;
      tryNextRestore();
    }
  }
}

void NetworkSettings::checkAdminConnection() {
  if (apActive || busy() || WiFi.status() == WL_CONNECTED) {
    adminDisconnectedAt = 0;
  } else if (!adminDisconnectedAt) {
    adminDisconnectedAt = millis();
  } else if (millis() - adminDisconnectedAt >= timeoutMs_) {
    WiFi.disconnect();
    startFallbackAp();
    adminDisconnectedAt = 0;
  }
}

}  // namespace admin_portal
