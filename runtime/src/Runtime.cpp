#include "Runtime.h"

#include <algorithm>
#include <cerrno>
#include <cstdio>
#include <cstdlib>
#include <ctime>
#include <iostream>
#include <poll.h>
#include <system_error>
#include <utility>

#ifndef BEE_VERSION
#define BEE_VERSION "0.0.0-unknown"
#endif

namespace bee::clock::runtime
{
namespace
{
constexpr auto kAudioServiceName = "org.bee.Audio";
constexpr auto kBacklightServiceName = "org.bee.Backlight";
constexpr auto kDbusServiceName = "org.freedesktop.DBus";
constexpr auto kDbusObjectPath = "/org/freedesktop/DBus";
constexpr auto kDbusInterface = "org.freedesktop.DBus";
constexpr auto kTimeout = std::chrono::milliseconds(1500);

std::string formatDisplayTime(int hour, int minute, int second)
{
    char buf[40];
    std::snprintf(buf, sizeof(buf), "%02d:%02d:%02d", hour, minute, second);
    return std::string(buf);
}

Configuration buildDefaultConfiguration()
{
    Configuration configuration;
    const auto nowSec = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
    configuration.applications = defaultApplications(nowSec);
    configuration.tickSound = "tick.wav";
    configuration.tockSound = "tock.wav";
    configuration.hourlyChimeSound = "chime.wav";
    return configuration;
}
} // namespace

Runtime::Runtime(sdbus::IConnection& connection, const Config& config)
    : connection_(connection),
      config_(config),
      startedAt_(static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::seconds>(
                                                std::chrono::system_clock::now().time_since_epoch())
                                                .count())),
      monotonicStart_(std::chrono::steady_clock::now()),
      store_(connection, config),
      audio_(connection, store_),
      backlight_(connection),
      sensors_(connection),
      health_(connection),
      notification_(connection),
      serviceDirectory_(connection),
      dbusServer_(*this),
      commandHandler_(*this),
      state_(initialState(buildDefaultConfiguration()))
{
    settings_ = store_.loadSystemSettings(config_.initialVolume);
    applyTimezone(settings_.timezone);
    Configuration configuration = buildDefaultConfiguration();
    store_.applyPersistedApplications(configuration.applications);
    state_ = initialState(std::move(configuration), store_.loadOccurrences());
    lastServiceVersions_ = {{"core", {{"version", BEE_VERSION}, {"status", "ok"}}}};
}

void Runtime::registerInterfaces(sdbus::IObject& object)
{
    dbusServer_.registerInterfaces(object);
}

void Runtime::startServiceWatches()
{
    dbusProxy_ = sdbus::createProxy(connection_,
                                    sdbus::ServiceName{kDbusServiceName},
                                    sdbus::ObjectPath{kDbusObjectPath});
    // Subscribe before querying existing owners so no startup race is missed.
    dbusProxy_->registerSignalHandler(
        sdbus::InterfaceName{kDbusInterface},
        sdbus::SignalName{"NameOwnerChanged"},
        [this](sdbus::Signal signal) {
            std::string name, oldOwner, newOwner;
            signal >> name >> oldOwner >> newOwner;
            if (name == kAudioServiceName && audio_.onOwnerChanged(newOwner))
                emitStateChanged();
            else if (name == kBacklightServiceName && backlight_.onOwnerChanged(newOwner))
                emitStateChanged();
        });

    const auto queryOwner = [this](const char* name, auto handler) {
        try {
            std::string owner;
            dbusProxy_->callMethod("GetNameOwner").onInterface(kDbusInterface).withTimeout(kTimeout).withArguments(std::string(name)).storeResultsTo(owner);
            if (!owner.empty())
                handler(owner);
        } catch (const sdbus::Error&) {
        }
    };
    queryOwner(kAudioServiceName, [this](const std::string& o) {
        audio_.onOwnerChanged(o);
    });
    queryOwner(kBacklightServiceName, [this](const std::string& o) {
        backlight_.onOwnerChanged(o);
    });
}

void Runtime::run()
{
    auto nextTick = std::chrono::steady_clock::now() + std::chrono::seconds(1);
    for (;;) {
        if (connection_.processPendingEvent())
            continue;
        if (audio_.needsReconcile() &&
            audio_.reconcile(settings_.volume, {state_.configuration.tickSound, state_.configuration.tockSound})) {
            emitStateChanged();
        }
        if (backlight_.needsReconcile() && backlight_.reconcile(settings_.brightness)) {
            emitStateChanged();
        }

        if (!config_.simClock) {
            const auto now = std::chrono::steady_clock::now();
            if (now >= nextTick) {
                nextTick += std::chrono::seconds(1);
                if (nextTick < now)
                    nextTick = now + std::chrono::seconds(1);
                stepWallClock();
                continue;
            }
        }

        const auto bus = connection_.getEventLoopPollData();
        int timeoutMs = bus.getPollTimeout();
        if (!config_.simClock) {
            const auto remaining = std::chrono::duration_cast<std::chrono::milliseconds>(
                                       nextTick - std::chrono::steady_clock::now())
                                       .count();
            const int tickWait = static_cast<int>(std::max<std::int64_t>(0, remaining));
            if (timeoutMs < 0 || tickWait < timeoutMs)
                timeoutMs = tickWait;
        }

        pollfd fds[2] = {{bus.fd, bus.events, 0}, {bus.eventFd, POLLIN, 0}};
        if (poll(fds, 2, timeoutMs) < 0 && errno != EINTR) {
            throw std::system_error(errno, std::generic_category(), "poll");
        }
    }
}

std::uint64_t Runtime::uptimeSeconds() const
{
    return static_cast<std::uint64_t>(std::chrono::duration_cast<std::chrono::seconds>(
                                          std::chrono::steady_clock::now() - monotonicStart_)
                                          .count());
}

std::tuple<std::uint32_t, std::string> Runtime::getState() const
{
    return {
        viewRevision_,
        serializeSnapshot(SnapshotContext{
            state_,
            settings_,
            timeView_,
            config_.webappUrl,
            viewRevision_,
            uptimeSeconds(),
            audio_.isAvailable(),
            audio_.actualVolume(),
            backlight_.isAvailable(),
            backlight_.actualBrightness(),
            lastEnvironment_,
            lastNotifications_,
            lastServiceVersions_,
        }),
    };
}

std::string Runtime::dispatch(const std::string& commandJson)
{
    return commandHandler_.dispatch(commandJson);
}

std::string Runtime::getAppJson(const std::string& id) const
{
    for (const auto& app : state_.configuration.applications) {
        if (app.id == id)
            return serializeAppDetail(app).dump();
    }
    throw sdbus::Error(sdbus::Error::Name{"org.bee.Error.NotFound"}, "unknown app id: " + id);
}

std::string Runtime::listMediaJson() const
{
    return store_.listMedia().dump();
}

std::tuple<std::string, std::uint64_t> Runtime::uploadMedia(const std::string& name, const sdbus::UnixFd& fd)
{
    auto res = store_.uploadMedia(name, fd, true);
    emitStateChanged();
    return res;
}

sdbus::UnixFd Runtime::openMedia(const std::string& name) const
{
    auto fd = store_.openMediaFd(name);
    if (!fd)
        throw sdbus::Error(sdbus::Error::Name{"org.bee.Error.NotFound"}, "media not found: " + name);
    return std::move(*fd);
}

void Runtime::saveSystemSettings(const SystemSettings& next)
{
    store_.saveSystemSettings(next);
    settings_ = next;
}

void Runtime::applyTimezone(const std::string& tz)
{
    setenv("TZ", tz.c_str(), 1);
    tzset();
}

void Runtime::reduceAndApply(const Event& event)
{
    auto transition = reduce(state_, event);
    state_ = std::move(transition.state);
    applyEffects(std::move(transition.effects));
}

void Runtime::applyEffects(std::vector<Effect> effects)
{
    bool viewChanged = false;
    for (std::size_t i = 0; i < effects.size(); ++i) {
        if (const auto* persist = std::get_if<PersistOccurrence>(&effects[i])) {
            const bool ok = store_.persistOccurrence(persist->key);
            auto next = reduce(state_, OccurrencePersisted{persist->key, ok});
            state_ = std::move(next.state);
            effects.insert(effects.end(),
                           std::make_move_iterator(next.effects.begin()),
                           std::make_move_iterator(next.effects.end()));
            viewChanged = true;
        }
        else if (const auto* play = std::get_if<PlayAudio>(&effects[i])) {
            if (audio_.play(*play))
                viewChanged = true;
        }
        else if (std::holds_alternative<ChangeWatchface>(effects[i])) {
            viewChanged = true;
        }
        else if (const auto* failed = std::get_if<PersistenceFailed>(&effects[i])) {
            std::cerr << "clock-core: persistence failed for " << failed->key << '\n';
            viewChanged = true;
        }
    }
    if (viewChanged)
        emitStateChanged();
}

void Runtime::applyTimeSample(const TimeAdvanced& time)
{
    auto transition = reduce(state_, time);
    state_ = std::move(transition.state);
    if (time.trusted) {
        timeView_.hour = time.localHour;
        timeView_.minute = time.localMinute;
        timeView_.second = time.localSecond;
        timeView_.displayTime = formatDisplayTime(time.localHour, time.localMinute, time.localSecond);
        dbusServer_.emitTimeChanged(
            static_cast<std::uint64_t>(time.utc.time_since_epoch().count()),
            uptimeSeconds(),
            timeView_.displayTime);
    }
    applyEffects(std::move(transition.effects));
}

void Runtime::stepWallClock()
{
    const auto now = std::chrono::floor<std::chrono::seconds>(std::chrono::system_clock::now());
    const std::time_t raw = std::chrono::system_clock::to_time_t(now);
    std::tm local{};
    localtime_r(&raw, &local);

    char dateBuf[32];
    std::snprintf(dateBuf, sizeof(dateBuf), "%04d-%02d-%02d", local.tm_year + 1900, local.tm_mon + 1, local.tm_mday);
    timeView_.displayDate = dateBuf;
    timeView_.year = local.tm_year + 1900;
    timeView_.month = local.tm_mon + 1;
    timeView_.day = local.tm_mday;
    timeView_.dayOfWeek = local.tm_wday == 0 ? 7 : local.tm_wday; // 1=Mon .. 7=Sun

    char keyBuf[64];
    std::snprintf(keyBuf, sizeof(keyBuf), "%04d-%02d-%02dT%02d:dst%d", timeView_.year, timeView_.month, timeView_.day, local.tm_hour, local.tm_isdst);
    applyTimeSample(TimeAdvanced{
        now,
        std::chrono::seconds{1},
        true,
        local.tm_hour,
        local.tm_min,
        local.tm_sec,
        std::string(keyBuf),
    });

    constexpr std::uint64_t kSensorPollIntervalSec = 5;
    constexpr std::uint64_t kHealthPollIntervalSec = 60;
    ++wallTickCounter_;
    if (wallTickCounter_ == 1 || wallTickCounter_ % kSensorPollIntervalSec == 0)
        refreshSensors();
    if (wallTickCounter_ == 1 || wallTickCounter_ % kHealthPollIntervalSec == 0)
        refreshHealthAndNotifications();
}

void Runtime::refreshSensors()
{
    if (auto snapshot = sensors_.fetchSnapshot()) {
        lastEnvironment_ = std::move(*snapshot);
        dbusServer_.emitEnvironmentChanged(lastEnvironment_.dump());
        emitStateChanged();
    }
}

void Runtime::refreshHealthAndNotifications()
{
    lastServiceVersions_ = serviceDirectory_.collectServiceVersions();

    if (const auto thermal = health_.fetchCpuThermalStatus()) {
        if (thermal->status == "warn" || thermal->status == "fail") {
            if (const auto id = notification_.postIncident("health",
                                                           "warning",
                                                           "CPU temperature high",
                                                           std::to_string(thermal->temperatureCelsius) + " C",
                                                           "cpu-temp")) {
                cpuTempIncidentId_ = *id;
            }
        }
        else if (thermal->status == "ok" && cpuTempIncidentId_.has_value()) {
            notification_.resolve(*cpuTempIncidentId_);
            cpuTempIncidentId_.reset();
        }
    }

    if (auto list = notification_.fetchOpenNotifications()) {
        lastNotifications_ = std::move(*list);
        emitStateChanged();
    }
}

void Runtime::refreshServiceVersions()
{
    lastServiceVersions_ = serviceDirectory_.collectServiceVersions();
    emitStateChanged();
}

void Runtime::manageNotification(std::uint32_t id, const std::string& method)
{
    notification_.manage(id, method);
    if (auto list = notification_.fetchOpenNotifications()) {
        lastNotifications_ = std::move(*list);
        emitStateChanged();
    }
}

void Runtime::emitStateChanged()
{
    ++viewRevision_;
    dbusServer_.emitStateChanged(viewRevision_);
}

void Runtime::emitAppChanged(const std::string& id)
{
    dbusServer_.emitAppChanged(id);
}

} // namespace bee::clock::runtime
