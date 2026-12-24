#pragma once

#include <sdbus-c++/sdbus-c++.h>

#include <cstdint>
#include <memory>
#include <optional>
#include <string>

namespace bee::clock::runtime
{

class BacklightAdapter
{
  public:
    explicit BacklightAdapter(sdbus::IConnection& connection);

    bool onOwnerChanged(const std::string& newOwner);
    bool needsReconcile() const
    {
        return pendingReconcile_;
    }
    bool reconcile(std::uint8_t desiredBrightness);

    bool setBrightness(std::uint8_t percent);

    bool isAvailable() const
    {
        return available_;
    }
    std::optional<std::uint8_t> actualBrightness() const
    {
        return actualBrightness_;
    }

  private:
    sdbus::IConnection& connection_;
    std::unique_ptr<sdbus::IProxy> proxy_;
    std::string owner_;
    bool available_ = false;
    bool pendingReconcile_ = false;
    std::optional<std::uint8_t> actualBrightness_;
};

} // namespace bee::clock::runtime
