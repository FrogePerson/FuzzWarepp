#include "HardwareInventoryService.h"

#include <array>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <sstream>

namespace fs = std::filesystem;

namespace {
    std::string trim(const std::string& s) {
        const auto start = s.find_first_not_of(" \t\r\n\f");
        if (start == std::string::npos) return "";
        const auto end = s.find_last_not_of(" \t\r\n\f");
        return s.substr(start, end - start + 1);
    }
}

bool HardwareInventoryService::inspectBoardPdf(const std::string& filePath) {
    if (!fs::exists(filePath) || !fs::is_regular_file(filePath)) {
        std::cerr << "[Module 1] Файл не найден: " << filePath << std::endl;
        return false;
    }

    std::string firstLine;
#ifdef _WIN32
    std::string cmd = "pdftotext -f 1 -l 1 \"" + filePath + "\" - 2>NUL";
    FILE* pipe = _popen(cmd.c_str(), "r");
#else
    std::string cmd = "pdftotext -f 1 -l 1 \"" + filePath + "\" - 2>/dev/null";
    FILE* pipe = popen(cmd.c_str(), "r");
#endif

    if (pipe) {
        std::string out;
        std::array<char, 512> buf{};
        while (fgets(buf.data(), static_cast<int>(buf.size()), pipe) != nullptr) {
            out += buf.data();
        }
#ifdef _WIN32
        _pclose(pipe);
#else
        pclose(pipe);
#endif
        std::istringstream iss(out);
        std::string line;
        while (std::getline(iss, line)) {
            firstLine = trim(line);
            if (!firstLine.empty()) break;
        }
    }

    if (firstLine.empty()) {
        std::ifstream in(filePath, std::ios::binary);
        std::getline(in, firstLine);
        firstLine = "[raw] " + trim(firstLine);
    }

    std::cout << "[Module 1 | Inventory] GET PDF: " << filePath << "\n"
        << "[Module 1 | Inventory] first string: " << firstLine << std::endl;

    return true;
}