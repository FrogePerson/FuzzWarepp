#include "Services/HardwareInventoryService.h"
#include "Services/AIService.h"

#include <iostream>

void HardwareInventoryService::inspectBoardPdf(const std::string& filePath, Callback callback) {
    std::cout << "[Module 1 | Inventory] Starting inventory for file: " << filePath << std::endl;

    AIService::GetInventoryFromPdf(
        filePath,
        [callback = std::move(callback)](bool ok, const Json::Value& inventory, const std::string& error) {
            if (ok) {
                std::cout << "[Module 1 | Inventory] Devices found: "
                    << inventory["devices"].size() << std::endl;
            }
            else {
                std::cerr << "[Module 1 | Inventory] Error: " << error << std::endl;
            }

            callback(ok, inventory, error);
        });
}