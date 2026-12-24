#include "CommandHandler.h"
#include "Runtime.h"
#include "Serializer.h"

#include <sdbus-c++/sdbus-c++.h>

#include <algorithm>
#include <map>
#include <vector>

namespace bee::clock::runtime
{
namespace
{
[[noreturn]] void fail(const char* name, const std::string& detail)
{
    throw sdbus::Error(sdbus::Error::Name{name}, detail);
}
} // namespace

CommandHandler::CommandHandler(Runtime& runtime)
    : runtime_(runtime)
{
}

std::string CommandHandler::dispatch(const std::string& commandJson)
{
    const auto cmd = nlohmann::json::parse(commandJson, nullptr, false);
    if (!cmd.is_object() || !cmd.contains("type") || !cmd["type"].is_string()) {
        fail("org.bee.Error.InvalidArgument", "command must be a JSON object with string type");
    }
    const std::string type = cmd["type"].get<std::string>();
    const std::string correlationId = cmd.value("correlation_id", std::string{});

    if (type == "set_volume")
        return handleSetVolume(cmd, correlationId).dump();
    if (type == "set_brightness")
        return handleSetBrightness(cmd, correlationId).dump();
    if (type == "set_theme")
        return handleSetTheme(cmd, correlationId).dump();
    if (type == "start_setup" || type == "complete_setup")
        return handleSetup(type == "complete_setup", correlationId).dump();
    if (type == "set_timezone")
        return handleSetTimezone(cmd, correlationId).dump();
    if (type == "next_app" || type == "prev_app" || type == "select_app")
        return handleNavigation(type, cmd, correlationId).dump();
    if (type == "toggle_app")
        return handleToggleApp(cmd, correlationId).dump();
    if (type == "create_app")
        return handleCreateApp(cmd, correlationId).dump();
    if (type == "delete_app")
        return handleDeleteApp(cmd, correlationId).dump();
    if (type == "update_app")
        return handleUpdateApp(cmd, correlationId).dump();
    if (type == "reorder_apps")
        return handleReorderApps(cmd, correlationId).dump();
    if (type == "preview_audio")
        return handlePreviewAudio(cmd, correlationId).dump();
    if (type == "stop_audio") {
        runtime_.audio().stopAll();
        return nlohmann::json{{"ok", true}, {"correlation_id", correlationId}}.dump();
    }
    if (type == "refresh_sensors") {
        runtime_.refreshSensors();
        return nlohmann::json{{"ok", true}, {"correlation_id", correlationId}}.dump();
    }
    if (type == "refresh_health") {
        runtime_.refreshHealthAndNotifications();
        return nlohmann::json{{"ok", true}, {"correlation_id", correlationId}}.dump();
    }
    if (type == "refresh_diagnostics") {
        runtime_.refreshServiceVersions();
        return nlohmann::json{{"ok", true}, {"correlation_id", correlationId}}.dump();
    }
    if (type == "ack_notification" || type == "dismiss_notification")
        return handleNotificationAction(type, cmd, correlationId).dump();
    if (type == "step_time")
        return handleStepTime(cmd, correlationId).dump();

    fail("org.bee.Error.InvalidArgument", "unknown command type: " + type);
}

nlohmann::json CommandHandler::handleSetVolume(const nlohmann::json& cmd, const std::string& correlationId)
{
    if (!cmd.contains("volume") || !cmd["volume"].is_number_integer()) {
        fail("org.bee.Error.InvalidArgument", "volume must be an integer 0..100");
    }
    const int volume = cmd["volume"].get<int>();
    if (volume < 0 || volume > 100)
        fail("org.bee.Error.InvalidArgument", "volume must be 0..100");

    SystemSettings next = runtime_.settings();
    next.volume = static_cast<std::uint8_t>(volume);
    runtime_.saveSystemSettings(next);
    const bool applied = runtime_.audio().setVolume(next.volume);
    runtime_.emitStateChanged();
    return {{"ok", true}, {"applied", applied}, {"correlation_id", correlationId}};
}

nlohmann::json CommandHandler::handleSetBrightness(const nlohmann::json& cmd, const std::string& correlationId)
{
    if (!cmd.contains("brightness") || !cmd["brightness"].is_number_integer()) {
        fail("org.bee.Error.InvalidArgument", "brightness must be an integer 0..100");
    }
    const int brightness = cmd["brightness"].get<int>();
    if (brightness < 0 || brightness > 100)
        fail("org.bee.Error.InvalidArgument", "brightness must be 0..100");

    SystemSettings next = runtime_.settings();
    next.brightness = static_cast<std::uint8_t>(brightness);
    runtime_.saveSystemSettings(next);
    const bool applied = runtime_.backlight().setBrightness(next.brightness);
    runtime_.emitStateChanged();
    return {{"ok", true}, {"applied", applied}, {"correlation_id", correlationId}};
}

nlohmann::json CommandHandler::handleSetTheme(const nlohmann::json& cmd, const std::string& correlationId)
{
    SystemSettings next = runtime_.settings();
    auto applyColor = [&cmd](const char* key, std::string& target) {
        if (!cmd.contains(key))
            return;
        if (!cmd[key].is_string() || !isHexColor(cmd[key].get<std::string>())) {
            fail("org.bee.Error.InvalidArgument", std::string(key) + " must be #RRGGBB");
        }
        target = cmd[key].get<std::string>();
    };
    applyColor("hour_color", next.hourColor);
    applyColor("minute_color", next.minuteColor);
    applyColor("second_color", next.secondColor);
    applyColor("pendulum_bg_color", next.pendulumBackgroundColor);
    applyColor("pendulum_rod_color", next.pendulumRodColor);
    applyColor("pendulum_bob_color", next.pendulumBobColor);

    runtime_.saveSystemSettings(next);
    runtime_.emitStateChanged();
    return {{"ok", true}, {"correlation_id", correlationId}};
}

nlohmann::json CommandHandler::handleSetup(bool complete, const std::string& correlationId)
{
    SystemSettings next = runtime_.settings();
    next.setupComplete = complete;
    runtime_.saveSystemSettings(next);
    runtime_.emitStateChanged();
    return {{"ok", true}, {"setup_complete", complete}, {"correlation_id", correlationId}};
}

nlohmann::json CommandHandler::handleSetTimezone(const nlohmann::json& cmd, const std::string& correlationId)
{
    if (!cmd.contains("timezone") || !cmd["timezone"].is_string()) {
        fail("org.bee.Error.InvalidArgument", "timezone must be a string");
    }
    const std::string tz = cmd["timezone"].get<std::string>();
    if (tz.empty() || tz.size() > 64)
        fail("org.bee.Error.InvalidArgument", "invalid timezone");

    SystemSettings next = runtime_.settings();
    next.timezone = tz;
    runtime_.saveSystemSettings(next);
    runtime_.applyTimezone(tz);
    runtime_.emitStateChanged();
    return {{"ok", true}, {"timezone", tz}, {"correlation_id", correlationId}};
}

nlohmann::json CommandHandler::handleNavigation(const std::string& type, const nlohmann::json& cmd, const std::string& correlationId)
{
    NavigateWatchface nav;
    if (type == "next_app")
        nav.action = NavigateWatchface::Action::Next;
    else if (type == "prev_app")
        nav.action = NavigateWatchface::Action::Previous;
    else {
        if (!cmd.contains("id") || !cmd["id"].is_string() || cmd["id"].get<std::string>().empty()) {
            fail("org.bee.Error.InvalidArgument", "select_app requires non-empty string id");
        }
        nav.action = NavigateWatchface::Action::Select;
        nav.applicationId = cmd["id"].get<std::string>();
    }
    runtime_.reduceAndApply(nav);
    return {{"ok", true}, {"active_app", runtime_.state().activeApplicationId.value_or("")}, {"correlation_id", correlationId}};
}

nlohmann::json CommandHandler::handleToggleApp(const nlohmann::json& cmd, const std::string& correlationId)
{
    if (!cmd.contains("id") || !cmd["id"].is_string() ||
        !cmd.contains("enabled") || !cmd["enabled"].is_boolean()) {
        fail("org.bee.Error.InvalidArgument", "toggle_app requires string id and bool enabled");
    }
    const std::string id = cmd["id"].get<std::string>();
    const bool enabled = cmd["enabled"].get<bool>();

    Configuration nextConfiguration = runtime_.state().configuration;
    auto it = std::find_if(nextConfiguration.applications.begin(), nextConfiguration.applications.end(), [&id](const Application& a) {
        return a.id == id;
    });
    if (it == nextConfiguration.applications.end())
        fail("org.bee.Error.NotFound", "unknown app id: " + id);

    it->enabled = enabled;
    runtime_.store().saveApplication(*it);
    runtime_.reduceAndApply(ConfigurationChanged{std::move(nextConfiguration)});
    runtime_.emitAppChanged(id);
    runtime_.emitStateChanged();
    return {{"ok", true}, {"id", id}, {"enabled", enabled}, {"correlation_id", correlationId}};
}

nlohmann::json CommandHandler::handleCreateApp(const nlohmann::json& cmd, const std::string& correlationId)
{
    if (!cmd.contains("id") || !cmd["id"].is_string() || cmd["id"].get<std::string>().empty()) {
        fail("org.bee.Error.InvalidArgument", "create_app requires non-empty string id");
    }
    const std::string id = cmd["id"].get<std::string>();
    Configuration nextConfiguration = runtime_.state().configuration;
    for (const auto& existing : nextConfiguration.applications) {
        if (existing.id == id)
            fail("org.bee.Error.Conflict", "app id already exists: " + id);
    }

    int maxOrder = 0;
    for (const auto& existing : nextConfiguration.applications)
        maxOrder = std::max(maxOrder, existing.order);

    Application app;
    app.id = id;
    app.order = maxOrder + 1;
    app.title = id;
    applyAppJson(cmd, app, /*strictValidation=*/true);

    // Plan section 4: store the app record BEFORE publishing its id in app-order.
    runtime_.store().saveApplication(app);

    nextConfiguration.applications.push_back(app);
    std::stable_sort(nextConfiguration.applications.begin(), nextConfiguration.applications.end(), [](const Application& a, const Application& b) {
        return a.order != b.order ? a.order < b.order : a.id < b.id;
    });
    std::vector<std::string> orderedIds;
    for (const auto& item : nextConfiguration.applications)
        orderedIds.push_back(item.id);
    runtime_.store().saveAppOrder(orderedIds);

    runtime_.reduceAndApply(ConfigurationChanged{std::move(nextConfiguration)});
    runtime_.emitAppChanged(id);
    runtime_.emitStateChanged();
    return {{"ok", true}, {"id", id}, {"correlation_id", correlationId}};
}

nlohmann::json CommandHandler::handleDeleteApp(const nlohmann::json& cmd, const std::string& correlationId)
{
    if (!cmd.contains("id") || !cmd["id"].is_string()) {
        fail("org.bee.Error.InvalidArgument", "delete_app requires string id");
    }
    const std::string id = cmd["id"].get<std::string>();
    Configuration nextConfiguration = runtime_.state().configuration;
    const auto it = std::find_if(nextConfiguration.applications.begin(), nextConfiguration.applications.end(), [&id](const Application& a) {
        return a.id == id;
    });
    if (it == nextConfiguration.applications.end())
        fail("org.bee.Error.NotFound", "unknown app id: " + id);

    nextConfiguration.applications.erase(it);
    std::stable_sort(nextConfiguration.applications.begin(), nextConfiguration.applications.end(), [](const Application& a, const Application& b) {
        return a.order != b.order ? a.order < b.order : a.id < b.id;
    });
    std::vector<std::string> orderedIds;
    for (const auto& item : nextConfiguration.applications)
        orderedIds.push_back(item.id);

    // Plan section 4: remove the id from app-order BEFORE deleting the app record.
    runtime_.store().saveAppOrder(orderedIds);
    runtime_.store().deleteApplication(id);

    runtime_.reduceAndApply(ConfigurationChanged{std::move(nextConfiguration)});
    runtime_.emitStateChanged();
    return {{"ok", true}, {"id", id}, {"correlation_id", correlationId}};
}

nlohmann::json CommandHandler::handleUpdateApp(const nlohmann::json& cmd, const std::string& correlationId)
{
    if (!cmd.contains("id") || !cmd["id"].is_string()) {
        fail("org.bee.Error.InvalidArgument", "update_app requires string id");
    }
    const std::string id = cmd["id"].get<std::string>();
    Configuration nextConfiguration = runtime_.state().configuration;
    auto it = std::find_if(nextConfiguration.applications.begin(), nextConfiguration.applications.end(), [&id](const Application& a) {
        return a.id == id;
    });
    if (it == nextConfiguration.applications.end())
        fail("org.bee.Error.NotFound", "unknown app id: " + id);

    applyAppJson(cmd, *it, /*strictValidation=*/true);
    runtime_.store().saveApplication(*it);
    runtime_.reduceAndApply(ConfigurationChanged{std::move(nextConfiguration)});
    runtime_.emitAppChanged(id);
    runtime_.emitStateChanged();
    return {{"ok", true}, {"id", id}, {"correlation_id", correlationId}};
}

nlohmann::json CommandHandler::handleReorderApps(const nlohmann::json& cmd, const std::string& correlationId)
{
    if (!cmd.contains("order") || !cmd["order"].is_array()) {
        fail("org.bee.Error.InvalidArgument", "reorder_apps requires string array order");
    }
    std::vector<std::string> ids;
    std::map<std::string, int> orderMap;
    int idx = 1;
    for (const auto& entry : cmd["order"]) {
        if (!entry.is_string())
            fail("org.bee.Error.InvalidArgument", "order entries must be strings");
        const std::string id = entry.get<std::string>();
        if (orderMap.contains(id))
            fail("org.bee.Error.InvalidArgument", "duplicate id in order: " + id);
        orderMap[id] = idx++;
        ids.push_back(id);
    }

    Configuration nextConfiguration = runtime_.state().configuration;
    for (auto& app : nextConfiguration.applications) {
        if (auto it = orderMap.find(app.id); it != orderMap.end())
            app.order = it->second;
        else
            app.order = idx++;
    }
    runtime_.store().saveAppOrder(ids);
    runtime_.reduceAndApply(ConfigurationChanged{std::move(nextConfiguration)});
    runtime_.emitStateChanged();
    return {{"ok", true}, {"correlation_id", correlationId}};
}

nlohmann::json CommandHandler::handlePreviewAudio(const nlohmann::json& cmd, const std::string& correlationId)
{
    if (!cmd.contains("name") || !cmd["name"].is_string() || cmd["name"].get<std::string>().empty()) {
        fail("org.bee.Error.InvalidArgument", "preview_audio requires non-empty name");
    }
    runtime_.audio().play(PlayAudio{cmd["name"].get<std::string>(), 1, PlayAudio::Mode::Queue});
    return {{"ok", true}, {"correlation_id", correlationId}};
}

nlohmann::json CommandHandler::handleNotificationAction(const std::string& type,
                                                        const nlohmann::json& cmd,
                                                        const std::string& correlationId)
{
    if (!cmd.contains("id") || !cmd["id"].is_number_integer() || cmd["id"].get<int>() <= 0) {
        fail("org.bee.Error.InvalidArgument", "notification id must be > 0");
    }
    runtime_.manageNotification(static_cast<std::uint32_t>(cmd["id"].get<int>()),
                                type == "ack_notification" ? "Acknowledge" : "Dismiss");
    return {{"ok", true}, {"correlation_id", correlationId}};
}

nlohmann::json CommandHandler::handleStepTime(const nlohmann::json& cmd, const std::string& correlationId)
{
    if (!runtime_.config().simClock) {
        fail("org.bee.Error.PermissionDenied", "step_time is only enabled with --sim-clock");
    }
    if (!cmd.contains("utc") || !cmd["utc"].is_number_integer()) {
        fail("org.bee.Error.InvalidArgument", "step_time requires integer utc");
    }
    runtime_.applyTimeSample(TimeAdvanced{
        Timestamp{std::chrono::seconds{cmd["utc"].get<std::int64_t>()}},
        std::chrono::seconds{cmd.value("monotonic_elapsed", std::int64_t{1})},
        cmd.value("trusted", true),
        cmd.value("local_hour", 0),
        cmd.value("local_minute", 0),
        cmd.value("local_second", 0),
        cmd.value("hour_occurrence_key", std::string{}),
    });
    return {{"ok", true}, {"correlation_id", correlationId}};
}

} // namespace bee::clock::runtime
