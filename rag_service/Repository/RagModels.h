#pragma once

#include <cstdint>
#include <string>
#include <vector>

struct RagDocument {
    int id = 0;
    int inventoryId = 0;
    std::string componentId;
    std::string filePath;
    std::string chaptersJson = "[]";
};

struct RagChunk {
    int64_t id = 0;
    int documentId = 0;
    int inventoryId = 0;
    std::string componentId;
    std::string sectionPath;
    int chunkIndex = 0;
    std::string content;
    std::vector<float> embedding;
};

struct RagSearchHit {
    int64_t chunkId = 0;
    int documentId = 0;
    int chunkIndex = 0;
    std::string sectionPath;
    std::string content;
    double vecSim = 0.0;
    double lexScore = 0.0;
    double rrfScore = 0.0;
};