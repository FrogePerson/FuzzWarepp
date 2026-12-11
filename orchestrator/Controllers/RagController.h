#pragma once

#include <drogon/HttpController.h>

class RagController : public drogon::HttpController<RagController> {
public:
    METHOD_LIST_BEGIN
        ADD_METHOD_TO(RagController::proxyIndex, "/api/rag/index", drogon::Post);
    ADD_METHOD_TO(RagController::proxySearch, "/api/rag/search", drogon::Post);
    METHOD_LIST_END

        void proxyIndex(
            const drogon::HttpRequestPtr& req,
            std::function<void(const drogon::HttpResponsePtr&)>&& callback);

    void proxySearch(
        const drogon::HttpRequestPtr& req,
        std::function<void(const drogon::HttpResponsePtr&)>&& callback);
};