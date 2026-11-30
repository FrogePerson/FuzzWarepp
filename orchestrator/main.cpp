#include <drogon/drogon.h>
#include <cstdlib>
#include <iostream>
#include <string>

int main() {
    uint16_t port = 8080;
    if (const char* envPort = std::getenv("ORCHESTRATOR_PORT")) {
        port = static_cast<uint16_t>(std::stoi(envPort));
    }

    std::string staticRoot = "./www";
    if (const char* envRoot = std::getenv("STATIC_ROOT")) {
        staticRoot = envRoot;
    }

    std::cout << "[Orchestrator] Listening on 0.0.0.0:" << port
        << " | static: " << staticRoot << std::endl;

    drogon::app()
        .setLogLevel(trantor::Logger::kInfo)
        .addListener("0.0.0.0", port)
        .setThreadNum(0)
        .setDocumentRoot(staticRoot)
        .setHomePage("index.html")
        .run();

    return 0;
}