#pragma once

#include <drogon/HttpClient.h>
#include <json/json.h>
#include <cstddef>
#include <functional>
#include <string>
#include <vector>

enum class EmbedProvider {
    Gemini,
    LocalOllama
};

class AIService {
public:
    using RawCallback = std::function<void(bool ok, const std::string& rawText, const std::string& error)>;
    using JsonCallback = std::function<void(bool ok, const Json::Value& data, const std::string& error)>;
    using EmbedCallback = std::function<void(bool ok, const std::vector<float>& embedding, const std::string& error)>;
    using BatchEmbedCallback = std::function<void(bool ok, const std::vector<std::vector<float>>& embeddings, const std::string& error)>;

    static constexpr EmbedProvider EMBED_PROVIDER = EmbedProvider::Gemini;
    static constexpr int EMBEDDING_DIM = 768;
    static constexpr size_t EMBED_BATCH_SIZE = 25;
    static constexpr int EMBED_MAX_RETRIES = 5;

    static constexpr const char* DEFAULT_GEMINI_EMBED_MODEL = "gemini-embedding-001";
    static constexpr const char* DEFAULT_LOCAL_EMBED_URL = "http://ollama:11434";
    static constexpr const char* DEFAULT_LOCAL_EMBED_PATH = "/api/embed";
    static constexpr const char* DEFAULT_LOCAL_EMBED_MODEL = "embeddinggemma";

    static const std::string API_KEY;

    static void sendToAI(
        drogon::HttpRequestPtr& req,
        RawCallback callback,
        const std::string& customPath = "",
        double timeoutSec = 180.0);

    static void GetInventoryFromPdf(const std::string& pdfUrl, JsonCallback callback);
    static void embedQuery(const std::string& text, EmbedCallback callback);
    static void embedBatch(const std::vector<std::string>& texts, BatchEmbedCallback callback);

private:
    struct BatchState {
        std::vector<std::string> texts;
        std::vector<std::vector<float>> results;
        BatchEmbedCallback callback;
        std::function<void(size_t, int)> sendNext;
    };

    static void sendEmbeddingRequest(
        const std::vector<std::string>& batch,
        bool isQuery,
        BatchEmbedCallback callback);
};