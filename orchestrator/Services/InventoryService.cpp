#include "InventoryService.h"

#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <openssl/evp.h>

namespace fs = std::filesystem;

namespace {

    std::string sha256Hex(std::string_view data) {
        unsigned char hash[EVP_MAX_MD_SIZE];
        unsigned int hashLen = 0;

        if (EVP_Digest(data.data(), data.size(), hash, &hashLen, EVP_sha256(), nullptr) != 1) {
            return "";
        }

        std::ostringstream oss;
        oss << std::hex << std::setfill('0');
        for (unsigned int i = 0; i < hashLen; ++i) {
            oss << std::setw(2) << static_cast<unsigned int>(hash[i]);
        }
        return oss.str();
    }

}  // namespace

std::string InventoryService::dispatchPdfToModule1(
    const std::string& originalName,
    std::string_view fileBytes)
{
    const char* envDir = std::getenv("STORAGE_DIR");
    fs::path dir = envDir ? fs::path(envDir) : fs::path("./storage");
    fs::create_directories(dir);

    const std::string hash = sha256Hex(fileBytes);
    if (hash.empty()) {
        std::cerr << "[Orchestrator] Failed to compute SHA-256 for PDF" << std::endl;
        return "";
    }

    fs::path fullPath = dir / ("doc_" + hash + ".pdf");
    const bool alreadyExists = fs::exists(fullPath);

    std::ofstream out(fullPath, std::ios::binary | std::ios::trunc);
    if (!out) {
        std::cerr << "[Orchestrator] Failed to open file for writing: "
            << fullPath << std::endl;
        return "";
    }

    out.write(fileBytes.data(), static_cast<std::streamsize>(fileBytes.size()));
    out.close();

    std::cout << "[Orchestrator] PDF " << (alreadyExists ? "overwritten" : "saved")
        << ": " << fullPath << " (original: " << originalName << ")" << std::endl;

    return fullPath.string();
}