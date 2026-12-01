#pragma once

#include <functional>
#include <string>
#include <string_view>

class InventoryService {
public:
    static std::string dispatchPdfToModule1(const std::string& originalName,
        std::string_view fileBytes);// сохраняет пдф и если успешно возвращает url, если нет то ""

private:
    std::string storageDir_;
    std::string ragServiceUrl_;
};