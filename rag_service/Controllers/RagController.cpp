#include "RagController.h"
#include "../Services/RagService.h"

#include <iostream>

namespace {

    drogon::HttpResponsePtr makeErrorResp(drogon::HttpStatusCode code, const std::string& msg) {
        Json::Value err(Json::objectValue);
        err["ok"] = false;
        err["error"] = msg;
        auto resp = drogon::HttpResponse::newHttpJsonResponse(err);
        resp->setStatusCode(code);
        return resp;
    }

}  // namespace

void RagController::indexDocument(
    const drogon::HttpRequestPtr& req,
    std::function<void(const drogon::HttpResponsePtr&)>&& callback)
{
    try {
        auto json = req->getJsonObject();
        if (!json) {
            callback(makeErrorResp(drogon::k400BadRequest, "Invalid JSON body"));
            return;
        }

        const int inventoryId = json->get("inventory_id", 0).asInt();
        const std::string componentId = json->get("component_id", "").asString();
        const std::string filePath = json->get("file_path", "").asString();
        const Json::Value ranges = json->isMember("ranges") ? (*json)["ranges"] : Json::Value(Json::arrayValue);

        if (componentId.empty() || filePath.empty()) {
            callback(makeErrorResp(drogon::k400BadRequest, "Fields component_id and file_path are required"));
            return;
        }

        RagService::indexDocument(
            inventoryId,
            componentId,
            filePath,
            ranges,
            [callback = std::move(callback)](
                bool ok,
                const RagIndexSummary& summary,
                const std::string& error) {
                    if (!ok) {
                        callback(makeErrorResp(drogon::k502BadGateway, error));
                        return;
                    }

                    Json::Value body(Json::objectValue);
                    body["ok"] = true;
                    body["document_id"] = summary.documentId;
                    body["pages_processed"] = summary.pagesProcessed;
                    body["chars_count"] = static_cast<Json::UInt64>(summary.charsCount);
                    body["chunks_count"] = static_cast<Json::UInt64>(summary.chunksCount);

                    auto resp = drogon::HttpResponse::newHttpJsonResponse(body);
                    resp->setStatusCode(drogon::k200OK);
                    callback(resp);
            });
    }
    catch (const std::exception& e) {
        std::cerr << "[RagController] indexDocument exception: " << e.what() << std::endl;
        callback(makeErrorResp(drogon::k500InternalServerError, e.what()));
    }
}

void RagController::searchChunks(
    const drogon::HttpRequestPtr& req,
    std::function<void(const drogon::HttpResponsePtr&)>&& callback)
{
    try {
        auto json = req->getJsonObject();
        if (!json) {
            callback(makeErrorResp(drogon::k400BadRequest, "Invalid JSON body"));
            return;
        }

        const int inventoryId = json->get("inventory_id", 0).asInt();
        const std::string componentId = json->get("component_id", "").asString();
        const std::string query = json->get("query", "").asString();
        const int topK = json->get("top_k", 5).asInt();

        if (componentId.empty() || query.empty()) {
            callback(makeErrorResp(drogon::k400BadRequest, "Fields component_id and query are required"));
            return;
        }

        RagService::search(
            inventoryId,
            componentId,
            query,
            topK,
            [componentId, callback = std::move(callback)](
                bool ok,
                const std::vector<RagSearchHit>& hits,
                const std::string& error) {
                    if (!ok) {
                        callback(makeErrorResp(drogon::k502BadGateway, error));
                        return;
                    }

                    Json::Value arr(Json::arrayValue);
                    for (const auto& h : hits) {
                        Json::Value item(Json::objectValue);
                        item["chunk_id"] = static_cast<Json::Int64>(h.chunkId);
                        item["document_id"] = h.documentId;
                        item["chunk_index"] = h.chunkIndex;
                        item["section_path"] = h.sectionPath;
                        item["content"] = h.content;
                        item["vec_sim"] = h.vecSim;
                        item["lex_score"] = h.lexScore;
                        item["rrf_score"] = h.rrfScore;
                        arr.append(item);
                    }

                    Json::Value body(Json::objectValue);
                    body["ok"] = true;
                    body["component_id"] = componentId;
                    body["hits_count"] = static_cast<Json::UInt64>(hits.size());
                    body["hits"] = arr;
                    body["llm_context"] = RagService::formatContextForLlm(componentId, hits);

                    auto resp = drogon::HttpResponse::newHttpJsonResponse(body);
                    resp->setStatusCode(drogon::k200OK);
                    callback(resp);
            });
    }
    catch (const std::exception& e) {
        std::cerr << "[RagController] searchChunks exception: " << e.what() << std::endl;
        callback(makeErrorResp(drogon::k500InternalServerError, e.what()));
    }
}