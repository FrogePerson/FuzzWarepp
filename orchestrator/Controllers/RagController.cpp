#include "RagController.h"

#include <drogon/HttpClient.h>
#include <cstdlib>
#include <iostream>

namespace {

    std::string getRagServiceUrl() {
        const char* envUrl = std::getenv("RAG_SERVICE_URL");
        return (envUrl && *envUrl) ? std::string(envUrl) : std::string("http://rag-service:8081");
    }

    void forwardJsonPost(
        const std::string& targetPath,
        double timeoutSec,
        const drogon::HttpRequestPtr& req,
        std::function<void(const drogon::HttpResponsePtr&)>&& callback)
    {
        auto json = req->getJsonObject();
        if (!json) {
            Json::Value err(Json::objectValue);
            err["ok"] = false;
            err["error"] = "Invalid JSON body";
            auto resp = drogon::HttpResponse::newHttpJsonResponse(err);
            resp->setStatusCode(drogon::k400BadRequest);
            callback(resp);
            return;
        }

        auto ragReq = drogon::HttpRequest::newHttpJsonRequest(*json);
        ragReq->setMethod(drogon::Post);
        ragReq->setPath(targetPath);
        ragReq->addHeader("Connection", "close");

        auto client = drogon::HttpClient::newHttpClient(getRagServiceUrl());
        client->sendRequest(
            ragReq,
            [client, callback = std::move(callback)](
                drogon::ReqResult result,
                const drogon::HttpResponsePtr& ragResp) {
                    if (result != drogon::ReqResult::Ok || !ragResp) {
                        Json::Value err(Json::objectValue);
                        err["ok"] = false;
                        err["error"] = "Failed to reach rag-service";
                        auto resp = drogon::HttpResponse::newHttpJsonResponse(err);
                        resp->setStatusCode(drogon::k502BadGateway);
                        callback(resp);
                        return;
                    }

                    auto bodyJson = ragResp->getJsonObject();
                    if (bodyJson) {
                        auto resp = drogon::HttpResponse::newHttpJsonResponse(*bodyJson);
                        resp->setStatusCode(ragResp->getStatusCode());
                        callback(resp);
                        return;
                    }

                    Json::Value err(Json::objectValue);
                    err["ok"] = false;
                    err["error"] = "Non-JSON response from rag-service";
                    auto resp = drogon::HttpResponse::newHttpJsonResponse(err);
                    resp->setStatusCode(drogon::k502BadGateway);
                    callback(resp);
            },
            timeoutSec
        );
    }

}  // namespace

void RagController::proxyIndex(
    const drogon::HttpRequestPtr& req,
    std::function<void(const drogon::HttpResponsePtr&)>&& callback)
{
    forwardJsonPost("/api/rag/index", 300.0, req, std::move(callback));
}

void RagController::proxySearch(
    const drogon::HttpRequestPtr& req,
    std::function<void(const drogon::HttpResponsePtr&)>&& callback)
{
    forwardJsonPost("/api/rag/search", 60.0, req, std::move(callback));
}