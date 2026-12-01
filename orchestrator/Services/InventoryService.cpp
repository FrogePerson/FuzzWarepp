#include "InventoryService.h"

#include <atomic>
#include <chrono>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>

namespace fs = std::filesystem;

namespace {
    std::atomic<uint64_t> gFileCounter{ 0 };
}

std::string InventoryService::dispatchPdfToModule1(const std::string& originalName,
    std::string_view fileBytes) {
    const char* envDir = std::getenv("STORAGE_DIR");
    fs::path dir = envDir ? fs::path(envDir) : fs::path("./storage");
    fs::create_directories(dir);

    auto ts = std::chrono::duration_cast<std::chrono::milliseconds>(
        std::chrono::system_clock::now().time_since_epoch())
        .count();
    auto id = ++gFileCounter;

    fs::path fullPath = dir / ("doc_" + std::to_string(ts) + "_" + std::to_string(id) + ".pdf");

    std::ofstream out(fullPath, std::ios::binary);
    if (!out) {
        std::cerr << "[Orchestrator] Не удалось открыть файл для записи: "
            << fullPath << std::endl;
        return "";
    }

    out.write(fileBytes.data(), static_cast<std::streamsize>(fileBytes.size()));
    out.close();

    std::cout << "[Orchestrator] PDF сохранен: " << fullPath
        << " (оригинал: " << originalName << ")" << std::endl;

    return fullPath.string();
}