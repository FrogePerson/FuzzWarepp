#include "DocsService.h"

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <sstream>
#include <openssl/evp.h>

namespace fs = std::filesystem;

namespace {

    std::string toLowerAscii(std::string s) {
        std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) {
            return static_cast<char>(std::tolower(c));
            });
        return s;
    }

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

std::string DocsService::saveDocument(const std::string& originalName,
    std::string_view fileBytes,
    std::string& outError) {
    const std::string ext = toLowerAscii(fs::path(originalName).extension().string());
    if (ext != ".pdf" && ext != ".docx") {
        outError = "Unsupported file format (only .pdf and .docx are allowed)";
        return "";
    }

    const char* envDir = std::getenv("STORAGE_DIR");
    fs::path dir = envDir ? fs::path(envDir) : fs::path("./storage");

    std::error_code ec;
    fs::create_directories(dir, ec);
    if (ec) {
        outError = "Failed to create storage directory: " + ec.message();
        return "";
    }

    const std::string hash = sha256Hex(fileBytes);
    if (hash.empty()) {
        outError = "Failed to compute SHA-256 hash";
        return "";
    }

    fs::path fullPath = dir / ("ds_" + hash + ext);
    const bool alreadyExists = fs::exists(fullPath);

    std::ofstream out(fullPath, std::ios::binary | std::ios::trunc);
    if (!out) {
        outError = "Failed to open file for writing: " + fullPath.string();
        std::cerr << "[Orchestrator | Docs] " << outError << std::endl;
        return "";
    }

    out.write(fileBytes.data(), static_cast<std::streamsize>(fileBytes.size()));
    out.close();

    std::cout << "[Orchestrator | Docs] Document " << (alreadyExists ? "overwritten" : "saved")
        << ": " << fullPath << " (" << fileBytes.size() << " bytes)" << std::endl;

    return fullPath.string();
}