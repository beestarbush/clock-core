#include "SensorsAdapter.h"

#include <chrono>
#include <cmath>
#include <cstdint>
#include <iostream>
#include <string>
#include <vector>

namespace bee::clock::runtime
{
namespace
{
constexpr auto kServiceName = "org.bee.Sensors";
constexpr auto kObjectPath = "/org/bee/Sensors";
constexpr auto kReadInterface = "org.bee.Sensors.Read";
constexpr auto kTimeout = std::chrono::milliseconds(1500);
} // namespace

SensorsAdapter::SensorsAdapter(sdbus::IConnection& connection)
    : connection_(connection)
{
}

std::optional<nlohmann::json> SensorsAdapter::fetchSnapshot() const
{
    try {
        auto proxy = sdbus::createProxy(connection_,
                                        sdbus::ServiceName{kServiceName},
                                        sdbus::ObjectPath{kObjectPath});
        std::vector<sdbus::Struct<std::string, double, std::string, std::string, std::uint64_t, std::uint64_t>> snapshot;
        proxy->callMethod("Snapshot")
            .onInterface(kReadInterface)
            .withTimeout(kTimeout)
            .storeResultsTo(snapshot);

        nlohmann::json result = nlohmann::json::object();
        for (const auto& [name, value, unit, quality, lastSuccess, sampleId] : snapshot) {
            (void)lastSuccess;
            nlohmann::json entry{
                {"unit", unit},
                {"quality", quality},
                {"sample_id", sampleId},
            };

            if (std::isfinite(value)) {
                entry["value"] = value;
            }
            else {
                entry["value"] = nullptr;
            }

            result[name] = std::move(entry);
        }
        return result;
    } catch (const sdbus::Error& error) {
        std::cerr << "clock-core: sensors refresh failed: " << error.what() << '\n';
        return std::nullopt;
    }
}

} // namespace bee::clock::runtime
