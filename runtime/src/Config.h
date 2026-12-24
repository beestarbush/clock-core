#pragma once

#include <cstdint>
#include <filesystem>
#include <string>

namespace bee::clock::runtime
{

struct Config
{
    std::string bus = "system";
    std::filesystem::path mediaDirectory;
    std::filesystem::path occurrenceFile;
    std::string webappUrl = "http://bee-clock.local/";
    bool useStore = false;
    bool simClock = false;
    std::uint8_t initialVolume = 80;
};

Config parseConfig(int argc, char** argv);
bool isCompatibleServiceVersion(const std::string& version);

} // namespace bee::clock::runtime
