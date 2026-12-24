#include "Config.h"
#include "Runtime.h"

#include <sdbus-c++/sdbus-c++.h>

#include <iostream>

int main(int argc, char** argv)
{
    try {
        const auto config = bee::clock::runtime::parseConfig(argc, argv);
        auto connection = config.bus == "session"
                              ? sdbus::createSessionBusConnection()
                              : sdbus::createSystemBusConnection();
        auto object = sdbus::createObject(*connection, sdbus::ObjectPath{"/org/bee/Clock"});

        bee::clock::runtime::Runtime runtime(*connection, config);
        runtime.registerInterfaces(*object);
        connection->requestName(sdbus::ServiceName{"org.bee.Clock"});
        runtime.startServiceWatches();
        runtime.run();
    } catch (const std::exception& error) {
        std::cerr << "clock-core: " << error.what() << '\n';
        return 1;
    }
    return 0;
}
