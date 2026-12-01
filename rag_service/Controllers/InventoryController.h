#pragma once

#include <drogon/HttpController.h>

class InventoryController : public drogon::HttpController<InventoryController> {
public:
    METHOD_LIST_BEGIN
        ADD_METHOD_TO(InventoryController::runInventory, "/api/inventory", drogon::Post);
    METHOD_LIST_END

        void runInventory(const drogon::HttpRequestPtr& req,
            std::function<void(const drogon::HttpResponsePtr&)>&& callback); // запускает inspectBoardPdf передает в него url
};