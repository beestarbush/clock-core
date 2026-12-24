#pragma once

#include <sdbus-c++/sdbus-c++.h>

#include <cstdint>
#include <string>

namespace bee::clock::runtime
{

class Runtime;

// Owns the org.bee.Service and org.bee.Clock D-Bus vtables and signal emissions.
class DbusServer
{
  public:
    explicit DbusServer(Runtime& runtime);

    void registerInterfaces(sdbus::IObject& object);

    void emitStateChanged(std::uint32_t revision);
    void emitAppChanged(const std::string& appId);
    void emitTimeChanged(std::uint64_t timestamp, std::uint64_t uptime, const std::string& display);
    void emitEnvironmentChanged(const std::string& sampleJson);

  private:
    Runtime& runtime_;
    sdbus::IObject* object_ = nullptr;
};

} // namespace bee::clock::runtime
