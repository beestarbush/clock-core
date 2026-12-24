#pragma once

#include "Config.h"
#include "Model.h"

#include <nlohmann/json.hpp>
#include <sdbus-c++/sdbus-c++.h>

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <set>
#include <string>
#include <tuple>
#include <vector>

namespace bee::clock::runtime
{

struct SystemSettings
{
    std::uint8_t volume = 80;
    std::uint8_t brightness = 100;
    std::string timezone = "UTC";
    bool setupComplete = true;
    std::string hourColor = "#995000";
    std::string minuteColor = "#005099";
    std::string secondColor = "#009950";
    std::string pendulumBackgroundColor = "#333333";
    std::string pendulumRodColor = "#000000";
    std::string pendulumBobColor = "#009950";
};

class StoreAdapter
{
  public:
    StoreAdapter(sdbus::IConnection& connection, const Config& config);

    SystemSettings loadSystemSettings(std::uint8_t defaultVolume);
    void saveSystemSettings(const SystemSettings& settings);

    void applyPersistedApplications(std::vector<Application>& apps);
    void saveApplication(const Application& app);
    void deleteApplication(const std::string& id);
    void saveAppOrder(const std::vector<std::string>& orderedIds);

    std::set<std::string> loadOccurrences();
    bool persistOccurrence(const std::string& key);

    nlohmann::json listMedia() const;
    std::tuple<std::string, std::uint64_t> uploadMedia(const std::string& name,
                                                       const sdbus::UnixFd& fd,
                                                       bool overwrite) const;
    std::optional<sdbus::UnixFd> openMediaFd(const std::string& soundName) const;

  private:
    sdbus::IConnection& connection_;
    Config config_;
    std::unique_ptr<sdbus::IProxy> proxy_;
    std::int64_t systemSettingsRev_ = 0;
    std::int64_t appOrderRev_ = 0;
    std::map<std::string, std::int64_t> appRevs_;
};

} // namespace bee::clock::runtime
