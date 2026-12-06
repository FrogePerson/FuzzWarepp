#include "InventoryController.h"
#include "../Services/InventoryService.h"

#include <drogon/HttpClient.h>
#include <drogon/MultiPart.h>
#include <cstdlib>
#include <iostream>

void InventoryController::uploadBoardPdf(
    const drogon::HttpRequestPtr& req,
    std::function<void(const drogon::HttpResponsePtr&)>&& callback)
{
    try {
        drogon::MultiPartParser parser;
        if (parser.parse(req) != 0 || parser.getFiles().empty()) {
            Json::Value err;
            err["ok"] = false;
            err["error"] = "PDF file is missing";
            auto resp = drogon::HttpResponse::newHttpJsonResponse(err);
            resp->setStatusCode(drogon::k400BadRequest);
            callback(resp);
            return;
        }

        const auto& file = parser.getFiles()[0];
        const std::string savedPath =
            InventoryService::dispatchPdfToModule1(file.getFileName(), file.fileContent());

        if (savedPath.empty()) {
            Json::Value err;
            err["ok"] = false;
            err["error"] = "Failed to save PDF";
            auto resp = drogon::HttpResponse::newHttpJsonResponse(err);
            resp->setStatusCode(drogon::k500InternalServerError);
            callback(resp);
            return;
        }

        const char* envUrl = std::getenv("RAG_SERVICE_URL");
        const std::string ragUrl = envUrl ? envUrl : "http://rag-service:8081";

        Json::Value payload;
        payload["file_path"] = savedPath;

        auto ragReq = drogon::HttpRequest::newHttpJsonRequest(payload);
        ragReq->setMethod(drogon::Post);
        ragReq->setPath("/api/inventory");
        ragReq->addHeader("Connection", "close");

        auto client = drogon::HttpClient::newHttpClient(ragUrl);
        client->sendRequest(
            ragReq,
            [client, savedPath, callback = std::move(callback)](
                drogon::ReqResult result,
                const drogon::HttpResponsePtr& ragResp) {
                    try {
                        const bool ok = (result == drogon::ReqResult::Ok &&
                            ragResp &&
                            ragResp->getStatusCode() == drogon::k200OK);

                        Json::Value body;
                        body["ok"] = ok;
                        body["saved_path"] = savedPath;

                        auto ragJson = ragResp ? ragResp->getJsonObject() : nullptr;
                        if (ok && ragJson && ragJson->isMember("inventory")) {
                            body["inventory"] = (*ragJson)["inventory"];
                        }
                        else if (ragJson && ragJson->isMember("error")) {
                            body["error"] = (*ragJson)["error"];
                        }
                        else {
                            body["error"] = "Failed to call Module 1";
                        }

                        auto resp = drogon::HttpResponse::newHttpJsonResponse(body);
                        resp->setStatusCode(ok ? drogon::k200OK : drogon::k502BadGateway);
                        callback(resp);
                    }
                    catch (const std::exception& e) {
                        std::cerr << "[Orchestrator] Callback exception: " << e.what() << std::endl;
                        Json::Value err;
                        err["ok"] = false;
                        err["error"] = e.what();
                        auto resp = drogon::HttpResponse::newHttpJsonResponse(err);
                        resp->setStatusCode(drogon::k500InternalServerError);
                        callback(resp);
                    }
            },
            300.0
        );
    }
    catch (const std::exception& e) {
        std::cerr << "[Orchestrator] Exception in uploadBoardPdf: " << e.what() << std::endl;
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