#pragma once

#include <string>
#include <vector>

#include "Repository/RagModels.h"

class RagRepository {
public:
    static bool saveDocumentWithChunks(
        RagDocument& doc,
        std::vector<RagChunk>& chunks,
        std::string& outError);

    static std::vector<RagSearchHit> hybridSearch(
        int inventoryId,
        const std::string& componentId,
        const std::vector<float>& queryEmbedding,
        const std::string& rawQuery,
        int topK,
        std::string& outError);
};