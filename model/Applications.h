#pragma once

#include <chrono>
#include <cstdint>
#include <optional>
#include <string>
#include <vector>

namespace bee::clock
{

using Timestamp = std::chrono::sys_seconds;
using Seconds = std::chrono::seconds;

enum class AppType
{
    Clock,
    Countdown,
    TimeElapsed,
    Environment,
    CurrentDate,
    PhotoFrame,
};

enum class Watchface
{
    None,
    AnalogClock,
    SevenSegment,
    RoundProgressBar,
    CountdownTimer,
    PhotoFrame,
    DateFrame,
    CanaryFace,
};

struct Application
{
    std::string id;
    int order = 0;
    bool enabled = true;
    Seconds displayDuration{10};
    AppType type = AppType::Clock;
    Watchface watchface = Watchface::AnalogClock;
    std::string title{};
    std::optional<Timestamp> targetTime{}; // Deadline for Countdown, origin for TimeElapsed.
    std::string background{};
    double backgroundOpacity = 0.5;
    std::string baseColor = "#000000";
    std::string accentColor = "#ffffff";
    std::string hourColor = "#995000";
    std::string minuteColor = "#005099";
    std::string secondColor = "#009950";
    bool initialized = true;
};

struct DurationBreakdown
{
    std::int64_t years = 0;
    std::int64_t weeks = 0;
    std::int64_t days = 0;
    int hours = 0;
    int minutes = 0;
    int seconds = 0;
    bool finished = false;
};

std::string toString(AppType type);
std::string toString(Watchface watchface);
std::optional<AppType> parseAppType(const std::string& value);
std::optional<Watchface> parseWatchface(const std::string& value);

DurationBreakdown computeBreakdown(Timestamp now, Timestamp target, AppType type);

// Typed factory helpers for each clock application kind.
Application makeClockApp(std::string id, int order, std::string title, std::string background = {}, double opacity = 0.45);
Application makeCountdownApp(std::string id, int order, Watchface watchface, std::string title, Timestamp deadline, std::string accentColor = "#bbbbbb");
Application makeTimeElapsedApp(std::string id, int order, Watchface watchface, std::string title, Timestamp origin, std::string baseColor = "#009950");
Application makeEnvironmentApp(std::string id, int order, std::string title);
Application makeDateFrameApp(std::string id, int order, std::string title);
Application makePhotoFrameApp(std::string id, int order, std::string title, std::string background, double opacity = 0.9);

// Default application lineup for a fresh clock configuration.
std::vector<Application> defaultApplications(Timestamp referenceUtc);

} // namespace bee::clock
