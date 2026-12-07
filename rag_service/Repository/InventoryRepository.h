#pragma once

#include <drogon/drogon.h>
#include <optional>
#include <string>
#include <vector>

#include "Inventory.h"

class InventoryRepository {
public:
    static std::vector<Inventory> SelectAllInventories();
    static std::optional<Inventory> SelectByUrl(const std::string& url);

    static bool InsertInventory(Inventory& inventory);
    static bool DeleteInventory(int id);
    static bool DeleteInventory(const std::string& url);
};