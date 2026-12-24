#include "Model.h"

#include <algorithm>
#include <cstddef>
#include <iterator>
#include <stdexcept>
#include <type_traits>
#include <utility>

namespace bee::clock
{
namespace
{
std::vector<const Application*> orderedEnabledApplications(const Configuration& configuration)
{
    std::vector<const Application*> applications;
    for (const Application& application : configuration.applications) {
        if (application.enabled) {
            applications.push_back(&application);
        }
    }

    std::stable_sort(applications.begin(), applications.end(), [](const Application* left, const Application* right) {
        if (left->order != right->order) {
            return left->order < right->order;
        }
        return left->id < right->id;
    });
    return applications;
}

void validateConfiguration(const Configuration& configuration)
{
    std::set<std::string> applicationIds;
    for (const Application& application : configuration.applications) {
        if (application.id.empty() || !applicationIds.insert(application.id).second) {
            throw std::invalid_argument("application ids must be non-empty and unique");
        }
        if (application.displayDuration < Seconds{3} || application.displayDuration > Seconds{60}) {
            throw std::invalid_argument("application display duration must be between 3 and 60 seconds");
        }
    }

    std::set<std::string> triggerIds;
    std::set<std::string> occurrenceKeys;
    for (const Trigger& trigger : configuration.triggers) {
        if (trigger.id.empty() || !triggerIds.insert(trigger.id).second || trigger.occurrenceKey.empty() ||
            !occurrenceKeys.insert(trigger.occurrenceKey).second) {
            throw std::invalid_argument("trigger ids and occurrence keys must be non-empty and unique");
        }
        if (trigger.repetitions == 0) {
            throw std::invalid_argument("trigger repetitions must be greater than zero");
        }
    }
}

void configure(State& state, Configuration configuration, std::vector<Effect>& effects)
{
    validateConfiguration(configuration);
    state.configuration = std::move(configuration);

    const auto applications = orderedEnabledApplications(state.configuration);
    const auto active = std::find_if(applications.begin(), applications.end(), [&state](const Application* application) {
        return state.activeApplicationId && application->id == *state.activeApplicationId;
    });

    if (applications.empty()) {
        state.activeApplicationId.reset();
        state.rotationElapsed = Seconds{0};
        return;
    }

    if (active == applications.end()) {
        state.activeApplicationId = applications.front()->id;
        state.rotationElapsed = Seconds{0};
        effects.emplace_back(ChangeWatchface{*state.activeApplicationId});
        return;
    }

    const Seconds duration = (*active)->displayDuration;
    if (state.rotationElapsed >= duration) {
        state.rotationElapsed = Seconds{duration.count() - 1};
    }
}

void advanceRotation(State& state, Seconds elapsed, std::vector<Effect>& effects)
{
    if (elapsed <= Seconds{0}) {
        return;
    }

    const auto applications = orderedEnabledApplications(state.configuration);
    if (applications.empty()) {
        state.activeApplicationId.reset();
        state.rotationElapsed = Seconds{0};
        return;
    }

    auto active = std::find_if(applications.begin(), applications.end(), [&state](const Application* application) {
        return state.activeApplicationId && application->id == *state.activeApplicationId;
    });
    if (active == applications.end()) {
        state.activeApplicationId = applications.front()->id;
        state.rotationElapsed = Seconds{0};
        active = applications.begin();
        effects.emplace_back(ChangeWatchface{*state.activeApplicationId});
    }

    const std::size_t startingIndex = static_cast<std::size_t>(std::distance(applications.begin(), active));
    std::size_t activeIndex = startingIndex;
    Seconds remaining = state.rotationElapsed + elapsed;
    std::size_t transitions = 0;

    while (remaining >= applications[activeIndex]->displayDuration) {
        remaining -= applications[activeIndex]->displayDuration;
        activeIndex = (activeIndex + 1) % applications.size();
        ++transitions;

        if (activeIndex == startingIndex && transitions >= applications.size()) {
            Seconds cycleDuration{0};
            for (const Application* application : applications) {
                cycleDuration += application->displayDuration;
            }
            if (cycleDuration > Seconds{0}) {
                remaining %= cycleDuration;
            }
            transitions = 0;
        }
    }

    state.activeApplicationId = applications[activeIndex]->id;
    state.rotationElapsed = remaining;
    if (activeIndex != startingIndex) {
        effects.emplace_back(ChangeWatchface{*state.activeApplicationId});
    }
}

void requestOccurrence(State& state,
                       std::string key,
                       std::string triggerId,
                       std::string sound,
                       unsigned int repetitions,
                       bool shouldPlay,
                       std::vector<Effect>& effects)
{
    if (state.recordedOccurrences.contains(key) ||
        state.failedOccurrences.contains(key) ||
        state.pendingOccurrences.contains(key)) {
        return;
    }

    std::vector<Effect> completionEffects;
    if (!triggerId.empty()) {
        completionEffects.emplace_back(TriggerCompleted{triggerId, shouldPlay});
    }
    if (shouldPlay && !sound.empty()) {
        completionEffects.emplace_back(PlayAudio{std::move(sound), repetitions, PlayAudio::Mode::Queue});
    }

    state.pendingOccurrences.emplace(key, std::move(completionEffects));
    effects.emplace_back(PersistOccurrence{std::move(key)});
}

void applyTime(State& state, const TimeAdvanced& time, std::vector<Effect>& effects)
{
    advanceRotation(state, time.monotonicElapsed, effects);

    if (!time.trusted) {
        return;
    }
    if (time.localHour < 0 || time.localHour > 23 ||
        time.localMinute < 0 || time.localMinute > 59 ||
        time.localSecond < 0 || time.localSecond > 59) {
        throw std::invalid_argument("local time fields are out of range");
    }

    const std::string& tickSound = state.nextTickIsTick
                                       ? state.configuration.tickSound
                                       : state.configuration.tockSound;
    if (!tickSound.empty()) {
        effects.emplace_back(PlayAudio{tickSound, 1, PlayAudio::Mode::Concurrent});
    }
    state.nextTickIsTick = !state.nextTickIsTick;

    if (time.localMinute == 0 && time.localSecond == 0 && !time.hourOccurrenceKey.empty()) {
        const unsigned int hour = static_cast<unsigned int>(time.localHour % 12 == 0 ? 12 : time.localHour % 12);
        requestOccurrence(state,
                          "chime/" + time.hourOccurrenceKey,
                          {},
                          state.configuration.hourlyChimeSound,
                          hour,
                          true,
                          effects);
    }

    const bool firstTrustedSample = !state.lastTrustedTime.has_value();
    for (const Trigger& trigger : state.configuration.triggers) {
        if (time.utc < trigger.deadline) {
            continue;
        }

        const bool crossedDeadline = state.lastTrustedTime &&
                                     *state.lastTrustedTime <= trigger.deadline &&
                                     time.utc >= trigger.deadline;
        const bool dueOnFirstSample = firstTrustedSample && time.utc == trigger.deadline;
        const bool overdueOnFirstSample = firstTrustedSample && time.utc > trigger.deadline;
        const bool catchUp = overdueOnFirstSample && trigger.catchUp == CatchUp::Fire;
        const bool shouldPlay = crossedDeadline || dueOnFirstSample || catchUp;
        requestOccurrence(state,
                          "trigger/" + trigger.occurrenceKey,
                          trigger.id,
                          trigger.sound,
                          trigger.repetitions,
                          shouldPlay,
                          effects);
    }

    state.lastTrustedTime = time.utc;
}

void applyPersisted(State& state, const OccurrencePersisted& persisted, std::vector<Effect>& effects)
{
    const auto pending = state.pendingOccurrences.find(persisted.key);
    if (pending == state.pendingOccurrences.end()) {
        return;
    }

    std::vector<Effect> completionEffects = std::move(pending->second);
    state.pendingOccurrences.erase(pending);
    if (!persisted.success) {
        state.failedOccurrences.insert(persisted.key);
        effects.emplace_back(PersistenceFailed{persisted.key});
        return;
    }

    state.recordedOccurrences.insert(persisted.key);
    effects.insert(effects.end(),
                   std::make_move_iterator(completionEffects.begin()),
                   std::make_move_iterator(completionEffects.end()));
}

void applyNavigation(State& state, const NavigateWatchface& nav, std::vector<Effect>& effects)
{
    const auto applications = orderedEnabledApplications(state.configuration);
    if (applications.empty()) {
        return;
    }

    auto active = std::find_if(applications.begin(), applications.end(), [&state](const Application* app) {
        return state.activeApplicationId && app->id == *state.activeApplicationId;
    });
    std::size_t currentIndex = active == applications.end()
                                   ? 0
                                   : static_cast<std::size_t>(std::distance(applications.begin(), active));
    std::size_t nextIndex = currentIndex;

    if (nav.action == NavigateWatchface::Action::Next) {
        nextIndex = (currentIndex + 1) % applications.size();
    }
    else if (nav.action == NavigateWatchface::Action::Previous) {
        nextIndex = (currentIndex + applications.size() - 1) % applications.size();
    }
    else if (nav.action == NavigateWatchface::Action::Select) {
        const auto target = std::find_if(applications.begin(), applications.end(), [&nav](const Application* app) {
            return app->id == nav.applicationId;
        });
        if (target == applications.end()) {
            return;
        }
        nextIndex = static_cast<std::size_t>(std::distance(applications.begin(), target));
    }

    const std::string& nextId = applications[nextIndex]->id;
    const bool changed = !state.activeApplicationId || *state.activeApplicationId != nextId;
    state.activeApplicationId = nextId;
    state.rotationElapsed = Seconds{0};
    if (changed) {
        effects.emplace_back(ChangeWatchface{nextId});
    }
}
} // namespace

std::vector<Application> orderedEnabledApplicationsList(const Configuration& configuration)
{
    std::vector<Application> out;
    for (const Application* app : orderedEnabledApplications(configuration)) {
        out.push_back(*app);
    }
    return out;
}

State initialState(Configuration configuration, std::set<std::string> recordedOccurrences)
{
    State state;
    state.recordedOccurrences = std::move(recordedOccurrences);
    std::vector<Effect> ignored;
    configure(state, std::move(configuration), ignored);
    return state;
}

Transition reduce(const State& state, const Event& event)
{
    Transition transition{state, {}};
    std::visit(
        [&transition](const auto& value) {
            using T = std::decay_t<decltype(value)>;
            if constexpr (std::is_same_v<T, TimeAdvanced>) {
                applyTime(transition.state, value, transition.effects);
            }
            else if constexpr (std::is_same_v<T, OccurrencePersisted>) {
                applyPersisted(transition.state, value, transition.effects);
            }
            else if constexpr (std::is_same_v<T, ConfigurationChanged>) {
                configure(transition.state, value.configuration, transition.effects);
            }
            else if constexpr (std::is_same_v<T, NavigateWatchface>) {
                applyNavigation(transition.state, value, transition.effects);
            }
        },
        event);
    return transition;
}

} // namespace bee::clock
