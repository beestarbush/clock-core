#include "Applications.h"

#include <utility>

namespace bee::clock
{

std::string toString(AppType type)
{
    switch (type) {
    case AppType::Clock:
        return "clock";
    case AppType::Countdown:
        return "countdown";
    case AppType::TimeElapsed:
        return "time-elapsed";
    case AppType::Environment:
        return "environment";
    case AppType::CurrentDate:
        return "current-date";
    case AppType::PhotoFrame:
        return "photo-frame";
    }
    return "clock";
}

std::string toString(Watchface watchface)
{
    switch (watchface) {
    case Watchface::None:
        return "none";
    case Watchface::AnalogClock:
        return "analog-clock";
    case Watchface::SevenSegment:
        return "seven-segment";
    case Watchface::RoundProgressBar:
        return "round-progress-bar";
    case Watchface::CountdownTimer:
        return "countdown-timer";
    case Watchface::PhotoFrame:
        return "photo-frame";
    case Watchface::DateFrame:
        return "date-frame";
    case Watchface::CanaryFace:
        return "canary-face";
    }
    return "none";
}

std::optional<AppType> parseAppType(const std::string& value)
{
    if (value == "clock")
        return AppType::Clock;
    if (value == "countdown")
        return AppType::Countdown;
    if (value == "time-elapsed")
        return AppType::TimeElapsed;
    if (value == "environment")
        return AppType::Environment;
    if (value == "current-date")
        return AppType::CurrentDate;
    if (value == "photo-frame")
        return AppType::PhotoFrame;
    return std::nullopt;
}

std::optional<Watchface> parseWatchface(const std::string& value)
{
    if (value == "none")
        return Watchface::None;
    if (value == "analog-clock")
        return Watchface::AnalogClock;
    if (value == "seven-segment")
        return Watchface::SevenSegment;
    if (value == "round-progress-bar")
        return Watchface::RoundProgressBar;
    if (value == "countdown-timer")
        return Watchface::CountdownTimer;
    if (value == "photo-frame")
        return Watchface::PhotoFrame;
    if (value == "date-frame")
        return Watchface::DateFrame;
    if (value == "canary-face")
        return Watchface::CanaryFace;
    return std::nullopt;
}

DurationBreakdown computeBreakdown(Timestamp now, Timestamp target, AppType type)
{
    DurationBreakdown out;
    std::int64_t totalSeconds = 0;
    if (type == AppType::Countdown) {
        totalSeconds = std::chrono::duration_cast<Seconds>(target - now).count();
        if (totalSeconds <= 0) {
            out.finished = true;
            return out;
        }
    }
    else if (type == AppType::TimeElapsed) {
        totalSeconds = std::chrono::duration_cast<Seconds>(now - target).count();
        if (totalSeconds <= 0)
            return out;
    }
    else {
        return out;
    }

    constexpr std::int64_t secPerMin = 60;
    constexpr std::int64_t secPerHour = 3600;
    constexpr std::int64_t secPerDay = 86400;
    constexpr std::int64_t secPerWeek = 7 * secPerDay;
    constexpr std::int64_t secPerYear = 365 * secPerDay;

    out.years = totalSeconds / secPerYear;
    totalSeconds %= secPerYear;
    out.weeks = totalSeconds / secPerWeek;
    totalSeconds %= secPerWeek;
    out.days = totalSeconds / secPerDay;
    totalSeconds %= secPerDay;
    out.hours = static_cast<int>(totalSeconds / secPerHour);
    totalSeconds %= secPerHour;
    out.minutes = static_cast<int>(totalSeconds / secPerMin);
    out.seconds = static_cast<int>(totalSeconds % secPerMin);
    return out;
}

Application makeClockApp(std::string id, int order, std::string title, std::string background, double opacity)
{
    return Application{
        std::move(id),
        order,
        true,
        Seconds{10},
        AppType::Clock,
        Watchface::AnalogClock,
        std::move(title),
        std::nullopt,
        std::move(background),
        opacity,
        "#000000",
        "#ffffff",
        "#995000",
        "#005099",
        "#009950",
        true,
    };
}

Application makeCountdownApp(std::string id, int order, Watchface watchface, std::string title, Timestamp deadline, std::string accentColor)
{
    return Application{
        std::move(id),
        order,
        true,
        Seconds{10},
        AppType::Countdown,
        watchface,
        std::move(title),
        deadline,
        {},
        0.4,
        "#000000",
        std::move(accentColor),
        "#995000",
        "#005099",
        "#009950",
        true,
    };
}

Application makeTimeElapsedApp(std::string id, int order, Watchface watchface, std::string title, Timestamp origin, std::string baseColor)
{
    return Application{
        std::move(id),
        order,
        true,
        Seconds{10},
        AppType::TimeElapsed,
        watchface,
        std::move(title),
        origin,
        {},
        0.4,
        std::move(baseColor),
        "#ffffff",
        "#995000",
        "#005099",
        "#009950",
        true,
    };
}

Application makeEnvironmentApp(std::string id, int order, std::string title)
{
    return Application{
        std::move(id),
        order,
        true,
        Seconds{10},
        AppType::Environment,
        Watchface::CanaryFace,
        std::move(title),
        std::nullopt,
        {},
        0.4,
        "#000000",
        "#ffffff",
        "#995000",
        "#005099",
        "#009950",
        true,
    };
}

Application makeDateFrameApp(std::string id, int order, std::string title)
{
    return Application{
        std::move(id),
        order,
        true,
        Seconds{10},
        AppType::CurrentDate,
        Watchface::DateFrame,
        std::move(title),
        std::nullopt,
        {},
        0.4,
        "#000000",
        "#ffffff",
        "#995000",
        "#005099",
        "#009950",
        true,
    };
}

Application makePhotoFrameApp(std::string id, int order, std::string title, std::string background, double opacity)
{
    return Application{
        std::move(id),
        order,
        true,
        Seconds{10},
        AppType::PhotoFrame,
        Watchface::PhotoFrame,
        std::move(title),
        std::nullopt,
        std::move(background),
        opacity,
        "#000000",
        "#ffffff",
        "#995000",
        "#005099",
        "#009950",
        true,
    };
}

std::vector<Application> defaultApplications(Timestamp referenceUtc)
{
    using namespace std::chrono;
    const auto ymd = year_month_day{floor<days>(referenceUtc)};
    const sys_seconds nextNewYear = sys_days{(ymd.year() + years{1}) / January / 1};
    const sys_seconds projectStart = sys_days{2025y / January / 1};

    return {
        makeClockApp("clock-analog", 1, "Analog Clock", "default.gif", 0.45),
        makeCountdownApp("clock-digital", 2, Watchface::SevenSegment, "New Year (7-Seg)", nextNewYear, "#009950"),
        makeCountdownApp("countdown-newyear", 3, Watchface::CountdownTimer, "New Year Countdown", nextNewYear, "#bbbbbb"),
        makeTimeElapsedApp("elapsed-project", 4, Watchface::RoundProgressBar, "Project Clock Age", projectStart, "#009950"),
        makeEnvironmentApp("environment", 5, "Room Environment"),
        makeDateFrameApp("date-frame", 6, "Current Date"),
        makePhotoFrameApp("photo-frame", 7, "Photo Frame", "default.gif", 0.9),
    };
}

} // namespace bee::clock
