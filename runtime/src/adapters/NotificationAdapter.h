#pragma once

#include <nlohmann/json.hpp>
#include <sdbus-c++/sdbus-c++.h>

#include <cstdint>
#include <optional>
#include <string>

namespace bee::clock::runtime
{

class NotificationAdapter
{
  public:
    explicit NotificationAdapter(sdbus::IConnection& connection);

    std::optional<std::uint32_t> postIncident(const std::string& source,
                                              const std::string& priority,
                                              const std::string& title,
                                              const std::string& body,
                                              const std::string& dedupKey) const;
    void resolve(std::uint32_t id) const;
    std::optional<nlohmann::json> fetchOpenNotifications() const;
    void manage(std::uint32_t id, const std::string& method) const;

  private:
    sdbus::IConnection& connection_;
};

} // namespace bee::clock::runtime
