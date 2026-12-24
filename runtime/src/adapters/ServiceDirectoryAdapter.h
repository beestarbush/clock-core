#pragma once

#include <nlohmann/json.hpp>
#include <sdbus-c++/sdbus-c++.h>

namespace bee::clock::runtime
{

// Queries org.bee.Service.Info() and Health() across all attached D-Bus services
// for diagnostics and version reporting.
class ServiceDirectoryAdapter
{
  public:
    explicit ServiceDirectoryAdapter(sdbus::IConnection& connection);

    nlohmann::json collectServiceVersions() const;

  private:
    sdbus::IConnection& connection_;
};

} // namespace bee::clock::runtime
