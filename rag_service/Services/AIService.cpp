#include "Services/AIService.h"

#include <algorithm>
#include <cmath>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iostream>
#include <memory>
#include <sstream>
#include <cctype>
#include <drogon/HttpAppFramework.h>

namespace fs = std::filesystem;

namespace {

    Json::Value buildResponseSchema() {
        Json::Value schema(Json::objectValue);
        schema["type"] = "OBJECT";

        schema["properties"]["board_name"]["type"] = "STRING";
        schema["properties"]["board_name"]["description"] = "Board name or revision, max 5 words";

        Json::Value mcu(Json::objectValue);
        mcu["type"] = "OBJECT";
        mcu["properties"]["model"]["type"] = "STRING";
        mcu["properties"]["model"]["description"] = "Exact MCU part number, e.g. 1986BE92FI";
        mcu["properties"]["vendor"]["type"] = "STRING";
        mcu["properties"]["vendor"]["description"] = "Short manufacturer name only, 1-2 words, e.g. Milandr";
        mcu["properties"]["core_hint"]["type"] = "STRING";
        mcu["properties"]["core_hint"]["description"] = "CPU core architecture, e.g. ARM Cortex-M3";
        mcu["required"].append("model");
        mcu["required"].append("vendor");
        mcu["required"].append("core_hint");
        schema["properties"]["mcu"] = mcu;

        Json::Value devItem(Json::objectValue);
        devItem["type"] = "OBJECT";
        devItem["properties"]["name"]["type"] = "STRING";
        devItem["properties"]["name"]["description"] = "Chip part number or peripheral name";
        devItem["properties"]["type"]["type"] = "STRING";
        devItem["properties"]["type"]["enum"].append("internal_peripheral");
        devItem["properties"]["type"]["enum"].append("external_chip");
        devItem["properties"]["interface"]["type"] = "STRING";
        devItem["properties"]["interface"]["description"] = "Bus or interface name, e.g. UART, SPI, USB, GPIO";
        devItem["properties"]["pins"]["type"] = "ARRAY";
        devItem["properties"]["pins"]["items"]["type"] = "STRING";
        devItem["properties"]["purpose"]["type"] = "STRING";
        devItem["properties"]["purpose"]["description"] = "Concise 1-sentence description in Russian";
        devItem["properties"]["datasheet_needed"]["type"] = "BOOLEAN";
        devItem["required"].append("name");
        devItem["required"].append("type");
        devItem["required"].append("purpose");
        devItem["required"].append("datasheet_needed");

        schema["properties"]["devices"]["type"] = "ARRAY";
        schema["properties"]["devices"]["items"] = devItem;

        schema["required"].append("board_name");
        schema["required"].append("mcu");
        schema["required"].append("devices");
        return schema;
    }

    std::string getGeminiApiBase() {
        const char* baseEnv = std::getenv("GEMINI_API_BASE");
        return (baseEnv && *baseEnv) ? std::string(baseEnv) : std::string("https://generativelanguage.googleapis.com");
    }

    std::string getGeminiModel() {
        const char* modelEnv = std::getenv("GEMINI_MODEL");
        return (modelEnv && *modelEnv) ? std::string(modelEnv) : std::string("gemini-3.5-flash");
    }

    std::string getEmbedModel() {
        const char* env = std::getenv("GEMINI_EMBED_MODEL");
        return (env && *env) ? std::string(env) : std::string("gemini-embedding-001");
    }

    bool parseJsonString(const std::string& raw, Json::Value& out, std::string& err) {
        Json::CharReaderBuilder readerBuilder;
        std::istringstream iss(raw);
        return Json::parseFromStream(readerBuilder, iss, &out, &err);
    }

    std::vector<float> parseAndNormalizeEmbedding(const Json::Value& valuesNode) {
        std::vector<float> vec;
        if (!valuesNode.isArray()) {
            return vec;
        }

        vec.reserve(valuesNode.size());
        double normSq = 0.0;
        for (const auto& v : valuesNode) {
            float f = v.asFloat();
            vec.push_back(f);
            normSq += static_cast<double>(f) * static_cast<double>(f);
        }

        const double norm = std::sqrt(normSq);
        if (norm > 1e-12) {
            const float inv = static_cast<float>(1.0 / norm);
            for (float& f : vec) {
                f *= inv;
            }
        }
        return vec;
    }

    double extractRetryDelaySec(const std::string& error) {
        const std::string key = "\"retryDelay\"";
        size_t pos = error.find(key);
        if (pos != std::string::npos) {
            pos = error.find(':', pos + key.size());
            if (pos != std::string::npos) {
                while (pos < error.size() && !std::isdigit(static_cast<unsigned char>(error[pos]))) {
                    ++pos;
                }
                size_t end = pos;
                while (end < error.size() &&
                    (std::isdigit(static_cast<unsigned char>(error[end])) || error[end] == '.')) {
                    ++end;
                }
                if (end > pos) {
                    try {
                        double val = std::stod(error.substr(pos, end - pos));
                        return std::clamp(val + 2.0, 3.0, 65.0);
                    }
                    catch (...) {}
                }
            }
        }
        return 20.0;
    }

    EmbedProvider getActiveEmbedProvider() {
        const char* env = std::getenv("EMBED_PROVIDER");
        if (env && *env) {
            std::string val(env);
            if (val == "local" || val == "ollama") {
                return EmbedProvider::LocalOllama;
            }
            if (val == "gemini") {
                return EmbedProvider::Gemini;
            }
        }
        return AIService::EMBED_PROVIDER;
    }

    std::string getGeminiEmbedModel() {
        const char* env = std::getenv("GEMINI_EMBED_MODEL");
        return (env && *env) ? std::string(env) : std::string(AIService::DEFAULT_GEMINI_EMBED_MODEL);
    }

    std::string getLocalEmbedUrl() {
        const char* env = std::getenv("LOCAL_EMBED_URL");
        return (env && *env) ? std::string(env) : std::string(AIService::DEFAULT_LOCAL_EMBED_URL);
    }

    std::string getLocalEmbedModel() {
        const char* env = std::getenv("LOCAL_EMBED_MODEL");
        return (env && *env) ? std::string(env) : std::string(AIService::DEFAULT_LOCAL_EMBED_MODEL);
    }
}  // namespace

const std::string AIService::API_KEY = []() {
    const char* env = std::getenv("GEMINI_API_KEY");
    return env ? std::string(env) : std::string();
    }();

void AIService::sendToAI(
    drogon::HttpRequestPtr& req,
    RawCallback callback,
    const std::string& customPath,
    double timeoutSec)
{
    if (API_KEY.empty()) {
        callback(false, "", "Environment variable GEMINI_API_KEY is not set");
        return;
    }

    const std::string apiBase = getGeminiApiBase();
    const std::string targetPath = customPath.empty()
        ? ("/v1beta/models/" + getGeminiModel() + ":generateContent")
        : customPath;

    req->setPathEncode(false);
    req->setPath(targetPath);
    req->setMethod(drogon::Post);
    req->addHeader("x-goog-api-key", API_KEY);
    req->addHeader("Connection", "close");

    std::cout << "[AIService] POST " << apiBase << targetPath << std::endl;

    auto client = drogon::HttpClient::newHttpClient(apiBase);
    client->sendRequest(
        req,
        [client, callback = std::move(callback)](
            drogon::ReqResult result,
            const drogon::HttpResponsePtr& resp) {
                if (result != drogon::ReqResult::Ok || !resp) {
                    callback(false, "", "Network error calling Gemini API");
                    return;
                }

                if (resp->getStatusCode() != drogon::k200OK) {
                    callback(false, "",
                        "Gemini API returned HTTP " +
                        std::to_string(static_cast<int>(resp->getStatusCode())) +
                        ": " + std::string(resp->getBody()));
                    return;
                }

                auto geminiJson = resp->getJsonObject();
                if (!geminiJson) {
                    callback(false, "", "Invalid JSON in Gemini API response");
                    return;
                }

                if (geminiJson->isMember("candidates")) {
                    const auto& candidates = (*geminiJson)["candidates"];
                    if (!candidates.isArray() || candidates.empty()) {
                        callback(false, "", "Empty candidates array in Gemini response");
                        return;
                    }
                    const auto& parts = candidates[0]["content"]["parts"];
                    if (!parts.isArray() || parts.empty() || !parts[0].isMember("text")) {
                        callback(false, "", "Missing text block in Gemini response");
                        return;
                    }
                    callback(true, parts[0]["text"].asString(), "");
                    return;
                }

                callback(true, std::string(resp->getBody()), "");
        },
        timeoutSec
    );
}

void AIService::GetInventoryFromPdf(const std::string& pdfUrl, JsonCallback callback) {
    if (!fs::exists(pdfUrl) || !fs::is_regular_file(pdfUrl)) {
        callback(false, Json::Value(), "File not found: " + pdfUrl);
        return;
    }

    std::ifstream in(pdfUrl, std::ios::binary);
    if (!in) {
        callback(false, Json::Value(), "Failed to open file: " + pdfUrl);
        return;
    }

    std::ostringstream buffer;
    buffer << in.rdbuf();
    const std::string pdfBytes = buffer.str();

    const std::string pdfBase64 = drogon::utils::base64Encode(
        reinterpret_cast<const unsigned char*>(pdfBytes.data()),
        pdfBytes.size());

    Json::Value pdfPart(Json::objectValue);
    pdfPart["inline_data"]["mime_type"] = "application/pdf";
    pdfPart["inline_data"]["data"] = pdfBase64;

    Json::Value textPart(Json::objectValue);
    textPart["text"] =
        "Analyze the technical documentation, tables, and electrical schematics in this PDF. "
        "Identify the target microcontroller (mcu) and compile a list of all peripherals and external chips (devices): "
        "active internal MCU peripherals (type = internal_peripheral: UART, GPIO, timers, Flash, etc.) "
        "and external chips/components on the board (type = external_chip), including those labeled only on schematics. "
        "Do NOT include the main MCU itself inside the devices array. "
        "Keep every string field strictly concise: vendor must be only the company name (1-2 words), never repeat text. "
        "For each device specify interface, connected pins, whether a separate datasheet is needed "
        "(true if firmware talks to it over a bus/protocol; false for power/LEDs), "
        "and write the purpose field concisely in Russian.";

    Json::Value content(Json::objectValue);
    content["parts"].append(pdfPart);
    content["parts"].append(textPart);

    Json::Value payload(Json::objectValue);
    payload["contents"].append(content);
    payload["generationConfig"]["temperature"] = 0.1;
    payload["generationConfig"]["maxOutputTokens"] = 4096;
    payload["generationConfig"]["responseMimeType"] = "application/json";
    payload["generationConfig"]["responseSchema"] = buildResponseSchema();

    auto req = drogon::HttpRequest::newHttpJsonRequest(payload);

    std::cout << "[AIService] Sending PDF (" << pdfBytes.size() << " bytes) for analysis..." << std::endl;

    sendToAI(req, [callback = std::move(callback)](
        bool ok,
        const std::string& rawText,
        const std::string& error) {
            if (!ok) {
                callback(false, Json::Value(), error);
                return;
            }

            Json::Value inventory;
            std::string parseErr;
            if (!parseJsonString(rawText, inventory, parseErr)) {
                callback(false, Json::Value(), "Failed to parse JSON from Gemini: " + parseErr);
                return;
            }

            callback(true, inventory, "");
        });
}

void AIService::sendEmbeddingRequest(
    const std::vector<std::string>& batch,
    bool isQuery,
    BatchEmbedCallback callback)
{
    if (batch.empty()) {
        callback(true, {}, "");
        return;
    }

    const EmbedProvider provider = getActiveEmbedProvider();

    if (provider == EmbedProvider::Gemini) {
        const std::string model = getGeminiEmbedModel();
        const std::string targetPath = "/v1beta/models/" + model + ":batchEmbedContents";
        const std::string taskType = isQuery ? "RETRIEVAL_QUERY" : "RETRIEVAL_DOCUMENT";

        Json::Value payload(Json::objectValue);
        payload["requests"] = Json::Value(Json::arrayValue);

        for (const auto& text : batch) {
            Json::Value part(Json::objectValue);
            part["text"] = text;

            Json::Value item(Json::objectValue);
            item["model"] = "models/" + model;
            item["content"]["parts"].append(part);
            item["taskType"] = taskType;
            item["outputDimensionality"] = EMBEDDING_DIM;
            payload["requests"].append(item);
        }

        auto req = drogon::HttpRequest::newHttpJsonRequest(payload);

        sendToAI(
            req,
            [expectedCount = batch.size(), callback = std::move(callback)](
                bool ok,
                const std::string& rawBody,
                const std::string& error) {
                    if (!ok) {
                        callback(false, {}, error);
                        return;
                    }

                    Json::Value json;
                    std::string parseErr;
                    if (!parseJsonString(rawBody, json, parseErr) ||
                        !json.isMember("embeddings") ||
                        !json["embeddings"].isArray()) {
                        callback(false, {}, "Invalid JSON in Gemini batchEmbedContents response: " + parseErr);
                        return;
                    }

                    const auto& embs = json["embeddings"];
                    if (embs.size() != expectedCount) {
                        callback(false, {}, "Gemini embedding count mismatch");
                        return;
                    }

                    std::vector<std::vector<float>> vectors;
                    vectors.reserve(expectedCount);
                    for (Json::ArrayIndex i = 0; i < embs.size(); ++i) {
                        auto vec = parseAndNormalizeEmbedding(embs[i]["values"]);
                        if (static_cast<int>(vec.size()) != EMBEDDING_DIM) {
                            callback(false, {}, "Unexpected Gemini embedding dimension: " + std::to_string(vec.size()));
                            return;
                        }
                        vectors.push_back(std::move(vec));
                    }

                    callback(true, vectors, "");
            },
            targetPath,
            120.0);
        return;
    }

    // Local container branch (Ollama /api/embed)
    const std::string apiBase = getLocalEmbedUrl();
    const std::string model = getLocalEmbedModel();

    Json::Value payload(Json::objectValue);
    payload["model"] = model;
    payload["input"] = Json::Value(Json::arrayValue);
    for (const auto& text : batch) {
        payload["input"].append(text);
    }

    auto req = drogon::HttpRequest::newHttpJsonRequest(payload);
    req->setPathEncode(false);
    req->setPath(DEFAULT_LOCAL_EMBED_PATH);
    req->setMethod(drogon::Post);
    req->addHeader("Connection", "close");

    std::cout << "[AIService] POST " << apiBase << DEFAULT_LOCAL_EMBED_PATH
        << " (model=" << model << ", batch=" << batch.size() << ")" << std::endl;

    auto client = drogon::HttpClient::newHttpClient(apiBase);
    client->sendRequest(
        req,
        [client, expectedCount = batch.size(), callback = std::move(callback)](
            drogon::ReqResult result,
            const drogon::HttpResponsePtr& resp) {
                if (result != drogon::ReqResult::Ok || !resp) {
                    callback(false, {}, "Network error calling local embedding container");
                    return;
                }
                if (resp->getStatusCode() != drogon::k200OK) {
                    callback(false, {},
                        "Local embedder returned HTTP " +
                        std::to_string(static_cast<int>(resp->getStatusCode())) +
                        ": " + std::string(resp->getBody()));
                    return;
                }

                auto json = resp->getJsonObject();
                if (!json || !json->isMember("embeddings") || !(*json)["embeddings"].isArray()) {
                    callback(false, {}, "Invalid JSON in local embedder response");
                    return;
                }

                const auto& embs = (*json)["embeddings"];
                if (embs.size() != expectedCount) {
                    callback(false, {}, "Local embedding count mismatch");
                    return;
                }

                std::vector<std::vector<float>> vectors;
                vectors.reserve(expectedCount);
                for (Json::ArrayIndex i = 0; i < embs.size(); ++i) {
                    auto vec = parseAndNormalizeEmbedding(embs[i]);
                    if (static_cast<int>(vec.size()) != EMBEDDING_DIM) {
                        callback(false, {}, "Unexpected local embedding dimension: " + std::to_string(vec.size()));
                        return;
                    }
                    vectors.push_back(std::move(vec));
                }

                callback(true, vectors, "");
        },
        120.0);
}

void AIService::embedQuery(const std::string& text, EmbedCallback callback) {
    sendEmbeddingRequest(
        { text },
        true,
        [callback = std::move(callback)](
            bool ok,
            const std::vector<std::vector<float>>& embeddings,
            const std::string& error) {
                if (!ok) {
                    callback(false, {}, error);
                    return;
                }
                if (embeddings.empty()) {
                    callback(false, {}, "Empty embedding response for query");
                    return;
                }
                callback(true, embeddings[0], "");
        });
}

void AIService::embedBatch(const std::vector<std::string>& texts, BatchEmbedCallback callback) {
    if (texts.empty()) {
        callback(true, {}, "");
        return;
    }

    auto state = std::make_shared<BatchState>();
    state->texts = texts;
    state->results.reserve(texts.size());
    state->callback = std::move(callback);

    state->sendNext = [state](size_t offset, int attempt) {
        if (offset >= state->texts.size()) {
            auto cb = std::move(state->callback);
            auto res = std::move(state->results);
            state->sendNext = nullptr;
            cb(true, res, "");
            return;
        }

        const size_t end = (std::min)(offset + EMBED_BATCH_SIZE, state->texts.size());
        std::vector<std::string> slice(
            state->texts.begin() + static_cast<std::ptrdiff_t>(offset),
            state->texts.begin() + static_cast<std::ptrdiff_t>(end));

        std::cout << "[AIService] Embedding batch [" << offset << ".." << (end - 1)
            << "] of " << state->texts.size()
            << " (attempt " << (attempt + 1) << ")" << std::endl;

        AIService::sendEmbeddingRequest(
            slice,
            false,
            [state, offset, end, attempt](
                bool ok,
                const std::vector<std::vector<float>>& batchVecs,
                const std::string& error) {
                    auto fail = [&](const std::string& msg) {
                        auto cb = std::move(state->callback);
                        state->sendNext = nullptr;
                        cb(false, {}, msg);
                        };

                    if (!ok) {
                        const bool isRateLimit =
                            error.find("HTTP 429") != std::string::npos ||
                            error.find("HTTP 503") != std::string::npos;

                        if (isRateLimit && attempt < EMBED_MAX_RETRIES) {
                            const double delaySec = extractRetryDelaySec(error);
                            std::cout << "[AIService] Rate limited (429/503), retrying batch ["
                                << offset << ".." << (end - 1) << "] in "
                                << delaySec << "s..." << std::endl;

                            drogon::app().getLoop()->runAfter(delaySec, [state, offset, attempt]() {
                                if (state->sendNext) {
                                    state->sendNext(offset, attempt + 1);
                                }
                                });
                            return;
                        }

                        fail(error);
                        return;
                    }

                    for (const auto& vec : batchVecs) {
                        state->results.push_back(vec);
                    }

                    state->sendNext(end, 0);
            });
        };

    state->sendNext(0, 0);
}