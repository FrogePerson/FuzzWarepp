#include "RagRepository.h"

#include <drogon/drogon.h>
#include <iomanip>
#include <iostream>
#include <sstream>

namespace {

    std::string vectorToPgLiteral(const std::vector<float>& vec) {
        std::ostringstream oss;
        oss << std::fixed << std::setprecision(6) << '[';
        for (size_t i = 0; i < vec.size(); ++i) {
            if (i > 0) {
                oss << ',';
            }
            oss << vec[i];
        }
        oss << ']';
        return oss.str();
    }

    constexpr const char* kHybridSearchSql = R"sql(
WITH q AS (
    SELECT NULLIF(
        replace(plainto_tsquery('simple', $4)::text, ' & ', ' | '),
        ''
    )::tsquery AS tsq
),
scoped AS NOT MATERIALIZED (
    SELECT id, embedding, content_tsv
    FROM rag_chunks
    WHERE ($1 <= 0 OR inventory_id = $1)
      AND component_id = $2
),
vec_top AS (
    SELECT id,
           (1.0 - (embedding <=> $3::vector))::double precision AS vec_sim,
           ROW_NUMBER() OVER (ORDER BY embedding <=> $3::vector ASC) AS r_vec
    FROM scoped
    WHERE (1.0 - (embedding <=> $3::vector)) >= 0.42
    ORDER BY embedding <=> $3::vector ASC
    LIMIT 25
),
lex_top AS (
    SELECT s.id,
           ts_rank_cd(s.content_tsv, q.tsq, 32)::double precision AS lex_score,
           ROW_NUMBER() OVER (ORDER BY ts_rank_cd(s.content_tsv, q.tsq, 32) DESC) AS r_lex
    FROM scoped s, q
    WHERE q.tsq IS NOT NULL
      AND s.content_tsv @@ q.tsq
    ORDER BY lex_score DESC
    LIMIT 25
),
fused AS (
    SELECT COALESCE(v.id, l.id) AS id,
           COALESCE(v.vec_sim, 0.0)::double precision AS vec_sim,
           COALESCE(l.lex_score, 0.0)::double precision AS lex_score,
           (
               COALESCE(1.0 / (60.0 + v.r_vec), 0.0) +
               COALESCE(1.0 / (60.0 + l.r_lex), 0.0)
           )::double precision AS rrf_score
    FROM vec_top v
    FULL OUTER JOIN lex_top l ON v.id = l.id
)
SELECT s.id,
       s.document_id,
       s.chunk_index,
       s.section_path,
       s.content,
       f.vec_sim::double precision AS vec_sim,
       f.lex_score::double precision AS lex_score,
       f.rrf_score::double precision AS rrf_score
FROM fused f
JOIN rag_chunks s ON s.id = f.id
ORDER BY f.rrf_score DESC
LIMIT $5::integer
)sql";

}  // namespace



bool RagRepository::saveDocumentWithChunks(
    RagDocument& doc,
    std::vector<RagChunk>& chunks,
    std::string& outError)
{
    try {
        auto db = drogon::app().getDbClient();
        auto trans = db->newTransaction();

        if (doc.inventoryId > 0) {
            trans->execSqlSync(
                "DELETE FROM rag_documents "
                "WHERE inventory_id = $1 AND component_id = $2 AND file_path = $3",
                doc.inventoryId,
                doc.componentId,
                doc.filePath);

            auto rows = trans->execSqlSync(
                "INSERT INTO rag_documents (inventory_id, component_id, file_path, chapters) "
                "VALUES ($1, $2, $3, $4::jsonb) RETURNING id",
                doc.inventoryId,
                doc.componentId,
                doc.filePath,
                doc.chaptersJson);
            doc.id = rows[0]["id"].as<int>();
        }
        else {
            trans->execSqlSync(
                "DELETE FROM rag_documents "
                "WHERE inventory_id IS NULL AND component_id = $1 AND file_path = $2",
                doc.componentId,
                doc.filePath);

            auto rows = trans->execSqlSync(
                "INSERT INTO rag_documents (inventory_id, component_id, file_path, chapters) "
                "VALUES (NULL, $1, $2, $3::jsonb) RETURNING id",
                doc.componentId,
                doc.filePath,
                doc.chaptersJson);
            doc.id = rows[0]["id"].as<int>();
        }

        const int invIdForChunk = doc.inventoryId > 0 ? doc.inventoryId : 0;

        for (auto& chunk : chunks) {
            chunk.documentId = doc.id;
            chunk.inventoryId = invIdForChunk;
            chunk.componentId = doc.componentId;

            auto cRows = trans->execSqlSync(
                "INSERT INTO rag_chunks "
                "(document_id, inventory_id, component_id, section_path, chunk_index, content, embedding) "
                "VALUES ($1, $2, $3, $4, $5, $6, $7::vector) "
                "RETURNING id",
                chunk.documentId,
                chunk.inventoryId,
                chunk.componentId,
                chunk.sectionPath,
                chunk.chunkIndex,
                chunk.content,
                vectorToPgLiteral(chunk.embedding));

            chunk.id = cRows[0]["id"].as<int64_t>();
        }

        return true;
    }
    catch (const std::exception& e) {
        outError = std::string("DB error in saveDocumentWithChunks: ") + e.what();
        std::cerr << "[RagRepository] " << outError << std::endl;
        return false;
    }
}

std::vector<RagSearchHit> RagRepository::hybridSearch(
    int inventoryId,
    const std::string& componentId,
    const std::vector<float>& queryEmbedding,
    const std::string& rawQuery,
    int topK,
    std::string& outError)
{
    std::vector<RagSearchHit> hits;
    try {
        auto db = drogon::app().getDbClient();
        auto trans = db->newTransaction();

        trans->execSqlSync("SET LOCAL hnsw.iterative_scan = relaxed_order");

        const std::string vecStr = vectorToPgLiteral(queryEmbedding);
        const int clampedK = (topK < 1) ? 5 : (topK > 30 ? 30 : topK);

        auto rows = trans->execSqlSync(
            kHybridSearchSql,
            inventoryId, componentId, vecStr, rawQuery, clampedK);

        hits.reserve(rows.size());
        for (const auto& r : rows) {
            RagSearchHit h;
            h.chunkId = r["id"].as<int64_t>();
            h.documentId = r["document_id"].as<int>();
            h.chunkIndex = r["chunk_index"].as<int>();
            h.sectionPath = r["section_path"].as<std::string>();
            h.content = r["content"].as<std::string>();
            h.vecSim = r["vec_sim"].as<double>();
            h.lexScore = r["lex_score"].as<double>();
            h.rrfScore = r["rrf_score"].as<double>();
            hits.push_back(std::move(h));
        }
    }
    catch (const std::exception& e) {
        outError = std::string("DB error in hybridSearch: ") + e.what();
        std::cerr << "[RagRepository] " << outError << std::endl;
    }
    return hits;
}