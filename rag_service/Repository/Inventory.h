#pragma once

#include <json/json.h>
#include <string>
#include <vector>

struct InventoryDevice {
    int id = 0;
    std::string name;
    std::string type;
    std::string interface;
    std::vector<std::string> pins;
    std::string purpose;
    bool datasheetNeeded = false;
};

class Inventory {
public:
    int id = 0;
    std::string url;

    std::string boardName;
    std::string mcuModel;
    std::string mcuVendor;
    std::string mcuCoreHint;
    std::vector<InventoryDevice> devices;

    static Inventory fromJson(const std::string& fileUrl, const Json::Value& body) {
        Inventory inv;
        inv.url = fileUrl;
        inv.boardName = body.get("board_name", "").asString();

        const auto& mcu = body["mcu"];
        if (mcu.isObject()) {
            inv.mcuModel = mcu.get("model", "").asString();
            inv.mcuVendor = mcu.get("vendor", "").asString();
            inv.mcuCoreHint = mcu.get("core_hint", "").asString();
        }

        const auto& devs = body["devices"];
        if (devs.isArray()) {
            inv.devices.reserve(devs.size());
            for (const auto& item : devs) {
                InventoryDevice d;
                d.name = item.get("name", "").asString();
                d.type = item.get("type", "").asString();
                d.interface = item.get("interface", "").asString();
                d.purpose = item.get("purpose", "").asString();
                d.datasheetNeeded = item.get("datasheet_needed", false).asBool();

                if (item.isMember("pins") && item["pins"].isArray()) {
                    for (const auto& p : item["pins"]) {
                        d.pins.push_back(p.asString());
                    }
                }
                inv.devices.push_back(std::move(d));
            }
        }
        return inv;
    }

    Json::Value toJson() const {
        Json::Value root(Json::objectValue);
        root["board_name"] = boardName;

        Json::Value mcu(Json::objectValue);
        mcu["model"] = mcuModel;
        mcu["vendor"] = mcuVendor;
        mcu["core_hint"] = mcuCoreHint;
        root["mcu"] = mcu;

        Json::Value devs(Json::arrayValue);
        for (const auto& d : devices) {
            Json::Value item(Json::objectValue);
            item["name"] = d.name;
            item["type"] = d.type;
            if (!d.interface.empty()) {
                item["interface"] = d.interface;
            }
            if (!d.pins.empty()) {
                Json::Value pinsArr(Json::arrayValue);
                for (const auto& p : d.pins) {
                    pinsArr.append(p);
                }
                item["pins"] = pinsArr;
            }
            item["purpose"] = d.purpose;
            item["datasheet_needed"] = d.datasheetNeeded;
            devs.append(item);
        }
        root["devices"] = devs;
        return root;
    }
};