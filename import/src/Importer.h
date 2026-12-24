#pragma once

#include <sdbus-c++/sdbus-c++.h>

#include <filesystem>
#include <string>
#include <vector>

namespace bee::clock::import_tool
{

struct LegacyApp
{
    std::string id;
    int order = 0;
    bool enabled = true;
    int displayDuration = 10;
};

struct ValidatedImport
{
    std::string deviceId;
    std::string activeAppId;
    int volume = 80;
    int brightness = 100;
    std::vector<LegacyApp> apps;
    std::vector<std::filesystem::path> mediaFiles;
};

class Importer
{
  public:
    static ValidatedImport loadAndValidate(const std::filesystem::path& configPath,
                                           const std::filesystem::path& mediaDirectory);
    static void commitToStore(sdbus::IConnection& connection, const ValidatedImport& data);
};

} // namespace bee::clock::import_tool
