#include <cassert>
#include "admin_portal_core.h"

using namespace admin_portal;

int main() {
  WebServer server;
  String saved;
  bool saveSucceeds = true;
  AdminPortal portal(server, "Title", "Description", "default-password",
                     [&](const char* password) {
                       if (!saveSucceeds) return false;
                       saved = password;
                       return true;
                     });
  int requests = 0, uploads = 0;
  assert(portal.registry().addRoute("/upload", HTTP_POST, [&]() { ++requests; },
                                    [&]() { ++uploads; }));
  assert(portal.begin());
  auto upload = server.routes.at({"/upload", HTTP_POST});
  auto change = server.routes.at({"/api/admin/password", HTTP_POST}).handler;

  upload.upload();
  upload.handler();
  assert(server.status == 401 && uploads == 0 && requests == 0);
  server.username = "other";
  server.password = "default-password";
  upload.handler();
  assert(server.status == 401 && requests == 0);
  server.username = "admin";
  upload.upload();
  upload.handler();
  assert(uploads == 1 && requests == 1);

  server.arguments["currentPassword"] = "wrong-password";
  server.arguments["newPassword"] = "new-password";
  server.arguments["confirmPassword"] = "new-password";
  change();
  assert(server.status == 403 && saved.empty());
  server.arguments["currentPassword"] = "default-password";
  server.arguments["newPassword"] = "short";
  change();
  assert(server.status == 400 && saved.empty());
  server.arguments["newPassword"] = String(65, 'a');
  change();
  assert(server.status == 400 && saved.empty());
  server.arguments["newPassword"] = "new-password";
  server.arguments["confirmPassword"] = "different";
  change();
  assert(server.status == 400 && saved.empty());
  server.arguments["confirmPassword"] = "new-password";
  saveSucceeds = false;
  change();
  assert(server.status == 500 && saved.empty());
  upload.handler();
  assert(requests == 2);
  saveSucceeds = true;
  change();
  assert(server.status == 200 && saved == "new-password");
  upload.upload();
  upload.handler();
  assert(server.status == 401 && uploads == 1 && requests == 2);
  server.password = "new-password";
  upload.handler();
  assert(requests == 3);

  WebServer restarted;
  AdminPortal restored(restarted, "Title", "Description", "default-password",
                       [](const char*) { return true; }, saved.c_str());
  assert(restored.begin());
  restarted.username = "admin";
  restarted.password = "default-password";
  restarted.routes.at({"/", HTTP_GET}).handler();
  assert(restarted.status == 401);
  restarted.password = saved;
  restarted.routes.at({"/", HTTP_GET}).handler();
  assert(restarted.status == 200);

  WebServer invalidServer;
  AdminPortal invalid(invalidServer, "Title", "Description", "short",
                      [](const char*) { return true; });
  assert(!invalid.begin() && !invalidServer.started);
  WebServer missingSaveServer;
  AdminPortal missingSave(missingSaveServer, "Title", "Description", "default-password", nullptr);
  assert(!missingSave.begin() && !missingSaveServer.started);
}
