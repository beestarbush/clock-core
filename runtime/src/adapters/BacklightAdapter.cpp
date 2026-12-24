#include "BacklightAdapter.h"
#include "../Config.h"

#include <chrono>
#include <iostream>
#include <tuple>

namespace bee::clock::runtime
{
namespace
{
constexpr auto kServiceName = "org.bee.Backlight";
constexpr auto kObjectPath = "/org/bee/Backlight";
constexpr auto kServiceInterface = "org.bee.Service";
constexpr auto kControlInterface = "org.bee.Backlight.Control";
constexpr auto kTimeout = std::chrono::milliseconds(1500);
} // namespace

BacklightAdapter::BacklightAdapter(sdbus::IConnection& connection)
    : connection_(connection)
{
}

bool BacklightAdapter::onOwnerChanged(const std::string& newOwner)
{
    owner_ = newOwner;
    proxy_.reset();
    if (newOwner.empty()) {
        available_ = false;
        actualBrightness_.reset();
        pendingReconcile_ = false;
        return true;
    }
    pendingReconcile_ = true;
    return false;
}

bool BacklightAdapter::reconcile(std::uint8_t desiredBrightness)
{
    pendingReconcile_ = false;
    if (owner_.empty())
        return false;

    try {
        auto proxy = sdbus::createProxy(connection_,
                                        sdbus::ServiceName{kServiceName},
                                        sdbus::ObjectPath{kObjectPath});
        std::tuple<std::string, std::string> info;
        proxy->callMethod("Info").onInterface(kServiceInterface).withTimeout(kTimeout).storeResultsTo(info);
        if (std::get<0>(info) != "backlight" || !isCompatibleServiceVersion(std::get<1>(info))) {
            available_ = false;
            actualBrightness_.reset();
            return true;
        }
        std::uint8_t applied = 0;
        proxy->callMethod("SetBrightness")
            .onInterface(kControlInterface)
            .withTimeout(kTimeout)
            .withArguments(desiredBrightness)
            .storeResultsTo(applied);
        proxy_ = std::move(proxy);
        available_ = true;
        actualBrightness_ = applied;
        return true;
    } catch (const sdbus::Error& error) {
        std::cerr << "clock-core: backlight reconcile failed: " << error.what() << '\n';
        proxy_.reset();
        available_ = false;
        actualBrightness_.reset();
        return true;
    }
}

bool BacklightAdapter::setBrightness(std::uint8_t percent)
{
    if (!available_ || !proxy_)
        return false;
    try {
        std::uint8_t applied = 0;
        proxy_->callMethod("SetBrightness")
            .onInterface(kControlInterface)
            .withTimeout(kTimeout)
            .withArguments(percent)
            .storeResultsTo(applied);
        actualBrightness_ = applied;
        return true;
    } catch (const sdbus::Error& error) {
        std::cerr << "clock-core: SetBrightness failed: " << error.what() << '\n';
        available_ = false;
        actualBrightness_.reset();
        return false;
    }
}

} // namespace bee::clock::runtime
