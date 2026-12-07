#pragma once

#include <drogon/HttpController.h>

class DocsController : public drogon::HttpController<DocsController> {
public:
    METHOD_LIST_BEGIN
        ADD_METHOD_TO(DocsController::extractToc, "/api/docs/toc", drogon::Post);
    ADD_METHOD_TO(DocsController::convertToMarkdown, "/api/docs/convert", drogon::Post);
    METHOD_LIST_END

    void extractToc(
            const drogon::HttpRequestPtr& req,
            std::function<void(const drogon::HttpResponsePtr&)>&& callback);

    void convertToMarkdown(
        const drogon::HttpRequestPtr& req,
        std::function<void(const drogon::HttpResponsePtr&)>&& callback);
};