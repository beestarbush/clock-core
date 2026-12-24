#include "HealthAdapter.h"

#include <chrono>
#include <cstdint>
#include <iostream>
#include <tuple>
#include <vector>

namespace bee::clock::runtime
{
namespace
{
constexpr auto kHealthService = "org.bee.Health";
constexpr auto kHealthPath = "/org/bee/Health";
constexpr auto kHealthReadInterface = "org.bee.Health.Read";
constexpr auto kTimeout = std::chrono::milliseconds(1500);
} // namespace

HealthAdapter::HealthAdapter(sdbus::IConnection& connection)
    : connection_(connection)
{
}

std::optional<ThermalStatus> HealthAdapter::fetchCpuThermalStatus() const
{
    try {
        auto healthProxy = sdbus::createProxy(connection_,
                                              sdbus::ServiceName{kHealthService},
                                              sdbus::ObjectPath{kHealthPath});

        using WireCheck =
            sdbus::Struct<std::string, std::string, std::string, std::string, double, std::uint64_t>;
        std::tuple<std::string, std::vector<WireCheck>> snapshot;
        healthProxy->callMethod("Snapshot")
            .onInterface(kHealthReadInterface)
            .withTimeout(kTimeout)
            .storeResultsTo(snapshot);

        const auto& [overall, checks] = snapshot;
        (void)overall;

        for (const auto& [checkId, status, detail, unit, value, since] : checks) {
            (void)detail;
            (void)unit;
            (void)since;
            if (checkId == "cpu-temp") {
                return ThermalStatus{status, value};
            }
        }
    } catch (const sdbus::Error& error) {
        std::cerr << "clock-core: health query failed: " << error.what() << '\n';
    }

    return std::nullopt;
}

} // namespace bee::clock::runtime
