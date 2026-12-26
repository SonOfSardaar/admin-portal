#pragma once

#include <string>
#include <vector>

namespace admin_portal {

struct Tab {
  std::string id, title, page, script;
};

class PortalCatalog {
 public:
  bool addRoute(const char* path, int method) {
    if (!path || path[0] != '/') return fail("Route must be an absolute path.");
    for (const auto& route : routes_)
      if (route.path == path && (route.method == method || route.method == 0 || method == 0))
        return fail("Conflicting portal route.");
    routes_.push_back({path, method});
    return true;
  }

  bool addTab(const char* id, const char* title, const char* page, const char* script) {
    if (!id || !*id || !title || !*title || !page || page[0] != '/' ||
        !script || script[0] != '/') return fail("Invalid portal tab.");
    for (const char* c = id; *c; ++c)
      if (!((*c >= 'a' && *c <= 'z') || (*c >= '0' && *c <= '9') || *c == '-'))
        return fail("Tab IDs must contain lowercase letters, digits or hyphens.");
    for (const auto& tab : tabs_)
      if (tab.id == id) return fail("Duplicate portal tab ID.");
    tabs_.push_back({id, title, page, script});
    return true;
  }

  bool valid() const {
    if (!error_.empty() || tabs_.empty()) return false;
    for (const auto& tab : tabs_)
      if (!hasGetRoute(tab.page) || !hasGetRoute(tab.script)) return false;
    return true;
  }
  const std::vector<Tab>& tabs() const { return tabs_; }
  const std::string& error() const { return error_; }

 private:
  struct Route { std::string path; int method; };
  bool hasGetRoute(const std::string& path) const {
    for (const auto& route : routes_)
      if (route.path == path && (route.method == 1 || route.method == 0)) return true;
    return false;
  }
  bool fail(const char* error) { error_ = error; return false; }
  std::vector<Tab> tabs_;
  std::vector<Route> routes_;
  std::string error_;
};

}  // namespace admin_portal
