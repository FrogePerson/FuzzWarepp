#pragma once

#include <string>
#include <string_view>

class DocsService {
public:
    static std::string saveDocument(const std::string& originalName,
        std::string_view fileBytes,
        std::string& outError);
};