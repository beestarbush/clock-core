#include "Model.h"

#include <chrono>
#include <iostream>
#include <stdexcept>
#include <string>
#include <variant>

namespace
{
using namespace bee::clock;
using namespace std::chrono;

int failures = 0;

void check(bool condition, const std::string& name)
{
    if (condition) {
        std::cout << "PASS " << name << '\n';
    }
    else {
        std::cerr << "FAIL " << name << '\n';
        ++failures;
    }
}

template <typename T>
const T* findEffect(const std::vector<Effect>& effects)
{
    for (const Effect& effect : effects) {
        if (const auto* match = std::get_if<T>(&effect)) {
            return match;
        }
    }
    return nullptr;
}

const PlayAudio* findPlaySound(const std::vector<Effect>& effects, const std::string& sound)
{
    for (const Effect& effect : effects) {
        if (const auto* playback = std::get_if<PlayAudio>(&effect);
            playback != nullptr && playback->sound == sound) {
            return playback;
        }
    }
    return nullptr;
}

Configuration baseConfiguration()
{
    Configuration configuration;
    configuration.tickSound = "tick.wav";
    configuration.tockSound = "tock.wav";
    configuration.hourlyChimeSound = "chime.wav";
    return configuration;
}

TimeAdvanced sample(int hour,
                    int minute,
                    int second,
                    std::string occurrenceKey = {})
{
    const sys_seconds utc = sys_days{2026y / December / 24} + hours{hour} + minutes{minute} + seconds{second};
    return TimeAdvanced{utc, seconds{1}, true, hour, minute, second, std::move(occurrenceKey)};
}

void testInitialWatchfaceAndRotation()
{
    Configuration configuration = baseConfiguration();
    configuration.applications = {
        {"later", 2, true, seconds{5}},
        {"disabled", 1, false, seconds{4}},
        {"first", 1, true, seconds{3}},
    };

    State state = initialState(configuration);
    check(state.activeApplicationId == "first", "initial active watchface follows configured order");

    Transition first = reduce(state, TimeAdvanced{sys_seconds{}, seconds{1}, false, 0, 0, 0, {}});
    check(first.state.activeApplicationId == "first", "first second keeps the current watchface");

    Transition rotated = reduce(first.state, TimeAdvanced{
                                                 sys_seconds{seconds{2}},
                                                 seconds{3},
                                                 false,
                                                 0,
                                                 0,
                                                 0,
                                                 {},
                                             });
    const auto* change = findEffect<ChangeWatchface>(rotated.effects);
    check(rotated.state.activeApplicationId == "later" &&
              change != nullptr && change->applicationId == "later",
          "monotonic rotation skips disabled watchfaces");

    Transition afterLongPause = reduce(rotated.state, TimeAdvanced{
                                                          sys_seconds{seconds{3}},
                                                          seconds{1000000},
                                                          false,
                                                          0,
                                                          0,
                                                          0,
                                                          {},
                                                      });
    check(afterLongPause.state.activeApplicationId.has_value(),
          "large elapsed time advances rotation without a wall-clock dependency");
}

void testUntrustedTimeAndTickTock()
{
    State state = initialState(baseConfiguration());
    const TimeAdvanced invalid{sys_seconds{}, seconds{1}, false, 99, 99, 99, {}};
    Transition unsynced = reduce(state, invalid);
    check(unsynced.effects.empty(), "untrusted time does not trigger audio");

    Transition tick = reduce(unsynced.state, sample(11, 59, 58));
    const auto* tickSound = findEffect<PlayAudio>(tick.effects);
    check(tickSound != nullptr && tickSound->sound == "tick.wav" &&
              tickSound->mode == PlayAudio::Mode::Concurrent,
          "trusted clock pulse plays the tick concurrently");

    Transition tock = reduce(tick.state, sample(11, 59, 59));
    const auto* tockSound = findEffect<PlayAudio>(tock.effects);
    check(tockSound != nullptr && tockSound->sound == "tock.wav",
          "tick sound alternates with tock sound");
}

void testTickDoesNotBackfillAfterTimeJump()
{
    State state = initialState(baseConfiguration());
    TimeAdvanced time = sample(11, 59, 58);
    time.monotonicElapsed = hours{1};
    Transition jumped = reduce(state, time);
    int playCount = 0;
    for (const Effect& effect : jumped.effects) {
        if (std::holds_alternative<PlayAudio>(effect)) {
            ++playCount;
        }
    }
    check(playCount == 1, "a long time jump emits at most one tick instead of backfilling");
}

void testHourlyChimeIsPersistedBeforePlayback()
{
    State state = initialState(baseConfiguration());
    Transition beforeNoon = reduce(state, sample(11, 59, 58));
    Transition lastSecond = reduce(beforeNoon.state, sample(11, 59, 59));
    Transition atNoon = reduce(lastSecond.state, sample(12, 0, 0, "2026-12-24T12:fold0"));
    const auto* persist = findEffect<PersistOccurrence>(atNoon.effects);
    check(persist != nullptr && persist->key == "chime/2026-12-24T12:fold0",
          "noon chime first requests durable occurrence recording");
    if (persist == nullptr) {
        return;
    }
    check(findPlaySound(atNoon.effects, "chime.wav") == nullptr,
          "no chime audio is requested before its occurrence is persisted");

    Transition persisted = reduce(atNoon.state, OccurrencePersisted{persist->key, true});
    const auto* chime = findPlaySound(persisted.effects, "chime.wav");
    check(chime != nullptr && chime->sound == "chime.wav" &&
              chime->repetitions == 12 && chime->mode == PlayAudio::Mode::Queue,
          "persisted noon chime requests one twelve-play sequence");

    Transition duplicate = reduce(persisted.state, sample(12, 0, 0, "2026-12-24T12:fold0"));
    check(findEffect<PersistOccurrence>(duplicate.effects) == nullptr,
          "duplicate sample does not schedule the same chime twice");

    Transition repeatedHour = reduce(duplicate.state, sample(12, 0, 0, "2026-12-24T12:fold1"));
    const auto* secondPersist = findEffect<PersistOccurrence>(repeatedHour.effects);
    check(secondPersist != nullptr && secondPersist->key == "chime/2026-12-24T12:fold1",
          "a repeated local hour has a distinct occurrence identity");
}

void testTriggerCatchUpAndDurability()
{
    const sys_seconds deadline = sys_days{2026y / December / 24} + hours{12};
    Configuration configuration = baseConfiguration();
    configuration.triggers.push_back(
        {"countdown", "countdown/app-1/target-12", deadline, "finish.wav", 1, CatchUp::Fire});

    State state = initialState(configuration);
    Transition due = reduce(state, TimeAdvanced{
                                       deadline,
                                       seconds{1},
                                       true,
                                       12,
                                       0,
                                       0,
                                       {},
                                   });
    const auto* persist = findEffect<PersistOccurrence>(due.effects);
    check(persist != nullptr && persist->key == "trigger/countdown/app-1/target-12",
          "due countdown requests durable occurrence recording");
    if (persist == nullptr) {
        return;
    }
    check(findPlaySound(due.effects, "finish.wav") == nullptr,
          "countdown does not play until occurrence persistence succeeds");

    Transition completed = reduce(due.state, OccurrencePersisted{persist->key, true});
    const auto* playback = findPlaySound(completed.effects, "finish.wav");
    const auto* completion = findEffect<TriggerCompleted>(completed.effects);
    check(playback != nullptr && playback->sound == "finish.wav" &&
              completion != nullptr && completion->triggerId == "countdown" && completion->played,
          "successfully persisted countdown completes and plays once");

    Transition duplicate = reduce(completed.state, TimeAdvanced{
                                                       deadline + seconds{1},
                                                       seconds{1},
                                                       true,
                                                       12,
                                                       0,
                                                       1,
                                                       {},
                                                   });
    check(findEffect<PersistOccurrence>(duplicate.effects) == nullptr,
          "recorded countdown does not fire again");

    State afterReboot = initialState(configuration, {"trigger/countdown/app-1/target-12"});
    Transition restored = reduce(afterReboot, TimeAdvanced{
                                                  deadline + seconds{5},
                                                  seconds{1},
                                                  true,
                                                  12,
                                                  0,
                                                  5,
                                                  {},
                                              });
    check(findEffect<PersistOccurrence>(restored.effects) == nullptr,
          "restored durable occurrence remains fired after model restart");
}

void testCatchUpSkipAndPersistenceFailure()
{
    const sys_seconds deadline = sys_days{2026y / December / 24} + hours{12};
    Configuration configuration = baseConfiguration();
    configuration.triggers.push_back(
        {"milestone", "milestone/app-1/first", deadline, "milestone.wav", 1, CatchUp::Skip});
    const std::string key = "trigger/milestone/app-1/first";

    State state = initialState(configuration);
    Transition overdue = reduce(state, TimeAdvanced{
                                           deadline + hours{1},
                                           seconds{1},
                                           true,
                                           13,
                                           0,
                                           0,
                                           {},
                                       });
    const auto* persist = findEffect<PersistOccurrence>(overdue.effects);
    check(persist != nullptr && findPlaySound(overdue.effects, "milestone.wav") == nullptr,
          "catch-up skip records an overdue trigger without playing it");
    if (persist == nullptr) {
        return;
    }

    Transition skipped = reduce(overdue.state, OccurrencePersisted{persist->key, true});
    const auto* completion = findEffect<TriggerCompleted>(skipped.effects);
    check(completion != nullptr && !completion->played &&
              findPlaySound(skipped.effects, "milestone.wav") == nullptr,
          "catch-up skip reports a non-playing completion after persistence");

    State fresh = initialState(configuration);
    Transition exactDeadline = reduce(fresh, TimeAdvanced{
                                                 deadline,
                                                 seconds{1},
                                                 true,
                                                 12,
                                                 0,
                                                 0,
                                                 {},
                                             });
    const auto* exactPersist = findEffect<PersistOccurrence>(exactDeadline.effects);
    if (exactPersist == nullptr) {
        check(false, "exact-deadline trigger requests durable occurrence recording");
        return;
    }
    Transition exactCompleted = reduce(exactDeadline.state, OccurrencePersisted{exactPersist->key, true});
    check(findPlaySound(exactCompleted.effects, "milestone.wav") != nullptr,
          "catch-up skip still fires a trigger first observed exactly at its deadline");

    State failing = initialState(configuration);
    Transition pending = reduce(failing, TimeAdvanced{
                                             deadline,
                                             seconds{1},
                                             true,
                                             12,
                                             0,
                                             0,
                                             {},
                                         });
    const auto* pendingPersist = findEffect<PersistOccurrence>(pending.effects);
    if (pendingPersist == nullptr) {
        check(false, "persistence failure scenario requests durable occurrence recording");
        return;
    }
    Transition failed = reduce(pending.state, OccurrencePersisted{pendingPersist->key, false});
    const auto* persistenceError = findEffect<PersistenceFailed>(failed.effects);
    check(persistenceError != nullptr && persistenceError->key == key &&
              findPlaySound(failed.effects, "milestone.wav") == nullptr,
          "failed persistence suppresses playback and surfaces an explicit failure effect");
}

void testInvalidConfigurationIsRejected()
{
    Configuration configuration;
    configuration.applications.push_back({"invalid-duration", 0, true, seconds{2}});
    bool rejected = false;
    try {
        (void)initialState(configuration);
    } catch (const std::invalid_argument&) {
        rejected = true;
    }
    check(rejected, "invalid display duration is rejected instead of silently clamped");
}

void testDurationBreakdownAndNavigation()
{
    const sys_seconds base = sys_days{2026y / December / 24} + hours{12};
    const sys_seconds future = base + days{365 + 14 + 3} + hours{4} + minutes{5} + seconds{6};
    const auto cd = computeBreakdown(base, future, AppType::Countdown);
    check(!cd.finished && cd.years == 1 && cd.weeks == 2 && cd.days == 3 &&
              cd.hours == 4 && cd.minutes == 5 && cd.seconds == 6,
          "countdown breaks down remaining time into y/w/d/h/m/s");

    const auto cdDone = computeBreakdown(future, future, AppType::Countdown);
    check(cdDone.finished && cdDone.seconds == 0 && cdDone.days == 0,
          "countdown at or past deadline reports finished=true");

    const auto elapsed = computeBreakdown(future, base, AppType::TimeElapsed);
    check(!elapsed.finished && elapsed.years == 1 && elapsed.weeks == 2 && elapsed.days == 3 &&
              elapsed.hours == 4 && elapsed.minutes == 5 && elapsed.seconds == 6,
          "time-elapsed breaks down elapsed duration accurately");

    Configuration cfg = baseConfiguration();
    cfg.applications = {
        {"analog", 1, true, seconds{10}, AppType::Clock, Watchface::AnalogClock, "Analog", std::nullopt},
        {"hidden", 2, false, seconds{10}, AppType::Countdown, Watchface::SevenSegment, "Hidden", future},
        {"countdown", 3, true, seconds{10}, AppType::Countdown, Watchface::CountdownTimer, "New Year", future},
        {"elapsed", 4, true, seconds{10}, AppType::TimeElapsed, Watchface::RoundProgressBar, "Since", base},
    };
    State state = initialState(cfg);
    check(state.activeApplicationId == "analog", "starts on first enabled app");

    auto t1 = reduce(state, NavigateWatchface{NavigateWatchface::Action::Next, {}});
    check(t1.state.activeApplicationId == "countdown" && findEffect<ChangeWatchface>(t1.effects) != nullptr,
          "Next skips disabled apps and emits ChangeWatchface");

    auto t2 = reduce(t1.state, NavigateWatchface{NavigateWatchface::Action::Previous, {}});
    check(t2.state.activeApplicationId == "analog", "Previous moves back to analog");

    auto t3 = reduce(t2.state, NavigateWatchface{NavigateWatchface::Action::Previous, {}});
    check(t3.state.activeApplicationId == "elapsed", "Previous wraps around to last enabled app");

    auto t4 = reduce(t3.state, NavigateWatchface{NavigateWatchface::Action::Select, "hidden"});
    check(t4.state.activeApplicationId == "elapsed" && t4.effects.empty(),
          "Select ignores disabled application ids");

    auto t5 = reduce(t3.state, NavigateWatchface{NavigateWatchface::Action::Select, "countdown"});
    check(t5.state.activeApplicationId == "countdown" && findEffect<ChangeWatchface>(t5.effects) != nullptr,
          "Select switches directly to an enabled application");
}
} // namespace

int main()
{
    testInitialWatchfaceAndRotation();
    testUntrustedTimeAndTickTock();
    testTickDoesNotBackfillAfterTimeJump();
    testHourlyChimeIsPersistedBeforePlayback();
    testTriggerCatchUpAndDurability();
    testCatchUpSkipAndPersistenceFailure();
    testInvalidConfigurationIsRejected();
    testDurationBreakdownAndNavigation();
    if (failures != 0) {
        std::cerr << failures << " test(s) failed\n";
        return 1;
    }
    std::cout << "All clock model tests passed\n";
    return 0;
}
