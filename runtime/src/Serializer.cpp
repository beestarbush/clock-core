#include "Serializer.h"

#include <sdbus-c++/sdbus-c++.h>

#include <algorithm>
#include <chrono>

#ifndef BEE_VERSION
#define BEE_VERSION "0.0.0-unknown"
#endif

namespace bee::clock::runtime
{
namespace
{
[[noreturn]] void failInvalid(const std::string& detail)
{
    throw sdbus::Error(sdbus::Error::Name{"org.bee.Error.InvalidArgument"}, detail);
}
} // namespace

bool isHexColor(const std::string& value)
{
    return value.size() == 7 && value[0] == '#';
}

nlohmann::json serializeSystemSettings(const SystemSettings& settings)
{
    return {
        {"volume", settings.volume},
        {"brightness", settings.brightness},
        {"timezone", settings.timezone},
        {"setup_complete", settings.setupComplete},
        {"hour_color", settings.hourColor},
        {"minute_color", settings.minuteColor},
        {"second_color", settings.secondColor},
        {"pendulum_bg_color", settings.pendulumBackgroundColor},
        {"pendulum_rod_color", settings.pendulumRodColor},
        {"pendulum_bob_color", settings.pendulumBobColor},
    };
}

void applySystemSettingsJson(const nlohmann::json& doc, SystemSettings& target)
{
    if (!doc.is_object())
        return;
    if (doc.contains("volume") && doc["volume"].is_number_integer()) {
        const int v = doc["volume"].get<int>();
        if (v >= 0 && v <= 100)
            target.volume = static_cast<std::uint8_t>(v);
    }
    if (doc.contains("brightness") && doc["brightness"].is_number_integer()) {
        const int b = doc["brightness"].get<int>();
        if (b >= 0 && b <= 100)
            target.brightness = static_cast<std::uint8_t>(b);
    }
    if (doc.contains("timezone") && doc["timezone"].is_string()) {
        const auto tz = doc["timezone"].get<std::string>();
        if (!tz.empty())
            target.timezone = tz;
    }
    if (doc.contains("setup_complete") && doc["setup_complete"].is_boolean()) {
        target.setupComplete = doc["setup_complete"].get<bool>();
    }
    auto readColor = [&doc](const char* key, std::string& out) {
        if (doc.contains(key) && doc[key].is_string()) {
            const auto c = doc[key].get<std::string>();
            if (isHexColor(c))
                out = c;
        }
    };
    readColor("hour_color", target.hourColor);
    readColor("minute_color", target.minuteColor);
    readColor("second_color", target.secondColor);
    readColor("pendulum_bg_color", target.pendulumBackgroundColor);
    readColor("pendulum_rod_color", target.pendulumRodColor);
    readColor("pendulum_bob_color", target.pendulumBobColor);
}

nlohmann::json serializeAppSummary(const Application& app)
{
    return {
        {"id", app.id},
        {"type", toString(app.type)},
        {"watchface", toString(app.watchface)},
        {"title", app.title},
        {"order", app.order},
    };
}

nlohmann::json serializeAppDetail(const Application& app)
{
    nlohmann::json obj{
        {"id", app.id},
        {"type", toString(app.type)},
        {"watchface", toString(app.watchface)},
        {"title", app.title},
        {"enabled", app.enabled},
        {"order", app.order},
        {"display_duration", app.displayDuration.count()},
        {"background", app.background},
        {"background_opacity", app.backgroundOpacity},
        {"base_color", app.baseColor},
        {"accent_color", app.accentColor},
        {"hour_color", app.hourColor},
        {"minute_color", app.minuteColor},
        {"second_color", app.secondColor},
        {"initialized", app.initialized},
    };
    if (app.targetTime.has_value()) {
        obj["target_time"] = app.targetTime->time_since_epoch().count();
    }
    return obj;
}

void applyAppJson(const nlohmann::json& doc, Application& target, bool strictValidation)
{
    if (!doc.is_object())
        return;

    auto readColor = [&](const char* key, std::string& out) {
        if (!doc.contains(key))
            return;
        if (!doc[key].is_string() || !isHexColor(doc[key].get<std::string>())) {
            if (strictValidation)
                failInvalid(std::string(key) + " must be #RRGGBB");
            return;
        }
        out = doc[key].get<std::string>();
    };

    readColor("base_color", target.baseColor);
    readColor("accent_color", target.accentColor);
    readColor("hour_color", target.hourColor);
    readColor("minute_color", target.minuteColor);
    readColor("second_color", target.secondColor);

    if (doc.contains("enabled") && doc["enabled"].is_boolean()) {
        target.enabled = doc["enabled"].get<bool>();
    }
    if (doc.contains("initialized") && doc["initialized"].is_boolean()) {
        target.initialized = doc["initialized"].get<bool>();
    }
    if (doc.contains("title") && doc["title"].is_string() && !doc["title"].get<std::string>().empty()) {
        target.title = doc["title"].get<std::string>();
    }
    if (doc.contains("background") && doc["background"].is_string()) {
        target.background = doc["background"].get<std::string>();
    }
    if (doc.contains("background_opacity") && doc["background_opacity"].is_number()) {
        const double op = doc["background_opacity"].get<double>();
        if (op < 0.0 || op > 1.0) {
            if (strictValidation)
                failInvalid("background_opacity must be 0..1");
        }
        else
            target.backgroundOpacity = op;
    }
    if (doc.contains("display_duration") && doc["display_duration"].is_number_integer()) {
        const int dur = doc["display_duration"].get<int>();
        if (dur < 3 || dur > 60) {
            if (strictValidation)
                failInvalid("display_duration must be 3..60");
        }
        else
            target.displayDuration = Seconds{dur};
    }
    const char* typeKey = doc.contains("app_type") ? "app_type" : (doc.contains("type") ? "type" : nullptr);
    if (typeKey && doc[typeKey].is_string()) {
        const auto parsed = parseAppType(doc[typeKey].get<std::string>());
        if (!parsed) {
            if (strictValidation && std::string(typeKey) == "app_type")
                failInvalid("unknown app_type");
        }
        else
            target.type = *parsed;
    }
    if (doc.contains("target_time") && doc["target_time"].is_number_integer()) {
        target.targetTime = Timestamp{Seconds{doc["target_time"].get<std::int64_t>()}};
    }
    if (doc.contains("watchface") && doc["watchface"].is_string()) {
        const auto watchface = parseWatchface(doc["watchface"].get<std::string>());
        if (!watchface) {
            if (strictValidation)
                failInvalid("unknown watchface");
        }
        else
            target.watchface = *watchface;
    }
}

std::string serializeSnapshot(const SnapshotContext& ctx)
{
    const Application* activeApp = nullptr;
    for (const auto& app : ctx.state.configuration.applications) {
        if (ctx.state.activeApplicationId && app.id == *ctx.state.activeApplicationId) {
            activeApp = &app;
            break;
        }
    }

    nlohmann::json breakdownJson = nullptr;
    if (activeApp && activeApp->targetTime.has_value() &&
        (activeApp->type == AppType::Countdown || activeApp->type == AppType::TimeElapsed)) {
        const auto refUtc = ctx.state.lastTrustedTime.value_or(
            std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now()));
        const auto breakdown = computeBreakdown(refUtc, *activeApp->targetTime, activeApp->type);
        breakdownJson = {
            {"years", breakdown.years},
            {"weeks", breakdown.weeks},
            {"days", breakdown.days},
            {"hours", breakdown.hours},
            {"minutes", breakdown.minutes},
            {"seconds", breakdown.seconds},
            {"finished", breakdown.finished},
        };
    }

    nlohmann::json appsJson = nlohmann::json::array();
    for (const auto& app : orderedEnabledApplicationsList(ctx.state.configuration)) {
        appsJson.push_back(serializeAppSummary(app));
    }

    auto allSorted = ctx.state.configuration.applications;
    std::stable_sort(allSorted.begin(), allSorted.end(), [](const Application& a, const Application& b) {
        return a.order != b.order ? a.order < b.order : a.id < b.id;
    });
    nlohmann::json allAppsJson = nlohmann::json::array();
    for (const auto& app : allSorted)
        allAppsJson.push_back(serializeAppDetail(app));

    nlohmann::json snapshot{
        {"schema_version", 1},
        {"version", BEE_VERSION},
        {"revision", ctx.revision},
        {"active_app", ctx.state.activeApplicationId.value_or("")},
        {"active_type", activeApp ? toString(activeApp->type) : ""},
        {"active_watchface", activeApp ? toString(activeApp->watchface) : "none"},
        {"active_kind", activeApp ? toString(activeApp->type) : ""},
        {"active_title", activeApp ? activeApp->title : ""},
        {"active_background", activeApp ? activeApp->background : ""},
        {"active_background_opacity", activeApp ? activeApp->backgroundOpacity : 0.5},
        {"active_base_color", activeApp ? activeApp->baseColor : "#000000"},
        {"active_accent_color", activeApp ? activeApp->accentColor : "#ffffff"},
        {"active_hour_color", activeApp ? activeApp->hourColor : ctx.settings.hourColor},
        {"active_minute_color", activeApp ? activeApp->minuteColor : ctx.settings.minuteColor},
        {"active_second_color", activeApp ? activeApp->secondColor : ctx.settings.secondColor},
        {"active_initialized", activeApp ? activeApp->initialized : false},
        {"timezone", ctx.settings.timezone},
        {"webapp_url", ctx.webappUrl},
        {"setup_complete", ctx.settings.setupComplete},
        {"theme", {
                      {"hour_color", ctx.settings.hourColor},
                      {"minute_color", ctx.settings.minuteColor},
                      {"second_color", ctx.settings.secondColor},
                      {"pendulum_bg_color", ctx.settings.pendulumBackgroundColor},
                      {"pendulum_rod_color", ctx.settings.pendulumRodColor},
                      {"pendulum_bob_color", ctx.settings.pendulumBobColor},
                  }},
        {"local_hour", ctx.time.hour},
        {"local_minute", ctx.time.minute},
        {"local_second", ctx.time.second},
        {"local_year", ctx.time.year},
        {"local_month", ctx.time.month},
        {"local_day", ctx.time.day},
        {"local_day_of_week", ctx.time.dayOfWeek},
        {"display_date", ctx.time.displayDate},
        {"display_time", ctx.time.displayTime},
        {"volume_desired", ctx.settings.volume},
        {"volume_actual", ctx.actualVolume.has_value() ? nlohmann::json(*ctx.actualVolume) : nlohmann::json(nullptr)},
        {"audio_status", ctx.audioAvailable ? "ok" : "unavailable"},
        {"brightness_desired", ctx.settings.brightness},
        {"brightness_actual", ctx.actualBrightness.has_value() ? nlohmann::json(*ctx.actualBrightness) : nlohmann::json(nullptr)},
        {"backlight_status", ctx.backlightAvailable ? "ok" : "unavailable"},
        {"environment", ctx.environment},
        {"notifications", ctx.notifications},
        {"service_versions", ctx.serviceVersions},
        {"breakdown", breakdownJson},
        {"apps", appsJson},
        {"all_apps", allAppsJson},
        {"uptime_s", ctx.uptimeSeconds},
        {"recorded_occurrences", ctx.state.recordedOccurrences.size()},
    };
    return snapshot.dump();
}

} // namespace bee::clock::runtime
