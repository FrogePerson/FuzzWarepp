#include "DocsController.h"
#include "../Services/DocsService.h"

#include <drogon/HttpClient.h>
#include <drogon/MultiPart.h>
#include <cstdlib>
#include <iostream>

namespace {

    std::string getDocConverterUrl() {
        const char* envUrl = std::getenv("DOC_CONVERTER_URL");
        return (envUrl && *envUrl) ? std::string(envUrl) : std::string("http://doc-converter:8082");
    }

    drogon::HttpResponsePtr makeErrorResp(drogon::HttpStatusCode code, const std::string& msg) {
        Json::Value err;
        err["ok"] = false;
        err["error"] = msg;
        auto resp = drogon::HttpResponse::newHttpJsonResponse(err);
        resp->setStatusCode(code);
        return resp;
    }

}  // namespace

void DocsController::extractToc(
    const drogon::HttpRequestPtr& req,
    std::function<void(const drogon::HttpResponsePtr&)>&& callback)
{
    try {
        drogon::MultiPartParser parser;
        if (parser.parse(req) != 0 || parser.getFiles().empty()) {
            callback(makeErrorResp(drogon::k400BadRequest, "Document file is missing"));
            return;
        }

        const auto& file = parser.getFiles()[0];
        std::string saveErr;
        const std::string savedPath =
            DocsService::saveDocument(file.getFileName(), file.fileContent(), saveErr);

        if (savedPath.empty()) {
            callback(makeErrorResp(drogon::k400BadRequest, saveErr));
            return;
        }

        Json::Value payload;
        payload["file_path"] = savedPath;

        auto convReq = drogon::HttpRequest::newHttpJsonRequest(payload);
        convReq->setMethod(drogon::Post);
        convReq->setPath("/api/toc");
        convReq->addHeader("Connection", "close");

        auto client = drogon::HttpClient::newHttpClient(getDocConverterUrl());
        client->sendRequest(
            convReq,
            [client, savedPath, callback = std::move(callback)](
                drogon::ReqResult result,
                const drogon::HttpResponsePtr& convResp) {
                    try {
                        if (result != drogon::ReqResult::Ok || !convResp) {
                            callback(makeErrorResp(drogon::k502BadGateway, "Failed to reach doc-converter"));
                            return;
                        }

                        auto convJson = convResp->getJsonObject();
                        if (convResp->getStatusCode() == drogon::k200OK && convJson) {
                            Json::Value body = *convJson;
                            body["saved_path"] = savedPath;
                            auto resp = drogon::HttpResponse::newHttpJsonResponse(body);
                            resp->setStatusCode(drogon::k200OK);
                            callback(resp);
                            return;
                        }

                        std::string errMsg = "doc-converter returned HTTP " +
                            std::to_string(static_cast<int>(convResp->getStatusCode()));
                        if (convJson && convJson->isMember("detail")) {
                            errMsg = (*convJson)["detail"].asString();
                        }
                        callback(makeErrorResp(drogon::k502BadGateway, errMsg));
                    }
                    catch (const std::exception& e) {
                        std::cerr << "[Orchestrator | Docs] extractToc callback error: " << e.what() << std::endl;
                        callback(makeErrorResp(drogon::k500InternalServerError, e.what()));
                    }
            },
            120.0
        );
    }
    catch (const std::exception& e) {
        std::cerr << "[Orchestrator | Docs] Exception in extractToc: " << e.what() << std::endl;
        callback(makeErrorResp(drogon::k500InternalServerError, e.what()));
    }
    catch (...) {
        callback(makeErrorResp(drogon::k500InternalServerError, "Unknown internal error"));
    }
}

void DocsController::convertToMarkdown(
    const drogon::HttpRequestPtr& req,
    std::function<void(const drogon::HttpResponsePtr&)>&& callback)
{
    try {
        auto json = req->getJsonObject();
        if (!json || !json->isMember("file_path") || (*json)["file_path"].asString().empty()) {
            callback(makeErrorResp(drogon::k400BadRequest, "Missing field: file_path"));
            return;
        }

        Json::Value payload;
        payload["file_path"] = (*json)["file_path"].asString();
        payload["ranges"] = json->isMember("ranges") ? (*json)["ranges"] : Json::Value(Json::arrayValue);
        payload["save_markdown"] = json->isMember("save_markdown") ? (*json)["save_markdown"].asBool() : false;

        auto convReq = drogon::HttpRequest::newHttpJsonRequest(payload);
        convReq->setMethod(drogon::Post);
        convReq->setPath("/api/to-markdown");
        convReq->addHeader("Connection", "close");

        auto client = drogon::HttpClient::newHttpClient(getDocConverterUrl());
        client->sendRequest(
            convReq,
            [client, callback = std::move(callback)](
                drogon::ReqResult result,
                const drogon::HttpResponsePtr& convResp) {
                    try {
                        if (result != drogon::ReqResult::Ok || !convResp) {
                            callback(makeErrorResp(drogon::k502BadGateway, "Failed to reach doc-converter"));
                            return;
                        }

                        auto convJson = convResp->getJsonObject();
                        if (convResp->getStatusCode() == drogon::k200OK && convJson) {
                            auto resp = drogon::HttpResponse::newHttpJsonResponse(*convJson);
                            resp->setStatusCode(drogon::k200OK);
                            callback(resp);
                            return;
                        }

                        std::string errMsg = "doc-converter returned HTTP " +
                            std::to_string(static_cast<int>(convResp->getStatusCode()));
                        if (convJson && convJson->isMember("detail")) {
                            errMsg = (*convJson)["detail"].asString();
                        }
                        callback(makeErrorResp(drogon::k502BadGateway, errMsg));
                    }
                    catch (const std::exception& e) {
                        std::cerr << "[Orchestrator | Docs] convertToMarkdown callback error: " << e.what() << std::endl;
                        callback(makeErrorResp(drogon::k500InternalServerError, e.what()));
                    }
            },
            300.0
        );
    }
    catch (const std::exception& e) {
        std::cerr << "[Orchestrator | Docs] Exception in convertToMarkdown: " << e.what() << std::endl;
        callback(makeErrorResp(drogon::k500InternalServerError, e.what()));
    }
    catch (...) {
        callback(makeErrorResp(drogon::k500InternalServerError, "Unknown internal error"));
    }
}