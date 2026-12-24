#include "Config.h"

#include <cstdio>
#include <stdexcept>

namespace bee::clock::runtime
{

Config parseConfig(int argc, char** argv)
{
    Config args;
    for (int i = 1; i < argc; ++i) {
        const std::string option = argv[i];
        if (option == "--sim-clock") {
            args.simClock = true;
            continue;
        }
        if (option == "--use-store") {
            args.useStore = true;
            continue;
        }
        if (i + 1 >= argc) {
            throw std::runtime_error("missing value for " + option);
        }
        if (option == "--bus") {
            args.bus = argv[++i];
            if (args.bus != "system" && args.bus != "session") {
                throw std::runtime_error("--bus must be system or session");
            }
        }
        else if (option == "--media-dir") {
            args.mediaDirectory = argv[++i];
        }
        else if (option == "--occurrence-file") {
            args.occurrenceFile = argv[++i];
        }
        else if (option == "--webapp-url") {
            args.webappUrl = argv[++i];
        }
        else if (option == "--initial-volume") {
            const int v = std::stoi(argv[++i]);
            if (v < 0 || v > 100) {
                throw std::runtime_error("--initial-volume must be 0..100");
            }
            args.initialVolume = static_cast<std::uint8_t>(v);
        }
        else {
            throw std::runtime_error("unknown option: " + option);
        }
    }

    if (!args.useStore && (args.mediaDirectory.empty() || args.occurrenceFile.empty())) {
        throw std::runtime_error(
            "usage: clock-core (--use-store | --media-dir PATH --occurrence-file PATH) "
            "[--bus system|session] [--sim-clock] [--initial-volume 0..100]");
    }
    return args;
}

bool isCompatibleServiceVersion(const std::string& version)
{
    unsigned int major = 0;
    unsigned int minor = 0;
    unsigned int patch = 0;
    if (std::sscanf(version.c_str(), "%u.%u.%u", &major, &minor, &patch) != 3) {
        return false;
    }
    // Pre-1.0 development releases (0.x.y-<hash>[-dirty]) are compatible within major 0.
    return major == 0;
}

} // namespace bee::clock::runtime
