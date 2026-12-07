#include "Services/HardwareInventoryService.h"
#include "Services/AIService.h"
#include "Repository/InventoryRepository.h"

#include <iostream>

bool HardwareInventoryService::saveInventory(const std::string& url, const Json::Value& body) {
    Inventory inv = Inventory::fromJson(url, body);
    const bool saved = InventoryRepository::InsertInventory(inv);
    if (saved) {
        std::cout << "[Module 1 | Inventory] Saved to DB (id=" << inv.id
            << ", devices=" << inv.devices.size() << ")" << std::endl;
    }
    else {
        std::cerr << "[Module 1 | Inventory] Failed to save inventory to DB for: "
            << url << std::endl;
    }
    return saved;
}

void HardwareInventoryService::inspectBoardPdf(const std::string& filePath, Callback callback) {
    std::cout << "[Module 1 | Inventory] Starting inventory for file: " << filePath << std::endl;

    if (auto cached = InventoryRepository::SelectByUrl(filePath)) {
        std::cout << "[Module 1 | Inventory] Cache HIT in DB (id=" << cached->id
            << ", devices=" << cached->devices.size() << ")" << std::endl;
        callback(true, cached->toJson(), "");
        return;
    }

    std::cout << "[Module 1 | Inventory] Cache MISS, querying Gemini API..." << std::endl;

    AIService::GetInventoryFromPdf(
        filePath,
        [filePath, callback = std::move(callback)](
            bool ok,
            const Json::Value& inventory,
            const std::string& error) {
                if (ok) {
                    std::cout << "[Module 1 | Inventory] Devices found: "
                        << inventory["devices"].size() << std::endl;
                    saveInventory(filePath, inventory);
                }
                else {
                    std::cerr << "[Module 1 | Inventory] Error: " << error << std::endl;
                }

                callback(ok, inventory, error);
        });
}