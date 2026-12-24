#pragma once

#include <nlohmann/json.hpp>
#include <sdbus-c++/sdbus-c++.h>

#include <optional>

namespace bee::clock::runtime
{

class SensorsAdapter
{
  public:
    explicit SensorsAdapter(sdbus::IConnection& connection);

    std::optional<nlohmann::json> fetchSnapshot() const;

  private:
    sdbus::IConnection& connection_;
};

} // namespace bee::clock::runtime
