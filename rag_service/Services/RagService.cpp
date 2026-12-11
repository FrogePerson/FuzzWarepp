#include "RagService.h"
#include "AIService.h"
#include "ChunkingService.h"
#include "../Repository/RagRepository.h"

#include <drogon/HttpClient.h>
#include <algorithm>
#include <cstdlib>
#include <iomanip>
#include <iostream>
#include <sstream>

namespace {

    std::string getDocConverterUrl() {
        const char* envUrl = std::getenv("DOC_CONVERTER_URL");
        return (envUrl && *envUrl) ? std::string(envUrl) : std::string("http://doc-converter:8082");
    }

    std::string jsonToCompactString(const Json::Value& v) {
        Json::StreamWriterBuilder writer;
        writer["indentation"] = "";
        return Json::writeString(writer, v);
    }

}  // namespace

void RagService::indexDocument(
    int inventoryId,
    const std::string& componentId,
    const std::string& filePath,
    const Json::Value& ranges,
    IndexCallback callback)
{
    if (componentId.empty() || filePath.empty()) {
        callback(false, {}, "component_id and file_path are required");
        return;
    }

    Json::Value convPayload(Json::objectValue);
    convPayload["file_path"] = filePath;
    convPayload["ranges"] = ranges.isArray() ? ranges : Json::Value(Json::arrayValue);
    convPayload["save_markdown"] = false;

    auto convReq = drogon::HttpRequest::newHttpJsonRequest(convPayload);
    convReq->setMethod(drogon::Post);
    convReq->setPath("/api/to-markdown");
    convReq->addHeader("Connection", "close");

    std::cout << "[RagService] Requesting Markdown from doc-converter for component="
        << componentId << ", file=" << filePath << std::endl;

    auto client = drogon::HttpClient::newHttpClient(getDocConverterUrl());
    client->sendRequest(
        convReq,
        [client, inventoryId, componentId, filePath, ranges, callback = std::move(callback)](
            drogon::ReqResult result,
            const drogon::HttpResponsePtr& resp) mutable {
                if (result != drogon::ReqResult::Ok || !resp) {
                    callback(false, {}, "Failed to reach doc-converter");
                    return;
                }
                auto convJson = resp->getJsonObject();
                if (resp->getStatusCode() != drogon::k200OK || !convJson || !convJson->isMember("markdown")) {
                    std::string err = "doc-converter returned HTTP " +
                        std::to_string(static_cast<int>(resp->getStatusCode()));
                    if (convJson && convJson->isMember("detail")) {
                        err = (*convJson)["detail"].asString();
                    }
                    callback(false, {}, err);
                    return;
                }

                const std::string markdown = (*convJson)["markdown"].asString();
                const int pagesProcessed = (*convJson).get("pages_processed", 0).asInt();

                auto chunks = ChunkingService::splitMarkdown(markdown);
                if (chunks.empty()) {
                    callback(false, {}, "No text chunks extracted from selected chapters");
                    return;
                }

                std::cout << "[RagService] Split Markdown (" << markdown.size()
                    << " chars) into " << chunks.size() << " chunks" << std::endl;

                std::vector<std::string> embedInputs;
                embedInputs.reserve(chunks.size());
                for (const auto& ch : chunks) {
                    embedInputs.push_back(ChunkingService::buildEmbeddingInput(componentId, ch));
                }

                auto sharedChunks = std::make_shared<std::vector<RagChunk>>(std::move(chunks));
                const size_t charsCount = markdown.size();

                AIService::embedBatch(
                    embedInputs,
                    [inventoryId, componentId, filePath, ranges, pagesProcessed, charsCount,
                    sharedChunks, callback = std::move(callback)](
                        bool embOk,
                        const std::vector<std::vector<float>>& vectors,
                        const std::string& embErr) {
                            if (!embOk) {
                                callback(false, {}, embErr);
                                return;
                            }
                            if (vectors.size() != sharedChunks->size()) {
                                callback(false, {}, "Embedding count does not match chunk count");
                                return;
                            }

                            for (size_t i = 0; i < sharedChunks->size(); ++i) {
                                (*sharedChunks)[i].embedding = vectors[i];
                            }

                            RagDocument doc;
                            doc.inventoryId = inventoryId;
                            doc.componentId = componentId;
                            doc.filePath = filePath;
                            doc.chaptersJson = jsonToCompactString(
                                ranges.isArray() ? ranges : Json::Value(Json::arrayValue));

                            std::string dbErr;
                            if (!RagRepository::saveDocumentWithChunks(doc, *sharedChunks, dbErr)) {
                                callback(false, {}, dbErr);
                                return;
                            }

                            RagIndexSummary summary;
                            summary.documentId = doc.id;
                            summary.pagesProcessed = pagesProcessed;
                            summary.charsCount = charsCount;
                            summary.chunksCount = sharedChunks->size();

                            std::cout << "[RagService] Indexed document_id=" << summary.documentId
                                << " (" << summary.chunksCount << " chunks) for "
                                << componentId << std::endl;

                            callback(true, summary, "");
                    });
        },
        300.0
    );
}

void RagService::search(
    int inventoryId,
    const std::string& componentId,
    const std::string& query,
    int topK,
    SearchCallback callback)
{
    if (componentId.empty() || query.empty()) {
        callback(false, {}, "component_id and query are required");
        return;
    }

    AIService::embedQuery(
        query,
        [inventoryId, componentId, query, topK, callback = std::move(callback)](
            bool ok,
            const std::vector<float>& qVec,
            const std::string& err) {
                if (!ok) {
                    callback(false, {}, err);
                    return;
                }

                std::string dbErr;
                auto hits = RagRepository::hybridSearch(
                    inventoryId, componentId, qVec, query, topK, dbErr);

                if (!dbErr.empty()) {
                    callback(false, {}, dbErr);
                    return;
                }

                callback(true, hits, "");
        });
}

std::string RagService::formatContextForLlm(
    const std::string& componentId,
    const std::vector<RagSearchHit>& hits,
    size_t maxChars)
{
    std::vector<RagSearchHit> selected;
    size_t totalChars = 0;
    for (const auto& h : hits) {
        if (totalChars + h.content.size() > maxChars && !selected.empty()) {
            break;
        }
        selected.push_back(h);
        totalChars += h.content.size();
    }

    std::sort(selected.begin(), selected.end(), [](const RagSearchHit& a, const RagSearchHit& b) {
        if (a.documentId != b.documentId) {
            return a.documentId < b.documentId;
        }
        return a.chunkIndex < b.chunkIndex;
        });

    std::ostringstream oss;
    oss << "<datasheet_context component=\"" << componentId << "\">\n";
    for (const auto& h : selected) {
        oss << "<chunk id=\"" << h.chunkId
            << "\" section=\"" << h.sectionPath
            << "\" rrf=\"" << std::fixed << std::setprecision(4) << h.rrfScore << "\">\n"
            << h.content << "\n"
            << "</chunk>\n";
    }
    oss << "</datasheet_context>";
    return oss.str();
}