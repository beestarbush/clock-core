#include "ServiceDirectoryAdapter.h"

#include <chrono>
#include <cstdint>
#include <string>
#include <tuple>
#include <vector>

#ifndef BEE_VERSION
#define BEE_VERSION "0.0.0-unknown"
#endif

namespace bee::clock::runtime
{
namespace
{
constexpr auto kServiceInterface = "org.bee.Service";
constexpr auto kQueryTimeout = std::chrono::milliseconds(300);

struct ServiceEndpoint
{
    const char* key;
    const char* busName;
    const char* objectPath;
};

constexpr ServiceEndpoint kKnownServices[] = {
    {"store", "org.bee.Store", "/org/bee/Store"},
    {"audio", "org.bee.Audio", "/org/bee/Audio"},
    {"backlight", "org.bee.Backlight", "/org/bee/Backlight"},
    {"sensors", "org.bee.Sensors", "/org/bee/Sensors"},
    {"notification", "org.bee.Notification", "/org/bee/Notification"},
    {"health", "org.bee.Health", "/org/bee/Health"},
};
} // namespace

ServiceDirectoryAdapter::ServiceDirectoryAdapter(sdbus::IConnection& connection)
    : connection_(connection)
{
}

nlohmann::json ServiceDirectoryAdapter::collectServiceVersions() const
{
    nlohmann::json versions = nlohmann::json::object();
    versions["core"] = {{"version", BEE_VERSION}, {"status", "ok"}};

    for (const auto& endpoint : kKnownServices) {
        try {
            auto proxy = sdbus::createProxy(connection_,
                                            sdbus::ServiceName{endpoint.busName},
                                            sdbus::ObjectPath{endpoint.objectPath});

            std::tuple<std::string, std::string> info;
            proxy->callMethod("Info")
                .onInterface(kServiceInterface)
                .withTimeout(kQueryTimeout)
                .storeResultsTo(info);

            std::tuple<std::string, std::string, std::uint64_t> health;
            proxy->callMethod("Health")
                .onInterface(kServiceInterface)
                .withTimeout(kQueryTimeout)
                .storeResultsTo(health);

            const auto& [name, version] = info;
            const auto& [status, detail, since] = health;
            (void)name;
            (void)detail;
            (void)since;

            versions[endpoint.key] = {{"version", version}, {"status", status}};
        } catch (const sdbus::Error&) {
            versions[endpoint.key] = {{"version", "unavailable"}, {"status", "unavailable"}};
        }
    }

    return versions;
}

} // namespace bee::clock::runtime
