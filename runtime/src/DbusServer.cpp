#include "DbusServer.h"
#include "Runtime.h"

#include <tuple>
#include <vector>

#ifndef BEE_VERSION
#define BEE_VERSION "0.0.0-unknown"
#endif

namespace bee::clock::runtime
{
namespace
{
constexpr auto kServiceInterface = "org.bee.Service";
constexpr auto kClockInterface = "org.bee.Clock";
} // namespace

DbusServer::DbusServer(Runtime& runtime)
    : runtime_(runtime)
{
}

void DbusServer::registerInterfaces(sdbus::IObject& object)
{
    object_ = &object;

    object.addVTable(
              sdbus::registerMethod("Info").implementedAs([] {
                  return std::tuple<std::string, std::string>{"clock-core", BEE_VERSION};
              }),
              sdbus::registerMethod("Health").implementedAs([this] {
                  const bool audioOk = runtime_.isAudioAvailable();
                  return std::tuple<std::string, std::string, std::uint64_t>{
                      audioOk ? "ok" : "degraded",
                      audioOk ? "" : "audio service unavailable",
                      runtime_.startedAt(),
                  };
              }),
              sdbus::registerMethod("SelfTest").implementedAs([this] {
                  using Result = sdbus::Struct<std::string, std::string, std::string>;
                  const bool audioOk = runtime_.isAudioAvailable();
                  return std::vector<Result>{
                      Result{"clock-model", "ok", "loaded"},
                      Result{"audio-link", audioOk ? "ok" : "degraded", audioOk ? "connected" : "unavailable"},
                  };
              }))
        .forInterface(kServiceInterface);

    object.addVTable(
              sdbus::registerMethod("GetState")
                  .withOutputParamNames("revision", "snapshot_json")
                  .implementedAs([this] {
                      return runtime_.getState();
                  }),
              sdbus::registerMethod("Dispatch")
                  .withInputParamNames("command_json")
                  .withOutputParamNames("result_json")
                  .implementedAs([this](std::string commandJson) {
                      return runtime_.dispatch(commandJson);
                  }),
              sdbus::registerMethod("GetApp")
                  .withInputParamNames("id")
                  .withOutputParamNames("app_json")
                  .implementedAs([this](std::string id) {
                      return runtime_.getAppJson(id);
                  }),
              sdbus::registerMethod("ListMedia")
                  .withOutputParamNames("media_json")
                  .implementedAs([this] {
                      return runtime_.listMediaJson();
                  }),
              sdbus::registerMethod("UploadMedia")
                  .withInputParamNames("name", "fd")
                  .withOutputParamNames("stored_name", "size")
                  .implementedAs([this](std::string name, sdbus::UnixFd fd) {
                      return runtime_.uploadMedia(name, fd);
                  }),
              sdbus::registerMethod("OpenMedia")
                  .withInputParamNames("name")
                  .withOutputParamNames("fd")
                  .implementedAs([this](std::string name) {
                      return runtime_.openMedia(name);
                  }),
              sdbus::registerSignal("StateChanged").withParameters<std::uint32_t>("revision"),
              sdbus::registerSignal("AppChanged").withParameters<std::string>("id"),
              sdbus::registerSignal("TimeChanged")
                  .withParameters<std::uint64_t, std::uint64_t, std::string>("timestamp", "uptime", "display"),
              sdbus::registerSignal("EnvironmentChanged").withParameters<std::string>("sample_json"))
        .forInterface(kClockInterface);
}

void DbusServer::emitStateChanged(std::uint32_t revision)
{
    if (object_)
        object_->emitSignal("StateChanged").onInterface(kClockInterface).withArguments(revision);
}

void DbusServer::emitAppChanged(const std::string& appId)
{
    if (object_)
        object_->emitSignal("AppChanged").onInterface(kClockInterface).withArguments(appId);
}

void DbusServer::emitTimeChanged(std::uint64_t timestamp, std::uint64_t uptime, const std::string& display)
{
    if (object_) {
        object_->emitSignal("TimeChanged").onInterface(kClockInterface).withArguments(timestamp, uptime, display);
    }
}

void DbusServer::emitEnvironmentChanged(const std::string& sampleJson)
{
    if (object_)
        object_->emitSignal("EnvironmentChanged").onInterface(kClockInterface).withArguments(sampleJson);
}

} // namespace bee::clock::runtime
