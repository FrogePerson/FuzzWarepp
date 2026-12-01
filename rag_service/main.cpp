#include <drogon/drogon.h>
#include <cstdlib>
#include <iostream>

int main() {
    uint16_t port = 8081;
    if (const char* envPort = std::getenv("RAG_PORT")) {
        port = static_cast<uint16_t>(std::stoi(envPort));
    }

    std::cout << "[Module 1 | rag-service] Listening on 0.0.0.0:" << port << std::endl;

    drogon::app()
        .setLogLevel(trantor::Logger::kInfo)
        .addListener("0.0.0.0", port)
        .setThreadNum(0)
        .setIdleConnectionTimeout(0)
        .run();

    return 0;
}