#pragma once

#include <cstddef>
#include <string>
#include <vector>

#include "../Repository/RagModels.h"

struct ChunkingConfig {
    size_t maxChunkChars = 1800;
    size_t overlapChars = 220;
};

class ChunkingService {
public:
    static std::vector<RagChunk> splitMarkdown(
        const std::string& rawMarkdown,
        const ChunkingConfig& cfg = {});

    static std::string buildEmbeddingInput(
        const std::string& componentId,
        const RagChunk& chunk);
};