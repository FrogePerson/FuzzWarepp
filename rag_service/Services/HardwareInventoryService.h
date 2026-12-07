#pragma once

#include <json/json.h>
#include <functional>
#include <string>

class HardwareInventoryService {
public:
    using Callback = std::function<void(bool ok, const Json::Value& inventory, const std::string& error)>;

    static void inspectBoardPdf(const std::string& filePath, Callback callback);
    static bool saveInventory(const std::string& url, const Json::Value& body);
};