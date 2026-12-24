#include "StoreAdapter.h"
#include "../Serializer.h"
#include "FileOccurrenceStore.h"

#include <nlohmann/json.hpp>

#include <cerrno>
#include <chrono>
#include <fcntl.h>
#include <fstream>
#include <iostream>
#include <stdexcept>
#include <tuple>
#include <unistd.h>
#include <vector>

namespace bee::clock::runtime
{
namespace
{
constexpr auto kServiceName = "org.bee.Store";
constexpr auto kObjectPath = "/org/bee/Store";
constexpr auto kServiceInterface = "org.bee.Service";
constexpr auto kFilesInterface = "org.bee.Store.Files";
constexpr auto kDataInterface = "org.bee.Store.Data";
constexpr auto kTimeout = std::chrono::milliseconds(1500);
} // namespace

StoreAdapter::StoreAdapter(sdbus::IConnection& connection, const Config& config)
    : connection_(connection),
      config_(config)
{
    if (!config_.useStore) {
        return;
    }

    proxy_ = sdbus::createProxy(connection_,
                                sdbus::ServiceName{kServiceName},
                                sdbus::ObjectPath{kObjectPath});
    std::tuple<std::string, std::string> info;
    proxy_->callMethod("Info")
        .onInterface(kServiceInterface)
        .withTimeout(kTimeout)
        .storeResultsTo(info);
    if (std::get<0>(info) != "store" || !isCompatibleServiceVersion(std::get<1>(info))) {
        throw std::runtime_error("incompatible store service: " + std::get<0>(info) + " " + std::get<1>(info));
    }
}

SystemSettings StoreAdapter::loadSystemSettings(std::uint8_t defaultVolume)
{
    SystemSettings settings;
    settings.volume = defaultVolume;
    if (!config_.useStore || !proxy_) {
        return settings;
    }

    try {
        std::tuple<std::uint64_t, std::string> record;
        proxy_->callMethod("Get")
            .onInterface(kDataInterface)
            .withTimeout(kTimeout)
            .withArguments(std::string("settings"), std::string("system"))
            .storeResultsTo(record);
        systemSettingsRev_ = static_cast<std::int64_t>(std::get<0>(record));

        const auto doc = nlohmann::json::parse(std::get<1>(record), nullptr, false);
        applySystemSettingsJson(doc, settings);
    } catch (const sdbus::Error& error) {
        if (error.getName() != "org.bee.Error.NotFound") {
            throw;
        }
        systemSettingsRev_ = 0;
    }
    return settings;
}

void StoreAdapter::saveSystemSettings(const SystemSettings& settings)
{
    if (!config_.useStore) {
        return;
    }
    if (!proxy_) {
        throw sdbus::Error(sdbus::Error::Name{"org.bee.Error.Unavailable"}, "store unavailable");
    }

    const nlohmann::json doc = serializeSystemSettings(settings);
    std::uint64_t newRev = 0;
    proxy_->callMethod("Put")
        .onInterface(kDataInterface)
        .withTimeout(kTimeout)
        .withArguments(std::string("settings"), std::string("system"), doc.dump(), systemSettingsRev_)
        .storeResultsTo(newRev);
    systemSettingsRev_ = static_cast<std::int64_t>(newRev);
}

void StoreAdapter::applyPersistedApplications(std::vector<Application>& apps)
{
    if (!config_.useStore || !proxy_)
        return;

    // 1. Load authoritative app-order list if present.
    //    Only listed ids are visible; custom apps not in defaults are materialized below.
    std::vector<std::string> persistedOrder;
    bool hasPersistedOrder = false;
    try {
        std::tuple<std::uint64_t, std::string> record;
        proxy_->callMethod("Get").onInterface(kDataInterface).withTimeout(kTimeout).withArguments(std::string("settings"), std::string("app-order")).storeResultsTo(record);
        appOrderRev_ = static_cast<std::int64_t>(std::get<0>(record));
        const auto arr = nlohmann::json::parse(std::get<1>(record), nullptr, false);
        if (arr.is_array()) {
            hasPersistedOrder = true;
            for (const auto& entry : arr) {
                if (entry.is_string())
                    persistedOrder.push_back(entry.get<std::string>());
            }
        }
    } catch (const sdbus::Error& error) {
        if (error.getName() != "org.bee.Error.NotFound")
            throw;
        appOrderRev_ = 0;
    }

    if (hasPersistedOrder) {
        std::map<std::string, Application> byId;
        for (auto& app : apps)
            byId.emplace(app.id, std::move(app));

        std::vector<Application> ordered;
        int idx = 1;
        for (const auto& id : persistedOrder) {
            auto it = byId.find(id);
            if (it != byId.end()) {
                it->second.order = idx++;
                ordered.push_back(std::move(it->second));
            }
            else {
                // Materialize user-created app from settings/apps/<id>.
                Application custom;
                custom.id = id;
                custom.order = idx++;
                ordered.push_back(std::move(custom));
            }
        }
        apps = std::move(ordered);
    }

    // 2. Overlay per-app settings (enabled, display_duration, colors, type, watchface) if present.
    for (auto& app : apps) {
        try {
            std::tuple<std::uint64_t, std::string> record;
            proxy_->callMethod("Get").onInterface(kDataInterface).withTimeout(kTimeout).withArguments(std::string("settings"), "apps/" + app.id).storeResultsTo(record);
            appRevs_[app.id] = static_cast<std::int64_t>(std::get<0>(record));
            const auto doc = nlohmann::json::parse(std::get<1>(record), nullptr, false);
            applyAppJson(doc, app, /*strictValidation=*/false);
        } catch (const sdbus::Error& error) {
            if (error.getName() != "org.bee.Error.NotFound")
                throw;
            appRevs_[app.id] = 0;
        }
    }
}

void StoreAdapter::saveApplication(const Application& app)
{
    if (!config_.useStore)
        return;
    if (!proxy_)
        throw sdbus::Error(sdbus::Error::Name{"org.bee.Error.Unavailable"}, "store unavailable");

    const nlohmann::json doc = serializeAppDetail(app);
    std::uint64_t newRev = 0;
    proxy_->callMethod("Put").onInterface(kDataInterface).withTimeout(kTimeout).withArguments(std::string("settings"), "apps/" + app.id, doc.dump(), appRevs_[app.id]).storeResultsTo(newRev);
    appRevs_[app.id] = static_cast<std::int64_t>(newRev);
}

void StoreAdapter::deleteApplication(const std::string& id)
{
    if (!config_.useStore)
        return;
    if (!proxy_)
        throw sdbus::Error(sdbus::Error::Name{"org.bee.Error.Unavailable"}, "store unavailable");

    try {
        proxy_->callMethod("Delete").onInterface(kDataInterface).withTimeout(kTimeout).withArguments(std::string("settings"), "apps/" + id, std::int64_t{-1});
    } catch (const sdbus::Error& error) {
        if (error.getName() != "org.bee.Error.NotFound")
            throw;
    }
    appRevs_.erase(id);
}

void StoreAdapter::saveAppOrder(const std::vector<std::string>& orderedIds)
{
    if (!config_.useStore)
        return;
    if (!proxy_)
        throw sdbus::Error(sdbus::Error::Name{"org.bee.Error.Unavailable"}, "store unavailable");

    const nlohmann::json arr = orderedIds;
    std::uint64_t newRev = 0;
    proxy_->callMethod("Put").onInterface(kDataInterface).withTimeout(kTimeout).withArguments(std::string("settings"), std::string("app-order"), arr.dump(), appOrderRev_).storeResultsTo(newRev);
    appOrderRev_ = static_cast<std::int64_t>(newRev);
}

nlohmann::json StoreAdapter::listMedia() const
{
    nlohmann::json out = nlohmann::json::array();
    if (!config_.useStore || !proxy_)
        return out;

    using FileEntry = sdbus::Struct<std::string, std::uint64_t, std::uint64_t, std::string>;
    std::vector<FileEntry> entries;
    proxy_->callMethod("List").onInterface(kFilesInterface).withTimeout(kTimeout).withArguments(std::string("media"), std::string("")).storeResultsTo(entries);
    for (const auto& [name, size, mtime, type] : entries) {
        out.push_back({
            {"name", name},
            {"size", size},
            {"mtime", mtime},
            {"type", type},
        });
    }
    return out;
}

std::tuple<std::string, std::uint64_t> StoreAdapter::uploadMedia(const std::string& name,
                                                                 const sdbus::UnixFd& fd,
                                                                 bool overwrite) const
{
    if (!config_.useStore || !proxy_) {
        throw sdbus::Error(sdbus::Error::Name{"org.bee.Error.Unavailable"}, "store unavailable");
    }
    std::tuple<std::string, std::uint64_t> res;
    proxy_->callMethod("Put").onInterface(kFilesInterface).withTimeout(kTimeout).withArguments(std::string("media"), name, fd, overwrite).storeResultsTo(res);
    return res;
}

std::set<std::string> StoreAdapter::loadOccurrences()
{
    if (!config_.useStore) {
        return FileOccurrenceStore::load(config_.occurrenceFile);
    }

    std::set<std::string> occurrences;
    std::string after;
    for (;;) {
        std::vector<sdbus::Struct<std::string, std::uint64_t>> batch;
        proxy_->callMethod("List")
            .onInterface(kDataInterface)
            .withTimeout(kTimeout)
            .withArguments(std::string("clock-state"), std::string(""), std::uint32_t{256}, after)
            .storeResultsTo(batch);
        if (batch.empty()) {
            break;
        }
        for (const auto& item : batch) {
            occurrences.insert(std::get<0>(item));
            after = std::get<0>(item);
        }
        if (batch.size() < 256) {
            break;
        }
    }
    return occurrences;
}

bool StoreAdapter::persistOccurrence(const std::string& key)
{
    if (!config_.useStore) {
        return FileOccurrenceStore::persist(config_.occurrenceFile, key);
    }
    if (!proxy_) {
        return false;
    }
    try {
        std::uint64_t rev = 0;
        proxy_->callMethod("Put")
            .onInterface(kDataInterface)
            .withTimeout(kTimeout)
            .withArguments(std::string("clock-state"), key, std::string("1"), std::int64_t{-1})
            .storeResultsTo(rev);
        return rev > 0;
    } catch (const sdbus::Error& error) {
        std::cerr << "clock-core: Store occurrence persist failed: " << error.what() << '\n';
        return false;
    }
}

std::optional<sdbus::UnixFd> StoreAdapter::openMediaFd(const std::string& soundName) const
{
    if (soundName.empty() || soundName.find('/') != std::string::npos || soundName == "..") {
        return std::nullopt;
    }
    if (config_.useStore && proxy_) {
        try {
            sdbus::UnixFd fd;
            proxy_->callMethod("Open")
                .onInterface(kFilesInterface)
                .withTimeout(kTimeout)
                .withArguments(std::string("media"), soundName)
                .storeResultsTo(fd);
            return fd;
        } catch (const sdbus::Error& error) {
            std::cerr << "clock-core: Store.Files.Open(" << soundName << ") failed: "
                      << error.what() << '\n';
            return std::nullopt;
        }
    }
    const auto path = config_.mediaDirectory / soundName;
    const int fd = open(path.c_str(), O_RDONLY | O_CLOEXEC);
    if (fd < 0) {
        return std::nullopt;
    }
    return sdbus::UnixFd(fd, sdbus::adopt_fd);
}

} // namespace bee::clock::runtime
