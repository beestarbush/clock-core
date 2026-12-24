#pragma once

#include <nlohmann/json.hpp>

#include <string>

namespace bee::clock::runtime
{

class Runtime;

// Validates and routes org.bee.Clock.Dispatch JSON commands into focused handlers.
class CommandHandler
{
  public:
    explicit CommandHandler(Runtime& runtime);

    std::string dispatch(const std::string& commandJson);

  private:
    nlohmann::json handleSetVolume(const nlohmann::json& cmd, const std::string& correlationId);
    nlohmann::json handleSetBrightness(const nlohmann::json& cmd, const std::string& correlationId);
    nlohmann::json handleSetTheme(const nlohmann::json& cmd, const std::string& correlationId);
    nlohmann::json handleSetup(bool complete, const std::string& correlationId);
    nlohmann::json handleSetTimezone(const nlohmann::json& cmd, const std::string& correlationId);
    nlohmann::json handleNavigation(const std::string& type, const nlohmann::json& cmd, const std::string& correlationId);
    nlohmann::json handleToggleApp(const nlohmann::json& cmd, const std::string& correlationId);
    nlohmann::json handleCreateApp(const nlohmann::json& cmd, const std::string& correlationId);
    nlohmann::json handleDeleteApp(const nlohmann::json& cmd, const std::string& correlationId);
    nlohmann::json handleUpdateApp(const nlohmann::json& cmd, const std::string& correlationId);
    nlohmann::json handleReorderApps(const nlohmann::json& cmd, const std::string& correlationId);
    nlohmann::json handlePreviewAudio(const nlohmann::json& cmd, const std::string& correlationId);
    nlohmann::json handleNotificationAction(const std::string& type, const nlohmann::json& cmd, const std::string& correlationId);
    nlohmann::json handleStepTime(const nlohmann::json& cmd, const std::string& correlationId);

    Runtime& runtime_;
};

} // namespace bee::clock::runtime
