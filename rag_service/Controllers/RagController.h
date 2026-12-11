#pragma once

#include <drogon/HttpController.h>

class RagController : public drogon::HttpController<RagController> {
public:
    METHOD_LIST_BEGIN
        ADD_METHOD_TO(RagController::indexDocument, "/api/rag/index", drogon::Post);
    ADD_METHOD_TO(RagController::searchChunks, "/api/rag/search", drogon::Post);
    METHOD_LIST_END

        void indexDocument(
            const drogon::HttpRequestPtr& req,
            std::function<void(const drogon::HttpResponsePtr&)>&& callback);

    void searchChunks(
        const drogon::HttpRequestPtr& req,
        std::function<void(const drogon::HttpResponsePtr&)>&& callback);
};