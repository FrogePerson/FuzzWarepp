#include "InventoryController.h"
#include "../Services/HardwareInventoryService.h"

#include <iostream>

void InventoryController::runInventory(
    const drogon::HttpRequestPtr& req,
    std::function<void(const drogon::HttpResponsePtr&)>&& callback)
{
    try {
        auto json = req->getJsonObject();
        if (!json || !json->isMember("file_path")) {
            Json::Value err;
            err["ok"] = false;
            err["error"] = "Не передано поле file_path";
            auto resp = drogon::HttpResponse::newHttpJsonResponse(err);
            resp->setStatusCode(drogon::k400BadRequest);
            callback(resp);
            return;
        }

        const std::string filePath = (*json)["file_path"].asString();
        const bool ok = HardwareInventoryService::inspectBoardPdf(filePath);

        Json::Value body;
        body["ok"] = ok;
        auto resp = drogon::HttpResponse::newHttpJsonResponse(body);
        resp->setStatusCode(ok ? drogon::k200OK : drogon::k404NotFound);
        callback(resp);
    }
    catch (const std::exception& e) {
        std::cerr << "[Module 1] Exception in runInventory: " << e.what() << std::endl;
        Json::Value err;
        err["ok"] = false;
        err["error"] = e.what();
        auto resp = drogon::HttpResponse::newHttpJsonResponse(err);
        resp->setStatusCode(drogon::k500InternalServerError);
        callback(resp);
    }
    catch (...) {
        Json::Value err;
        err["ok"] = false;
        err["error"] = "Unknown internal error";
        auto resp = drogon::HttpResponse::newHttpJsonResponse(err);
        resp->setStatusCode(drogon::k500InternalServerError);
        callback(resp);
    }
}