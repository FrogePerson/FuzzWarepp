#include <drogon/drogon.h>
#include <cstdlib>
#include <iostream>
#include <string>

int main() {
    try {
        const char* portEnv = std::getenv("RAG_PORT");
        const uint16_t port = (portEnv && *portEnv)
            ? static_cast<uint16_t>(std::stoi(portEnv))
            : 8081;

        const char* dbHost = std::getenv("DB_HOST");
        const char* dbPort = std::getenv("DB_PORT");
        const char* dbName = std::getenv("DB_NAME");
        const char* dbUser = std::getenv("DB_USER");
        const char* dbPass = std::getenv("DB_PASSWORD");

        drogon::app()
            .setLogLevel(trantor::Logger::kTrace)
            .addListener("0.0.0.0", port)
            .setClientMaxBodySize(100 * 1024 * 1024)
            .createDbClient(
                "postgresql",
                (dbHost && *dbHost) ? dbHost : "postgres",
                (dbPort && *dbPort) ? static_cast<unsigned short>(std::stoi(dbPort)) : 5432,
                (dbName && *dbName) ? dbName : "fuzzware",
                (dbUser && *dbUser) ? dbUser : "fuzzware",
                (dbPass && *dbPass) ? dbPass : "fuzzware",
                4);

        std::cout << "[Module 1 | rag-service] Listening on 0.0.0.0:" << port << std::endl;
        drogon::app().run();
        std::cout << "[Module 1 | rag-service] app().run() returned cleanly!" << std::endl;
        return 0;
    }
    catch (const std::exception& e) {
        std::cerr << "[Module 1 | rag-service] FATAL: " << e.what() << std::endl;
        return 1;
    }
}