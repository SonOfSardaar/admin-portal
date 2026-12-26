#pragma once

#include <Update.h>
#include <functional>
#include "admin_portal_core.h"
#include "firmware_upload.h"

namespace admin_portal {

class FirmwareSettings : public PortalExtension {
 public:
  using Blocked = std::function<bool()>;
  using Reboot = std::function<void()>;
  using Config = std::function<void(JsonDocument&)>;

  FirmwareSettings(WebServer& server, Blocked blocked, Reboot reboot, Config config = nullptr)
      : server_(server), blocked_(blocked), reboot_(reboot), config_(config), upload_(writer_) {}
  bool registerWith(PortalRegistry& registry) override;
  bool busy() const { return active_; }

 private:
  struct Writer {
    bool begin() { return Update.begin(UPDATE_SIZE_UNKNOWN, U_FLASH); }
    size_t write(uint8_t* data, size_t size) { return Update.write(data, size); }
    bool finish() { return Update.end(true); }
    void abort() { Update.abort(); }
  };
  void receive();
  void complete();
  void reboot();
  WebServer& server_;
  Blocked blocked_;
  Reboot reboot_;
  Config config_;
  Writer writer_;
  FirmwareUpload<Writer> upload_;
  bool active_ = false;
};

}  // namespace admin_portal
