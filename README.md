# AdminPortal

Reusable Arduino/ESP32 administration portal: tabbed shell, AJAX forms and
multiple Wi-Fi networks. The base module has no dependency on project settings,
display hardware or xMatters. Enabled networks are tried in list order;
admin mode hosts an open setup AP if none connects. Adding/editing credentials
tests them before persistence. Remove/enable/disable changes apply on the next
connection. Passwords are never returned by its APIs.

## Use in another PlatformIO project

Copy this directory to `lib/AdminPortal`, or publish this directory as the
root of a separate Git repository and add that repository to `lib_deps`:

```ini
lib_deps =
    https://example.com/your-admin-portal.git#v1.0.0
```

Replace the example URL and tag after publishing; this project does not publish
the library. PlatformIO runs the library's asset script automatically; no
filesystem upload or project-level extra script is needed.

Existing consumers must update the `AdminPortal` constructor to provide the
optional default password and password persistence callback before the portal
can start. Pass `nullptr` for the default to leave HTTP authentication open
until an admin password is set in the portal.

A network-only consumer can use:

```cpp
#include <memory>
#include <Preferences.h>
#include <network_settings.h>
#include "device_secrets.h"  // Defines a unique DEVICE_ADMIN_PASSWORD.

WebServer server(80);
Preferences storage;
WifiList networks;
std::unique_ptr<admin_portal::AdminPortal> portal;
admin_portal::NetworkSettings networkSettings(
    server, networks,
    [](const WifiList& updated) {
      return storage.putBytes("networks", &updated, sizeof(updated)) == sizeof(updated);
    },
    []() { return false; },  // No competing operation in this consumer.
    [](const char* text) { Serial.println(text); },
    [](const char* text) { Serial.println(text); },
    "Device-Setup", 20000, nullptr, nullptr,
    [](const char* password) {
      if (!password[0]) {
        return !storage.isKey("apPass") || storage.remove("apPass");
      }
      return storage.putString("apPass", password) == strlen(password);
    });
bool ready = false;

void setup() {
  Serial.begin(115200);
  if (!storage.begin("portal", false)) {
    Serial.println("ERROR: could not open settings storage");
    return;
  }
  if (storage.isKey("networks")) {
    if (storage.getBytes("networks", &networks, sizeof(networks)) != sizeof(networks) ||
        !validWifiList(networks)) {
      Serial.println("ERROR: invalid saved Wi-Fi settings");
      return;
    }
  }
  char savedPassword[65];
  const char* savedPasswordPtr = nullptr;
  if (storage.isKey("adminPass")) {
    if (!storage.getString("adminPass", savedPassword, sizeof(savedPassword))) {
      Serial.println("ERROR: could not read saved admin password");
      return;
    }
    savedPasswordPtr = savedPassword;
  }
  char savedApPassword[64];
  const char* savedApPasswordPtr = nullptr;
  if (storage.isKey("apPass")) {
    if (!storage.getString("apPass", savedApPassword, sizeof(savedApPassword))) {
      Serial.println("ERROR: could not read saved access point password");
      return;
    }
    savedApPasswordPtr = savedApPassword;
  }
  networkSettings.setSavedApPassword(savedApPasswordPtr);
  portal.reset(new admin_portal::AdminPortal(
      server, "Device settings", "Manage Wi-Fi", DEVICE_ADMIN_PASSWORD,
      [](const char* password) {
        return storage.putString("adminPass", password) == strlen(password);
      }, savedPasswordPtr));
  ready = networkSettings.begin("my-device") &&
          portal->add(networkSettings) && portal->begin();
  if (!ready) Serial.println("ERROR: could not start administration");
}

void loop() {
  if (ready) {
    portal->poll();
    networkSettings.poll();
  }
  delay(10);
}
```

Keep the server, portal, network list, network extension and any captured
handler dependencies alive while serving requests. Title, description and AP
name strings must also remain alive. Passwords are copied by their constructors.
If you provide a default admin password, provision a unique value for each
device through a secure mechanism, not a shared password committed to source
control. With no default or saved password, HTTP access remains open until the
user sets one in the portal. Load a previously saved admin password and pass it
as the final constructor argument; pass `nullptr` only when no password has
been saved. A read error must stop setup rather than fall back to the default.
The password persistence callback must return true
only after saving the replacement durably; a failure leaves the old password
active. Passwords must be 8–64 printable ASCII characters. Invalid passwords or
a missing callback cause `portal.begin()` to fail. The user can change the
password in the Admin password tab; the username is always `admin`.

The setup access point is open if its password is not supplied. To let users
set an AP password in the portal, provide a password-save callback to
`NetworkSettings` and load any previously saved value on startup. A blank saved
or default AP password means open; AP passwords must otherwise be 8–63
printable ASCII characters. Changing the password while connected to the setup
AP reconfigures it after the response is sent, so the browser must reconnect.
If the library cannot apply a saved AP password immediately, it reports the
error and retries the saved value the next time it starts the setup AP.

The network persistence callback must return true
only after durable storage succeeds; the module then updates the in-memory list.
The blocked callback prevents network mutations during competing operations,
such as firmware uploads. Status/progress callbacks can update a screen or log.
`begin` may block while trying saved networks; `poll` advances credential
verification/restoration without blocking the HTTP loop.

Normal application mode can call
`admin_portal::connectSavedNetworks(networks, timeoutMs)` after initializing
station Wi-Fi. It returns false if no enabled network connects; the caller
decides whether to enter administration/fallback AP mode.

Networks use DHCP by default; each can instead specify a static IPv4 address,
gateway, subnet mask and DNS server. Scan from the Wi-Fi tab or enter an SSID
manually. Scanning and credential verification can temporarily interrupt the
connection to the portal. A scan displays at most 64 results.

The hostname passed to `begin` is used for the admin Wi-Fi interface and mDNS
HTTP service (`hostname.local`). Optionally pass a hostname-persistence callback
as the final constructor argument; load and pass that saved hostname on the next
admin start. Names must contain 1–24 lowercase letters, digits or hyphens, with
no leading or trailing hyphen. mDNS availability depends on the client and
network; use the displayed IP address if discovery is unavailable. The module
does not set the hostname in normal application mode.

`WifiList` version 2 adds per-network IP settings. Consumers that previously
persisted a version 1 `WifiList` must detect `sizeof(WifiListV1)`, read it into
`WifiListV1`, call `migrateWifiListV1`, and persist the result only on success.
The migrated entries retain their credentials, order and enabled flags and use
DHCP. Reject malformed or unreadable data rather than overwriting it.

## Optional firmware extension

Include `firmware_settings.h`, construct `FirmwareSettings` with the server,
a callback that reports competing operations, and a callback that schedules a
reboot after the response is sent. Register it with `portal.add` before
`portal.begin`. Its `busy()` must also block other operations that cannot safely
run during an upload. An optional configuration callback can add fields to
`GET /api/firmware`. The extension supplies its own tab and uses multipart
`POST /update` (field `firmware`) and `POST /reboot`. Keep it and its callbacks
alive for the lifetime of the server. An OTA-capable partition layout is needed.

## Register project pages and APIs

Implement `PortalExtension::registerWith(PortalRegistry&)`, then call
`portal.add(extension)` before `portal.begin()`. For example:

```cpp
bool CustomSettings::registerWith(admin_portal::PortalRegistry& registry) {
  return registry.addPage("/pages/custom", kCustomPage) &&
         registry.addPage("/scripts/custom.js", kCustomScript) &&
         registry.addTab("custom", "Custom", "/pages/custom", "/scripts/custom.js") &&
         registry.addRoute("/api/custom", HTTP_GET, [this]() { sendConfig(); }) &&
         registry.addRoute("/custom", HTTP_POST, [this]() { saveConfig(); });
}
```

`kCustomPage` and `kCustomScript` are gzip-backed `PortalAsset` values. Extend
your project pre-script using `embed_assets(source, output, assets)` from
[`tools/embed_assets.py`](tools/embed_assets.py). Each asset entry is
`(symbolName, filename, contentType)`; include the generated header where you
register assets. The xm-beeper project contains an example integration.

Fragments contain HTML only, not a complete document or `<script>` elements.
The separate script registers a scoped initializer:

```js
AdminPortal.registerPage('custom', async (root, api) => {
  const form = root.querySelector('form');
  const message = root.querySelector('[role=status]');
  const config = await api.config('/api/custom');
  form.elements.value.value = config.value;
  form.addEventListener('submit', async event => {
    event.preventDefault();
    await api.submit(form, '/custom', message);
  });
});
```

Use `root.querySelector` so selectors remain scoped to the page, and keep
element IDs unique across all pages so labels target the correct inputs.
`api.request` checks HTTP errors, `api.config` parses JSON, and `api.submit`
disables the submit button and displays success/error text. Panels initialize
lazily and remain mounted across tab changes, preserving form state. Throw
initialization errors so the shell reports them and allows retry by selecting
the tab again. Tab order follows registration order.

Portal controls use compact maximum widths rather than filling the whole
panel. Wrap related fields in a `.fields` element for a responsive grid, and
use `.settings-group` to visually separate forms by purpose.

IDs allow lowercase letters, digits and hyphens. Tabs need registered GET
routes for both page and script. Duplicate tab IDs or overlapping routes
invalidate registration; check every `add` return value. The core reserves `/`,
`/portal.css`, `/portal.js`, `/api/portal/tabs`, `/pages/admin`,
`/scripts/admin.js`, `/api/admin/password`, `/api/admin/status` and tab ID
`admin`.

Base network routes are `/pages/networks`, `/scripts/networks.js`,
`GET /api/networks`, `POST /save`, `POST /wifi`, `GET /status`,
`POST /api/hostname`, `POST /api/ap-password`, and `/api/networks/scan`
(`POST` and `GET`).
The manifest at `/api/portal/tabs` supplies title, description and each tab's
`id`, `title`, `page` and `script`.

## Security

When an HTTP admin password is configured, the portal uses HTTP Basic
authentication for routes registered through `PortalRegistry`, including
firmware upload callbacks. With no configured password, those routes are open
so the owner can provision a password. Routes registered directly on
`WebServer` are not protected by the portal. HTTP does not encrypt credentials
or settings, and Basic authentication does not protect against cross-site
request forgery. Run only in explicit admin mode on a trusted, isolated
network; do not expose the portal to the internet. Admin and Wi-Fi passwords
are stored by the consumer's persistence callbacks: protect storage
appropriately, do not log secrets, and protect any default password used for
provisioning. Project extensions may grant additional capabilities, including
firmware upload.

## Host tests

With a C++11 compiler, the authentication and password-change tests can run
without an ESP32:

```powershell
g++ -std=c++11 -I tests\stubs -I src tests\admin_auth_test.cpp src\admin_portal_core.cpp -o admin_auth_test.exe
.\admin_auth_test.exe
```
