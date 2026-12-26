#pragma once

#include <WiFi.h>
#include <functional>
#include "admin_portal_core.h"
#include "wifi_model.h"

namespace admin_portal {

class NetworkSettings : public PortalExtension {
 public:
  using Save = std::function<bool(const WifiList&)>;
  using Notify = std::function<void(const char*)>;
  using SaveHostname = std::function<bool(const char*)>;
  using SaveApPassword = std::function<bool(const char*)>;
  NetworkSettings(WebServer& server, WifiList& wifiList, Save save,
                  std::function<bool()> blocked, Notify status, Notify progress,
                  const char* apName, unsigned long timeoutMs = 20000,
                  SaveHostname saveHostname = nullptr, const char* defaultApPassword = nullptr,
                  SaveApPassword saveApPassword = nullptr, const char* savedApPassword = nullptr)
      : server(server), wifiList(wifiList), save_(save), blocked_(blocked),
        status_(status), progress_(progress), apName_(apName), timeoutMs_(timeoutMs),
        saveHostname_(saveHostname),
        apPassword_(savedApPassword ? savedApPassword :
                    (defaultApPassword ? defaultApPassword : "")),
        saveApPassword_(saveApPassword) {}
  bool registerWith(PortalRegistry& registry) override;
  bool busy() const { return verification != Verification::Idle || scanning_; }
  bool succeeded() const { return verificationSucceeded; }
  bool begin(const char* hostname);
  bool startFallbackAp(const char* message = "Setup access point");
  void setSavedApPassword(const char* password) {
    if (password) apPassword_ = password;
  }
  void poll();
  void appendConfig(JsonDocument& doc) const;
 private:
  void adminText(int code, const char* text) { sendText(server, code, text); }
  void tryNextRestore();
  void restoreSavedConnection();
  bool wifiIndex(size_t& index, bool allowNew);
  bool saveWifiList(const WifiList& updated);
  void saveVerifiedWifi();
  void changeWifiNetwork();
  void checkVerification();
  void checkAdminConnection();
  void startScan();
  void scanResult();
  void saveHostname();
  void saveApPassword();
  bool applyFallbackApPassword();
  WebServer& server;
  WifiList& wifiList;
  Save save_;
  std::function<bool()> blocked_;
  Notify status_, progress_;
  const char* apName_;
  unsigned long timeoutMs_;
  SaveHostname saveHostname_;
  String apPassword_;
  SaveApPassword saveApPassword_;
  bool apPasswordChangePending_ = false;
  unsigned long apPasswordApplyAt_ = 0;
  String hostname_;
  bool scanning_ = false;
  unsigned long scanStarted_ = 0;
  enum class Verification { Idle, Pending, Disconnecting, Testing, Restoring };
  Verification verification = Verification::Idle;
  WifiNetwork candidateWifi;
  size_t candidateIndex = 0;
  uint8_t candidateEnabled = 1;
  size_t restoreIndex = 0;
  unsigned long verificationStarted = 0;
  unsigned long adminDisconnectedAt = 0;
  bool apActive = false;
  bool verificationSucceeded = false;
  const char* verificationMessage = "No Wi-Fi test has been started.";
};

bool connectSavedNetworks(const WifiList& list, unsigned long timeoutMs);

}  // namespace admin_portal
