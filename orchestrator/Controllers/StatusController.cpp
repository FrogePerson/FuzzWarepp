#include "StatusController.h"

void StatusController::status(const drogon::HttpRequestPtr& req, std::function<void(const drogon::HttpResponsePtr&)>&& callback)
{
    Json::Value body;
    body["status"] = "ok";
    body["service"] = "fuzzware-orchestrator";
    body["version"] = "0.1.0";
    body["timestamp"] = static_cast<Json::Int64>(std::time(nullptr));

    auto resp = drogon::HttpResponse::newHttpJsonResponse(body);
    callback(resp);
}
