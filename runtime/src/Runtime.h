#pragma once

#include "CommandHandler.h"
#include "Config.h"
#include "DbusServer.h"
#include "Model.h"
#include "Serializer.h"
#include "adapters/AudioAdapter.h"
#include "adapters/BacklightAdapter.h"
#include "adapters/HealthAdapter.h"
#include "adapters/NotificationAdapter.h"
#include "adapters/SensorsAdapter.h"
#include "adapters/ServiceDirectoryAdapter.h"
#include "adapters/StoreAdapter.h"

#include <nlohmann/json.hpp>
#include <sdbus-c++/sdbus-c++.h>

#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <tuple>
#include <vector>

namespace bee::clock::runtime
{

// Top-level coordinator owning ClockModel state, service adapters, NameOwnerChanged watches,
// and the 1 Hz poll() loop. Delegates D-Bus vtables to DbusServer, command routing to
// CommandHandler, and JSON formatting to Serializer.
class Runtime
{
  public:
    Runtime(sdbus::IConnection& connection, const Config& config);

    void registerInterfaces(sdbus::IObject& object);
    void startServiceWatches();
    void run();

    // Queries & operations invoked by DbusServer and CommandHandler:
    std::uint64_t startedAt() const
    {
        return startedAt_;
    }
    bool isAudioAvailable() const
    {
        return audio_.isAvailable();
    }
    const Config& config() const
    {
        return config_;
    }
    const State& state() const
    {
        return state_;
    }
    const SystemSettings& settings() const
    {
        return settings_;
    }

    StoreAdapter& store()
    {
        return store_;
    }
    AudioAdapter& audio()
    {
        return audio_;
    }
    BacklightAdapter& backlight()
    {
        return backlight_;
    }

    std::tuple<std::uint32_t, std::string> getState() const;
    std::string dispatch(const std::string& commandJson);
    std::string getAppJson(const std::string& id) const;
    std::string listMediaJson() const;
    std::tuple<std::string, std::uint64_t> uploadMedia(const std::string& name, const sdbus::UnixFd& fd);
    sdbus::UnixFd openMedia(const std::string& name) const;

    void saveSystemSettings(const SystemSettings& next);
    void applyTimezone(const std::string& tz);
    void reduceAndApply(const Event& event);
    void applyTimeSample(const TimeAdvanced& time);
    void refreshSensors();
    void refreshHealthAndNotifications();
    void refreshServiceVersions();
    void manageNotification(std::uint32_t id, const std::string& method);

    void emitStateChanged();
    void emitAppChanged(const std::string& id);

  private:
    std::uint64_t uptimeSeconds() const;
    void applyEffects(std::vector<Effect> effects);
    void stepWallClock();

    sdbus::IConnection& connection_;
    Config config_;
    std::uint64_t startedAt_;
    std::chrono::steady_clock::time_point monotonicStart_;
    std::unique_ptr<sdbus::IProxy> dbusProxy_;

    StoreAdapter store_;
    AudioAdapter audio_;
    BacklightAdapter backlight_;
    SensorsAdapter sensors_;
    HealthAdapter health_;
    NotificationAdapter notification_;
    ServiceDirectoryAdapter serviceDirectory_;
    std::optional<std::uint32_t> cpuTempIncidentId_;

    DbusServer dbusServer_;
    CommandHandler commandHandler_;

    State state_;
    SystemSettings settings_;
    ClockTimeView timeView_;
    nlohmann::json lastEnvironment_ = nlohmann::json::object();
    nlohmann::json lastNotifications_ = nlohmann::json::array();
    nlohmann::json lastServiceVersions_ = nlohmann::json::object();

    std::uint32_t viewRevision_ = 1;
    std::uint64_t wallTickCounter_ = 0;
};

} // namespace bee::clock::runtime
