#include "AudioAdapter.h"
#include "../Config.h"

#include <chrono>
#include <iostream>
#include <tuple>

namespace bee::clock::runtime
{
namespace
{
constexpr auto kServiceName = "org.bee.Audio";
constexpr auto kObjectPath = "/org/bee/Audio";
constexpr auto kServiceInterface = "org.bee.Service";
constexpr auto kPlaybackInterface = "org.bee.Audio.Playback";
constexpr auto kControlInterface = "org.bee.Audio.Control";
constexpr auto kTimeout = std::chrono::milliseconds(1500);
} // namespace

AudioAdapter::AudioAdapter(sdbus::IConnection& connection, const StoreAdapter& store)
    : connection_(connection),
      store_(store)
{
}

bool AudioAdapter::onOwnerChanged(const std::string& newOwner)
{
    owner_ = newOwner;
    preloadedHandles_.clear();
    proxy_.reset();
    if (newOwner.empty()) {
        available_ = false;
        actualVolume_.reset();
        pendingReconcile_ = false;
        return true;
    }
    pendingReconcile_ = true;
    return false;
}

bool AudioAdapter::reconcile(std::uint8_t desiredVolume, const std::vector<std::string>& preloadSounds)
{
    pendingReconcile_ = false;
    if (owner_.empty()) {
        return false;
    }

    try {
        auto proxy = sdbus::createProxy(connection_,
                                        sdbus::ServiceName{kServiceName},
                                        sdbus::ObjectPath{kObjectPath});
        std::tuple<std::string, std::string> info;
        proxy->callMethod("Info").onInterface(kServiceInterface).withTimeout(kTimeout).storeResultsTo(info);
        if (std::get<0>(info) != "audio" || !isCompatibleServiceVersion(std::get<1>(info))) {
            std::cerr << "clock-core: incompatible audio service version: "
                      << std::get<0>(info) << " " << std::get<1>(info) << '\n';
            available_ = false;
            actualVolume_.reset();
            return true;
        }

        std::uint8_t applied = 0;
        proxy->callMethod("SetVolume")
            .onInterface(kControlInterface)
            .withTimeout(kTimeout)
            .withArguments(desiredVolume)
            .storeResultsTo(applied);

        preloadedHandles_.clear();
        for (const std::string& sound : preloadSounds) {
            if (sound.empty() || preloadedHandles_.contains(sound))
                continue;
            if (auto fd = store_.openMediaFd(sound)) {
                std::uint32_t handle = 0;
                proxy->callMethod("Preload")
                    .onInterface(kPlaybackInterface)
                    .withTimeout(kTimeout)
                    .withArguments(*fd)
                    .storeResultsTo(handle);
                preloadedHandles_[sound] = handle;
            }
        }

        proxy_ = std::move(proxy);
        available_ = true;
        actualVolume_ = applied;
        return true;
    } catch (const sdbus::Error& error) {
        std::cerr << "clock-core: audio reconcile failed: " << error.what() << '\n';
        proxy_.reset();
        preloadedHandles_.clear();
        available_ = false;
        actualVolume_.reset();
        return true;
    }
}

bool AudioAdapter::setVolume(std::uint8_t percent)
{
    if (!available_ || !proxy_) {
        return false;
    }
    try {
        std::uint8_t applied = 0;
        proxy_->callMethod("SetVolume")
            .onInterface(kControlInterface)
            .withTimeout(kTimeout)
            .withArguments(percent)
            .storeResultsTo(applied);
        actualVolume_ = applied;
        return true;
    } catch (const sdbus::Error& error) {
        std::cerr << "clock-core: SetVolume failed: " << error.what() << '\n';
        available_ = false;
        actualVolume_.reset();
        return false;
    }
}

bool AudioAdapter::play(const PlayAudio& effect)
{
    if (!available_ || !proxy_) {
        return false;
    }
    using Options = std::map<std::string, sdbus::Variant>;
    const std::string mode = effect.mode == PlayAudio::Mode::Queue ? "queue" : "concurrent";
    const Options options{
        {"mode", sdbus::Variant(mode)},
        {"gain", sdbus::Variant(1.0)},
        {"repeat", sdbus::Variant(static_cast<std::uint32_t>(effect.repetitions))},
    };
    try {
        std::uint32_t id = 0;
        const auto preloaded = preloadedHandles_.find(effect.sound);
        if (preloaded != preloadedHandles_.end()) {
            proxy_->callMethod("PlayPreloaded")
                .onInterface(kPlaybackInterface)
                .withTimeout(kTimeout)
                .withArguments(preloaded->second, options)
                .storeResultsTo(id);
        }
        else if (auto fd = store_.openMediaFd(effect.sound)) {
            proxy_->callMethod("Play")
                .onInterface(kPlaybackInterface)
                .withTimeout(kTimeout)
                .withArguments(*fd, options)
                .storeResultsTo(id);
        }
        return false; // no view state change on normal playback
    } catch (const sdbus::Error& error) {
        std::cerr << "clock-core: audio play failed: " << error.what() << '\n';
        available_ = false;
        actualVolume_.reset();
        proxy_.reset();
        preloadedHandles_.clear();
        return true; // availability changed
    }
}

void AudioAdapter::stopAll()
{
    if (!available_ || !proxy_)
        return;
    try {
        std::uint32_t stopped = 0;
        proxy_->callMethod("Stop").onInterface(kPlaybackInterface).withTimeout(kTimeout).withArguments(std::uint32_t{0}).storeResultsTo(stopped);
    } catch (const sdbus::Error& error) {
        std::cerr << "clock-core: Stop failed: " << error.what() << '\n';
    }
}

} // namespace bee::clock::runtime
