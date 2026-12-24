#pragma once

#include "Model.h"
#include "adapters/StoreAdapter.h"

#include <nlohmann/json.hpp>

#include <cstdint>
#include <optional>
#include <string>

namespace bee::clock::runtime
{

struct ClockTimeView
{
    std::string displayTime = "--:--:--";
    std::string displayDate = "----/--/--";
    int hour = 0;
    int minute = 0;
    int second = 0;
    int year = 0;
    int month = 0;
    int day = 0;
    int dayOfWeek = 0;
};

struct SnapshotContext
{
    const State& state;
    const SystemSettings& settings;
    const ClockTimeView& time;
    std::string webappUrl;
    std::uint32_t revision = 1;
    std::uint64_t uptimeSeconds = 0;
    bool audioAvailable = false;
    std::optional<std::uint8_t> actualVolume;
    bool backlightAvailable = false;
    std::optional<std::uint8_t> actualBrightness;
    const nlohmann::json& environment;
    const nlohmann::json& notifications;
    const nlohmann::json& serviceVersions;
};

// Single source of truth for JSON serialization and validation across Runtime and StoreAdapter.
nlohmann::json serializeSystemSettings(const SystemSettings& settings);
void applySystemSettingsJson(const nlohmann::json& doc, SystemSettings& target);

nlohmann::json serializeAppSummary(const Application& app);
nlohmann::json serializeAppDetail(const Application& app);
void applyAppJson(const nlohmann::json& doc, Application& target, bool strictValidation);

std::string serializeSnapshot(const SnapshotContext& ctx);
bool isHexColor(const std::string& value);

} // namespace bee::clock::runtime
