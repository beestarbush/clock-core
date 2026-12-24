#pragma once

#include "Applications.h"

#include <map>
#include <optional>
#include <set>
#include <string>
#include <variant>
#include <vector>

// Pure clock state machine (no I/O, D-Bus, threads, or wall-clock reads).
// The runtime feeds Events into reduce() and executes the returned Effects.
//
// Durability invariant: one-shot triggers and hourly chimes emit PersistOccurrence
// first and only emit PlayAudio after the runtime replies with OccurrencePersisted
// (at-most-once delivery across crashes/restarts).
namespace bee::clock
{

// Policy when a trigger's deadline was already passed on the first trusted time sample.
enum class CatchUp
{
    Fire,
    Skip,
};

struct Trigger
{
    std::string id;
    std::string occurrenceKey;
    Timestamp deadline;
    std::string sound;
    unsigned int repetitions = 1;
    CatchUp catchUp = CatchUp::Skip;
};

struct Configuration
{
    std::vector<Application> applications;
    std::vector<Trigger> triggers;
    std::string tickSound;
    std::string tockSound;
    std::string hourlyChimeSound;
};

struct TimeAdvanced
{
    Timestamp utc;
    Seconds monotonicElapsed{1};
    bool trusted = true;
    int localHour = 0;
    int localMinute = 0;
    int localSecond = 0;
    std::string hourOccurrenceKey;
};

struct OccurrencePersisted
{
    std::string key;
    bool success = true;
};

struct ConfigurationChanged
{
    Configuration configuration;
};

struct NavigateWatchface
{
    enum class Action
    {
        Next,
        Previous,
        Select,
    } action = Action::Next;
    std::string applicationId;
};

using Event = std::variant<TimeAdvanced, OccurrencePersisted, ConfigurationChanged, NavigateWatchface>;

struct PlayAudio
{
    std::string sound;
    unsigned int repetitions = 1;
    enum class Mode
    {
        Concurrent,
        Queue,
    } mode = Mode::Queue;
};

struct ChangeWatchface
{
    std::string applicationId;
};

struct PersistOccurrence
{
    std::string key;
};

struct TriggerCompleted
{
    std::string triggerId;
    bool played = false;
};

struct PersistenceFailed
{
    std::string key;
};

using Effect = std::variant<PlayAudio, ChangeWatchface, PersistOccurrence, TriggerCompleted, PersistenceFailed>;

struct State
{
    Configuration configuration;
    std::optional<std::string> activeApplicationId;
    Seconds rotationElapsed{0};
    bool nextTickIsTick = true;
    std::optional<Timestamp> lastTrustedTime;
    std::set<std::string> recordedOccurrences;
    std::set<std::string> failedOccurrences;
    std::map<std::string, std::vector<Effect>> pendingOccurrences;
};

struct Transition
{
    State state;
    std::vector<Effect> effects;
};

State initialState(Configuration configuration,
                   std::set<std::string> recordedOccurrences = {});
Transition reduce(const State& state, const Event& event);
std::vector<Application> orderedEnabledApplicationsList(const Configuration& configuration);

} // namespace bee::clock
