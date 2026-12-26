#pragma once

#include <stddef.h>
#include <stdint.h>
#include <string.h>

constexpr size_t kSsidMax = 32;
constexpr size_t kPasswordMax = 63;

inline bool validText(const char* text, size_t length, size_t maximum) {
  if (length > maximum) return false;
  for (size_t i = 0; i < length; ++i) {
    const unsigned char c = static_cast<unsigned char>(text[i]);
    if (c < 32 || c > 126) return false;
  }
  return true;
}

inline bool validPassword(const char* password, size_t length) {
  return validText(password, length, kPasswordMax) &&
         (length == 0 || length >= 8);
}

inline bool storedLength(const char* buffer, size_t size, size_t& length) {
  const char* end = static_cast<const char*>(memchr(buffer, 0, size));
  if (!end) return false;
  length = static_cast<size_t>(end - buffer);
  return true;
}

struct WifiConfig {
  char ssid[kSsidMax + 1] = {};
  char password[kPasswordMax + 1] = {};
};

constexpr size_t kMaxWifiNetworks = 16;
constexpr uint32_t kWifiListVersion = 2;

struct WifiStaticIp {
  uint8_t enabled = 0;
  uint8_t address[4] = {};
  uint8_t gateway[4] = {};
  uint8_t subnet[4] = {};
  uint8_t dns[4] = {};
};

struct WifiNetworkV1 {
  WifiConfig config;
  uint8_t enabled = 1;
};

struct WifiListV1 {
  uint32_t version = 1;
  uint32_t count = 0;
  WifiNetworkV1 networks[kMaxWifiNetworks];
};

struct WifiNetwork {
  WifiConfig config;
  uint8_t enabled = 1;
  WifiStaticIp ip;
};

inline uint32_t ipv4Number(const uint8_t ip[4]) {
  return (static_cast<uint32_t>(ip[0]) << 24) |
         (static_cast<uint32_t>(ip[1]) << 16) |
         (static_cast<uint32_t>(ip[2]) << 8) | ip[3];
}

inline bool validUnicastIp(const uint8_t ip[4]) {
  return ip[0] != 0 && ip[0] != 127 && ip[0] < 224;
}

inline bool validWifiStaticIp(const WifiStaticIp& ip) {
  if (ip.enabled > 1) return false;
  if (!ip.enabled) return true;
  const uint32_t address = ipv4Number(ip.address);
  const uint32_t gateway = ipv4Number(ip.gateway);
  const uint32_t mask = ipv4Number(ip.subnet);
  const uint32_t hostMask = ~mask;
  if (!mask || hostMask < 3 || (hostMask & (hostMask + 1)) != 0 ||
      !validUnicastIp(ip.address) || !validUnicastIp(ip.gateway) ||
      !validUnicastIp(ip.dns) || address == gateway ||
      (address & mask) != (gateway & mask)) return false;
  return (address & hostMask) != 0 && (address & hostMask) != hostMask &&
         (gateway & hostMask) != 0 && (gateway & hostMask) != hostMask;
}

struct WifiList {
  uint32_t version = kWifiListVersion;
  uint32_t count = 0;
  WifiNetwork networks[kMaxWifiNetworks];
};

inline bool validWifiConfig(const WifiConfig& config) {
  const size_t ssidLength = strnlen(config.ssid, sizeof(config.ssid));
  const size_t passwordLength = strnlen(config.password, sizeof(config.password));
  return ssidLength > 0 && ssidLength <= kSsidMax && passwordLength <= kPasswordMax &&
         validText(config.ssid, ssidLength, kSsidMax) && validPassword(config.password, passwordLength);
}

inline bool setWifiConfig(WifiConfig& config, const char* ssid, size_t ssidLength,
                          const char* password, size_t passwordLength) {
  if (!ssid || !password || !ssidLength || !validText(ssid, ssidLength, kSsidMax) ||
      !validPassword(password, passwordLength)) return false;
  WifiConfig updated;
  memcpy(updated.ssid, ssid, ssidLength);
  memcpy(updated.password, password, passwordLength);
  config = updated;
  return true;
}

inline bool validWifiList(const WifiList& list) {
  if (list.version != kWifiListVersion || list.count > kMaxWifiNetworks) return false;
  for (size_t i = 0; i < list.count; ++i) {
    if (list.networks[i].enabled > 1 || !validWifiConfig(list.networks[i].config) ||
        !validWifiStaticIp(list.networks[i].ip)) return false;
    for (size_t j = 0; j < i; ++j) {
      if (strcmp(list.networks[i].config.ssid, list.networks[j].config.ssid) == 0) return false;
    }
  }
  return true;
}

inline bool setWifiNetwork(WifiList& list, size_t index, const WifiNetwork& network) {
  if (index > list.count || index >= kMaxWifiNetworks ||
      network.enabled > 1 || !validWifiConfig(network.config) || !validWifiStaticIp(network.ip)) return false;
  for (size_t i = 0; i < list.count; ++i) {
    if (i != index && strcmp(list.networks[i].config.ssid, network.config.ssid) == 0) return false;
  }
  list.networks[index] = network;
  if (index == list.count) ++list.count;
  return true;
}

inline bool migrateWifiListV1(const WifiListV1& old, WifiList& list) {
  if (old.version != 1 || old.count > kMaxWifiNetworks) return false;
  WifiList updated;
  for (size_t i = 0; i < old.count; ++i) {
    WifiNetwork entry;
    entry.config = old.networks[i].config;
    entry.enabled = old.networks[i].enabled;
    if (!setWifiNetwork(updated, i, entry)) return false;
  }
  list = updated;
  return true;
}

inline bool removeWifiNetwork(WifiList& list, size_t index) {
  if (index >= list.count) return false;
  for (size_t i = index + 1; i < list.count; ++i) list.networks[i - 1] = list.networks[i];
  list.networks[--list.count] = WifiNetwork();
  return true;
}

inline bool hasEnabledWifi(const WifiList& list) {
  for (size_t i = 0; i < list.count; ++i) {
    if (list.networks[i].enabled) return true;
  }
  return false;
}

template <typename Connect>
bool connectEnabledWifi(const WifiList& list, Connect connect) {
  for (size_t i = 0; i < list.count; ++i) {
    if (list.networks[i].enabled && connect(list.networks[i].config)) return true;
  }
  return false;
}

enum class WifiSaveResult { NotConnected, StorageError, Saved };

template <typename Save>
WifiSaveResult saveVerifiedWifiConfig(WifiConfig& current, const WifiConfig& candidate,
                                      bool connected, Save save) {
  if (!connected) return WifiSaveResult::NotConnected;
  if (!save(candidate)) return WifiSaveResult::StorageError;
  current = candidate;
  return WifiSaveResult::Saved;
}
