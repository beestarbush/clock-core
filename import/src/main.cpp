#include "Importer.h"

#include <sdbus-c++/sdbus-c++.h>

#include <filesystem>
#include <iostream>
#include <stdexcept>
#include <string>

int main(int argc, char** argv)
{
    try {
        std::filesystem::path configPath, mediaDirectory;
        std::string bus = "system";
        for (int i = 1; i < argc; ++i) {
            const std::string option = argv[i];
            if (i + 1 >= argc)
                throw std::runtime_error("missing value for " + option);
            if (option == "--source-config")
                configPath = argv[++i];
            else if (option == "--source-media")
                mediaDirectory = argv[++i];
            else if (option == "--bus")
                bus = argv[++i];
            else
                throw std::runtime_error("unknown option: " + option);
        }
        if (configPath.empty() || (bus != "system" && bus != "session")) {
            throw std::runtime_error("usage: clock-import --source-config PATH [--source-media DIR] [--bus system|session]");
        }

        const auto validated = bee::clock::import_tool::Importer::loadAndValidate(configPath, mediaDirectory);
        auto connection = bus == "session" ? sdbus::createSessionBusConnection()
                                           : sdbus::createSystemBusConnection();
        bee::clock::import_tool::Importer::commitToStore(*connection, validated);
        std::cout << "Imported " << validated.apps.size() << " apps and "
                  << validated.mediaFiles.size() << " media files\n";
    } catch (const std::exception& error) {
        std::cerr << "clock-import: " << error.what() << '\n';
        return 1;
    }
    return 0;
}
