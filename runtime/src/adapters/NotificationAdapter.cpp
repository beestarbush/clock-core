#include "NotificationAdapter.h"

#include <chrono>
#include <iostream>
#include <map>
#include <vector>

namespace bee::clock::runtime
{
namespace
{
constexpr auto kNotificationService = "org.bee.Notification";
constexpr auto kNotificationPath = "/org/bee/Notification";
constexpr auto kPostInterface = "org.bee.Notification.Post";
constexpr auto kReadInterface = "org.bee.Notification.Read";
constexpr auto kManageInterface = "org.bee.Notification.Manage";
constexpr auto kTimeout = std::chrono::milliseconds(1500);
} // namespace

NotificationAdapter::NotificationAdapter(sdbus::IConnection& connection)
    : connection_(connection)
{
}

std::optional<std::uint32_t> NotificationAdapter::postIncident(const std::string& source,
                                                               const std::string& priority,
                                                               const std::string& title,
                                                               const std::string& body,
                                                               const std::string& dedupKey) const
{
    try {
        auto proxy = sdbus::createProxy(connection_,
                                        sdbus::ServiceName{kNotificationService},
                                        sdbus::ObjectPath{kNotificationPath});

        std::map<std::string, sdbus::Variant> options{
            {"persistent", sdbus::Variant(true)},
            {"incident", sdbus::Variant(true)},
            {"dedup_key", sdbus::Variant(dedupKey)},
        };

        std::uint32_t id = 0;
        proxy->callMethod("Post")
            .onInterface(kPostInterface)
            .withTimeout(kTimeout)
            .withArguments(source, priority, title, body, options)
            .storeResultsTo(id);
        return id;
    } catch (const sdbus::Error& error) {
        std::cerr << "clock-core: notification post failed: " << error.what() << '\n';
        return std::nullopt;
    }
}

void NotificationAdapter::resolve(std::uint32_t id) const
{
    try {
        manage(id, "Resolve");
    } catch (const sdbus::Error& error) {
        std::cerr << "clock-core: notification resolve failed: " << error.what() << '\n';
    }
}

std::optional<nlohmann::json> NotificationAdapter::fetchOpenNotifications() const
{
    try {
        auto proxy = sdbus::createProxy(connection_,
                                        sdbus::ServiceName{kNotificationService},
                                        sdbus::ObjectPath{kNotificationPath});

        using WireItem = sdbus::Struct<std::uint32_t,
                                       std::string,
                                       std::string,
                                       std::string,
                                       std::string,
                                       std::string,
                                       bool,
                                       bool,
                                       bool,
                                       std::uint32_t,
                                       std::uint64_t>;
        std::vector<WireItem> items;
        proxy->callMethod("List")
            .onInterface(kReadInterface)
            .withTimeout(kTimeout)
            .withArguments(
                std::map<std::string, sdbus::Variant>{{"state", sdbus::Variant(std::string("open"))}})
            .storeResultsTo(items);

        nlohmann::json list = nlohmann::json::array();
        for (const auto& [id, source, priority, title, body, state, persistent, acknowledged, dismissed, count, updatedAt] : items) {
            (void)state;
            (void)persistent;
            (void)updatedAt;
            if (dismissed) {
                continue;
            }

            list.push_back({
                {"id", id},
                {"source", source},
                {"priority", priority},
                {"title", title},
                {"body", body},
                {"acknowledged", acknowledged},
                {"count", count},
            });
        }
        return list;
    } catch (const sdbus::Error&) {
        return std::nullopt;
    }
}

void NotificationAdapter::manage(std::uint32_t id, const std::string& method) const
{
    auto proxy = sdbus::createProxy(connection_,
                                    sdbus::ServiceName{kNotificationService},
                                    sdbus::ObjectPath{kNotificationPath});
    proxy->callMethod(method).onInterface(kManageInterface).withTimeout(kTimeout).withArguments(id);
}

} // namespace bee::clock::runtime
