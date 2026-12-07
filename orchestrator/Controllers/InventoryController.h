#pragma once

#include <drogon/HttpController.h>

class InventoryController : public drogon::HttpController<InventoryController> {
public:
    METHOD_LIST_BEGIN
        ADD_METHOD_TO(InventoryController::uploadBoardPdf, "/api/inventory/upload", drogon::Post);
    METHOD_LIST_END

    void uploadBoardPdf(const drogon::HttpRequestPtr& req,
            std::function<void(const drogon::HttpResponsePtr&)>&& callback); // забирает пдф с фронта и закидывает его в InventoryService::dispatchPdfToModule1, если она верпнула url уведомляет по /api/inventory 
};