#include "firmware_settings.h"
#include "portal_assets.h"

namespace admin_portal {

bool FirmwareSettings::registerWith(PortalRegistry& registry) {
  if (!blocked_ || !reboot_) {
    Serial.println("ERROR: invalid firmware extension dependencies");
    return false;
  }
  return registry.addPage("/pages/firmware", kFirmwarePage) &&
      registry.addPage("/scripts/firmware.js", kFirmwareScript) &&
      registry.addTab("firmware", "Firmware", "/pages/firmware", "/scripts/firmware.js") &&
      registry.addRoute("/api/firmware", HTTP_GET, [this]() {
        JsonDocument doc;
        doc.to<JsonObject>();
        if (config_) config_(doc);
        String response;
        serializeJson(doc, response);
        server_.sendHeader("Cache-Control", "no-store");
        server_.send(200, "application/json", response);
      }) &&
      registry.addRoute("/update", HTTP_POST, [this]() { complete(); }, [this]() { receive(); }) &&
      registry.addRoute("/reboot", HTTP_POST, [this]() { reboot(); });
}

void FirmwareSettings::receive() {
  HTTPUpload& data = server_.upload();
  switch (data.status) {
    case UPLOAD_FILE_START:
      active_ = active_ || !blocked_();
      upload_.start(active_, data.name == "firmware");
      break;
    case UPLOAD_FILE_WRITE: upload_.write(data.buf, data.currentSize); break;
    case UPLOAD_FILE_END: upload_.fileEnd(data.totalSize); break;
    case UPLOAD_FILE_ABORTED:
      upload_.abort();
      upload_.reset();
      active_ = false;
      Serial.println("ERROR: firmware upload interrupted");
      break;
  }
}

void FirmwareSettings::complete() {
  if (upload_.finish()) {
    upload_.reset();
    active_ = false;
    sendText(server_, 200, "Firmware installed. Rebooting.");
    reboot_();
    return;
  }
  const FirmwareUploadError error = upload_.error();
  upload_.reset();
  active_ = false;
  Serial.printf("ERROR: firmware upload failed (%d)\n", static_cast<int>(error));
  if (error == FirmwareUploadError::Busy) sendText(server_, 409, "Wait for the current operation to finish.");
  else if (error == FirmwareUploadError::InvalidField || error == FirmwareUploadError::MultipleFiles ||
           error == FirmwareUploadError::EmptyFile || error == FirmwareUploadError::Incomplete)
    sendText(server_, 400, "Upload one complete, non-empty firmware file.");
  else sendText(server_, 500, "Firmware update failed. The previous firmware remains active.");
}

void FirmwareSettings::reboot() {
  if (active_ || blocked_()) {
    sendText(server_, 409, "Wait for the current operation to finish.");
    return;
  }
  sendText(server_, 200, "Rebooting.");
  reboot_();
}

}  // namespace admin_portal
