#pragma once

#include <sdbus-c++/sdbus-c++.h>

#include <optional>
#include <string>

namespace bee::clock::runtime
{

struct ThermalStatus
{
    std::string status;
    double temperatureCelsius = 0.0;
};

class HealthAdapter
{
  public:
    explicit HealthAdapter(sdbus::IConnection& connection);

    std::optional<ThermalStatus> fetchCpuThermalStatus() const;

  private:
    sdbus::IConnection& connection_;
};

} // namespace bee::clock::runtime
