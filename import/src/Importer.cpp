#include "Importer.h"

#include <nlohmann/json.hpp>

#include <algorithm>
#include <chrono>
#include <cstdint>
#include <fcntl.h>
#include <fstream>
#include <set>
#include <stdexcept>
#include <tuple>
#include <unistd.h>

namespace bee::clock::import_tool
{
namespace
{
constexpr auto kStoreService = "org.bee.Store";
constexpr auto kStorePath = "/org/bee/Store";
constexpr auto kFilesInterface = "org.bee.Store.Files";
constexpr auto kDataInterface = "org.bee.Store.Data";
constexpr auto kTimeout = std::chrono::milliseconds(2000);
} // namespace

ValidatedImport Importer::loadAndValidate(const std::filesystem::path& configPath,
                                          const std::filesystem::path& mediaDirectory)
{
    std::ifstream in(configPath);
    if (!in)
        throw std::runtime_error("cannot open source config: " + configPath.string());
    const nlohmann::json root = nlohmann::json::parse(in);
    if (!root.is_object())
        throw std::runtime_error("root must be a JSON object");

    ValidatedImport out;
    if (root.contains("device_id"))
        out.deviceId = root["device_id"].get<std::string>();
    if (root.contains("active_app_id"))
        out.activeAppId = root["active_app_id"].get<std::string>();

    if (!root.contains("system-configuration") || !root["system-configuration"].is_object()) {
        throw std::runtime_error("missing system-configuration object");
    }
    const auto& sys = root["system-configuration"];
    if (sys.contains("volume")) {
        out.volume = sys["volume"].get<int>();
        if (out.volume < 0 || out.volume > 100)
            throw std::runtime_error("volume out of range 0..100");
    }
    if (sys.contains("brightness")) {
        out.brightness = sys["brightness"].get<int>();
        if (out.brightness < 0 || out.brightness > 100)
            throw std::runtime_error("brightness out of range 0..100");
    }

    if (!root.contains("applications") || !root["applications"].is_array()) {
        throw std::runtime_error("missing applications array");
    }
    std::set<std::string> seenIds;
    for (const auto& obj : root["applications"]) {
        if (!obj.is_object())
            throw std::runtime_error("application entry must be an object");
        LegacyApp app;
        app.id = obj.value("id", std::string{});
        if (app.id.empty() || !seenIds.insert(app.id).second) {
            throw std::runtime_error("application id must be non-empty and unique");
        }
        app.order = obj.value("order", 0);
        app.enabled = obj.value("enabled", true);
        app.displayDuration = obj.value("display_duration", 10);
        if (app.displayDuration < 3 || app.displayDuration > 60) {
            throw std::runtime_error("display_duration must be 3..60");
        }
        out.apps.push_back(std::move(app));
    }

    std::stable_sort(out.apps.begin(), out.apps.end(), [](const LegacyApp& a, const LegacyApp& b) {
        return a.order != b.order ? a.order < b.order : a.id < b.id;
    });

    if (!mediaDirectory.empty()) {
        if (!std::filesystem::is_directory(mediaDirectory)) {
            throw std::runtime_error("source media dir does not exist: " + mediaDirectory.string());
        }
        for (const auto& item : std::filesystem::directory_iterator(mediaDirectory)) {
            if (item.is_regular_file())
                out.mediaFiles.push_back(item.path());
        }
        std::sort(out.mediaFiles.begin(), out.mediaFiles.end());
    }
    return out;
}

void Importer::commitToStore(sdbus::IConnection& connection, const ValidatedImport& data)
{
    auto store = sdbus::createProxy(connection, sdbus::ServiceName{kStoreService}, sdbus::ObjectPath{kStorePath});

    // Refuse to overwrite an existing settings/system record.
    try {
        std::tuple<std::uint64_t, std::string> existing;
        store->callMethod("Get").onInterface(kDataInterface).withTimeout(kTimeout).withArguments(std::string("settings"), std::string("system")).storeResultsTo(existing);
        throw std::runtime_error("store already contains settings/system; refusing to overwrite");
    } catch (const sdbus::Error& error) {
        if (error.getName() != "org.bee.Error.NotFound")
            throw;
    }

    for (const auto& mediaPath : data.mediaFiles) {
        const int fd = open(mediaPath.c_str(), O_RDONLY | O_CLOEXEC);
        if (fd < 0)
            throw std::runtime_error("cannot open media file: " + mediaPath.string());
        sdbus::UnixFd ufd(fd, sdbus::adopt_fd);
        std::tuple<std::string, std::uint64_t> putRes;
        store->callMethod("Put").onInterface(kFilesInterface).withTimeout(kTimeout).withArguments(std::string("media"), mediaPath.filename().string(), ufd, false).storeResultsTo(putRes);
    }

    nlohmann::json order = nlohmann::json::array();
    std::uint64_t rev = 0;
    for (const auto& app : data.apps) {
        order.push_back(app.id);
        const nlohmann::json appDoc{
            {"id", app.id},
            {"enabled", app.enabled},
            {"display_duration", app.displayDuration}};
        store->callMethod("Put").onInterface(kDataInterface).withTimeout(kTimeout).withArguments(std::string("settings"), "apps/" + app.id, appDoc.dump(), std::int64_t{0}).storeResultsTo(rev);
    }

    store->callMethod("Put").onInterface(kDataInterface).withTimeout(kTimeout).withArguments(std::string("settings"), std::string("app-order"), order.dump(), std::int64_t{0}).storeResultsTo(rev);

    const nlohmann::json deviceDoc{{"device_id", data.deviceId}, {"active_app_id", data.activeAppId}};
    store->callMethod("Put").onInterface(kDataInterface).withTimeout(kTimeout).withArguments(std::string("settings"), std::string("device"), deviceDoc.dump(), std::int64_t{0}).storeResultsTo(rev);

    const nlohmann::json sysDoc{{"volume", data.volume}, {"brightness", data.brightness}};
    store->callMethod("Put").onInterface(kDataInterface).withTimeout(kTimeout).withArguments(std::string("settings"), std::string("system"), sysDoc.dump(), std::int64_t{0}).storeResultsTo(rev);
}

} // namespace bee::clock::import_tool
