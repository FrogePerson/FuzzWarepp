#pragma once

#include <json/json.h>
#include <functional>
#include <string>
#include <vector>

#include "Repository/RagModels.h"

struct RagIndexSummary {
    int documentId = 0;
    int pagesProcessed = 0;
    size_t charsCount = 0;
    size_t chunksCount = 0;
};

class RagService {
public:
    using IndexCallback = std::function<void(bool ok, const RagIndexSummary& summary, const std::string& error)>;
    using SearchCallback = std::function<void(bool ok, const std::vector<RagSearchHit>& hits, const std::string& error)>;

    static void indexDocument(
        int inventoryId,
        const std::string& componentId,
        const std::string& filePath,
        const Json::Value& ranges,
        IndexCallback callback);

    static void search(
        int inventoryId,
        const std::string& componentId,
        const std::string& query,
        int topK,
        SearchCallback callback);

    static std::string formatContextForLlm(
        const std::string& componentId,
        const std::vector<RagSearchHit>& hits,
        size_t maxChars = 12000);
};