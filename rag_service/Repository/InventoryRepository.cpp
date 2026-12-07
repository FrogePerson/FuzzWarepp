#include "InventoryRepository.h"

#include <iostream>
#include <sstream>

namespace {

    std::vector<std::string> parsePinsJson(const std::string& rawJson) {
        std::vector<std::string> pins;
        if (rawJson.empty()) {
            return pins;
        }

        Json::Value arr;
        Json::CharReaderBuilder builder;
        std::string errs;
        std::istringstream iss(rawJson);
        if (Json::parseFromStream(builder, iss, &arr, &errs) && arr.isArray()) {
            for (const auto& p : arr) {
                pins.push_back(p.asString());
            }
        }
        return pins;
    }

    std::string serializePinsJson(const std::vector<std::string>& pins) {
        Json::Value arr(Json::arrayValue);
        for (const auto& p : pins) {
            arr.append(p);
        }
        Json::StreamWriterBuilder writer;
        writer["indentation"] = "";
        return Json::writeString(writer, arr);
    }

    std::vector<InventoryDevice> loadDevices(const drogon::orm::DbClientPtr& db, int inventoryId) {
        std::vector<InventoryDevice> result;
        auto rows = db->execSqlSync(
            "SELECT id, name, type, interface, pins::text AS pins_json, purpose, datasheet_needed "
            "FROM inventory_devices "
            "WHERE inventory_id = $1 "
            "ORDER BY id ASC",
            inventoryId);

        result.reserve(rows.size());
        for (const auto& r : rows) {
            InventoryDevice d;
            d.id = r["id"].as<int>();
            d.name = r["name"].as<std::string>();
            d.type = r["type"].as<std::string>();
            d.interface = r["interface"].as<std::string>();
            d.pins = parsePinsJson(r["pins_json"].as<std::string>());
            d.purpose = r["purpose"].as<std::string>();
            d.datasheetNeeded = r["datasheet_needed"].as<bool>();
            result.push_back(std::move(d));
        }
        return result;
    }

    Inventory mapInventoryRow(const drogon::orm::Row& r) {
        Inventory inv;
        inv.id = r["id"].as<int>();
        inv.url = r["url"].as<std::string>();
        inv.boardName = r["board_name"].as<std::string>();
        inv.mcuModel = r["mcu_model"].as<std::string>();
        inv.mcuVendor = r["mcu_vendor"].as<std::string>();
        inv.mcuCoreHint = r["mcu_core_hint"].as<std::string>();
        return inv;
    }

}  // namespace

std::vector<Inventory> InventoryRepository::SelectAllInventories() {
    std::vector<Inventory> list;
    try {
        auto db = drogon::app().getDbClient();
        auto rows = db->execSqlSync(
            "SELECT id, url, board_name, mcu_model, mcu_vendor, mcu_core_hint "
            "FROM inventories ORDER BY id DESC");

        list.reserve(rows.size());
        for (const auto& r : rows) {
            Inventory inv = mapInventoryRow(r);
            inv.devices = loadDevices(db, inv.id);
            list.push_back(std::move(inv));
        }
    }
    catch (const std::exception& e) {
        std::cerr << "[InventoryRepository] SelectAllInventories error: " << e.what() << std::endl;
    }
    return list;
}

std::optional<Inventory> InventoryRepository::SelectByUrl(const std::string& url) {
    try {
        auto db = drogon::app().getDbClient();
        auto rows = db->execSqlSync(
            "SELECT id, url, board_name, mcu_model, mcu_vendor, mcu_core_hint "
            "FROM inventories WHERE url = $1 LIMIT 1",
            url);

        if (rows.empty()) {
            return std::nullopt;
        }

        Inventory inv = mapInventoryRow(rows[0]);
        inv.devices = loadDevices(db, inv.id);
        return inv;
    }
    catch (const std::exception& e) {
        std::cerr << "[InventoryRepository] SelectByUrl error: " << e.what() << std::endl;
        return std::nullopt;
    }
}

bool InventoryRepository::InsertInventory(Inventory& inventory) {
    try {
        auto db = drogon::app().getDbClient();
        auto trans = db->newTransaction();

        auto rows = trans->execSqlSync(
            "INSERT INTO inventories (url, board_name, mcu_model, mcu_vendor, mcu_core_hint) "
            "VALUES ($1, $2, $3, $4, $5) "
            "ON CONFLICT (url) DO UPDATE SET "
            "    board_name = EXCLUDED.board_name, "
            "    mcu_model = EXCLUDED.mcu_model, "
            "    mcu_vendor = EXCLUDED.mcu_vendor, "
            "    mcu_core_hint = EXCLUDED.mcu_core_hint "
            "RETURNING id",
            inventory.url,
            inventory.boardName,
            inventory.mcuModel,
            inventory.mcuVendor,
            inventory.mcuCoreHint);

        inventory.id = rows[0]["id"].as<int>();

        trans->execSqlSync(
            "DELETE FROM inventory_devices WHERE inventory_id = $1",
            inventory.id);

        for (auto& d : inventory.devices) {
            auto devRows = trans->execSqlSync(
                "INSERT INTO inventory_devices "
                "(inventory_id, name, type, interface, pins, purpose, datasheet_needed) "
                "VALUES ($1, $2, $3, $4, $5::jsonb, $6, $7) "
                "RETURNING id",
                inventory.id,
                d.name,
                d.type,
                d.interface,
                serializePinsJson(d.pins),
                d.purpose,
                d.datasheetNeeded);
            d.id = devRows[0]["id"].as<int>();
        }

        return true;
    }
    catch (const std::exception& e) {
        std::cerr << "[InventoryRepository] InsertInventory error: " << e.what() << std::endl;
        return false;
    }
}

bool InventoryRepository::DeleteInventory(int id) {
    try {
        auto db = drogon::app().getDbClient();
        auto res = db->execSqlSync("DELETE FROM inventories WHERE id = $1", id);
        return res.affectedRows() > 0;
    }
    catch (const std::exception& e) {
        std::cerr << "[InventoryRepository] DeleteInventory(id) error: " << e.what() << std::endl;
        return false;
    }
}

bool InventoryRepository::DeleteInventory(const std::string& url) {
    try {
        auto db = drogon::app().getDbClient();
        auto res = db->execSqlSync("DELETE FROM inventories WHERE url = $1", url);
        return res.affectedRows() > 0;
    }
    catch (const std::exception& e) {
        std::cerr << "[InventoryRepository] DeleteInventory(url) error: " << e.what() << std::endl;
        return false;
    }
}