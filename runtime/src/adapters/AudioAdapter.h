#pragma once

#include "Model.h"
#include "StoreAdapter.h"

#include <sdbus-c++/sdbus-c++.h>

#include <cstdint>
#include <map>
#include <memory>
#include <optional>
#include <string>
#include <vector>

namespace bee::clock::runtime
{

class AudioAdapter
{
  public:
    AudioAdapter(sdbus::IConnection& connection, const StoreAdapter& store);

    // Returns true if state changed and callers should emit StateChanged.
    bool onOwnerChanged(const std::string& newOwner);
    bool needsReconcile() const
    {
        return pendingReconcile_;
    }
    bool reconcile(std::uint8_t desiredVolume, const std::vector<std::string>& preloadSounds);

    bool setVolume(std::uint8_t percent);
    bool play(const PlayAudio& effect);
    void stopAll();

    bool isAvailable() const
    {
        return available_;
    }
    std::optional<std::uint8_t> actualVolume() const
    {
        return actualVolume_;
    }

  private:
    sdbus::IConnection& connection_;
    const StoreAdapter& store_;
    std::unique_ptr<sdbus::IProxy> proxy_;
    std::string owner_;
    bool available_ = false;
    bool pendingReconcile_ = false;
    std::optional<std::uint8_t> actualVolume_;
    std::map<std::string, std::uint32_t> preloadedHandles_;
};

} // namespace bee::clock::runtime
