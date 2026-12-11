CREATE TABLE IF NOT EXISTS inventories (
    id            SERIAL PRIMARY KEY,
    url           TEXT UNIQUE NOT NULL,
    board_name    TEXT NOT NULL,
    mcu_model     TEXT NOT NULL,
    mcu_vendor    TEXT NOT NULL DEFAULT '',
    mcu_core_hint TEXT NOT NULL DEFAULT '',
    created_at    TIMESTAMPTZ NOT NULL DEFAULT NOW()
);

CREATE TABLE IF NOT EXISTS inventory_devices (
    id               SERIAL PRIMARY KEY,
    inventory_id     INTEGER NOT NULL REFERENCES inventories(id) ON DELETE CASCADE,
    name             TEXT NOT NULL,
    type             TEXT NOT NULL,
    interface        TEXT NOT NULL DEFAULT '',
    pins             JSONB NOT NULL DEFAULT '[]'::jsonb,
    purpose          TEXT NOT NULL DEFAULT '',
    datasheet_needed BOOLEAN NOT NULL DEFAULT FALSE
);

CREATE INDEX IF NOT EXISTS idx_inventory_devices_inv_id
    ON inventory_devices(inventory_id);

CREATE EXTENSION IF NOT EXISTS vector;

CREATE TABLE IF NOT EXISTS rag_documents (
    id           SERIAL PRIMARY KEY,
    inventory_id INTEGER REFERENCES inventories(id) ON DELETE CASCADE,
    component_id TEXT NOT NULL,
    file_path    TEXT NOT NULL,
    chapters     JSONB NOT NULL DEFAULT '[]'::jsonb,
    created_at   TIMESTAMPTZ NOT NULL DEFAULT NOW()
);

CREATE TABLE IF NOT EXISTS rag_chunks (
    id           BIGSERIAL PRIMARY KEY,
    document_id  INTEGER NOT NULL REFERENCES rag_documents(id) ON DELETE CASCADE,
    inventory_id INTEGER NOT NULL DEFAULT 0,
    component_id TEXT NOT NULL,
    section_path TEXT NOT NULL DEFAULT '',
    chunk_index  INTEGER NOT NULL,
    content      TEXT NOT NULL,
    embedding    vector(768) NOT NULL,
    content_tsv  tsvector GENERATED ALWAYS AS (
                     to_tsvector('simple', coalesce(section_path, '') || ' ' || content)
                 ) STORED
);

CREATE INDEX IF NOT EXISTS idx_rag_documents_lookup
    ON rag_documents (component_id, file_path);

CREATE INDEX IF NOT EXISTS idx_rag_chunks_scope
    ON rag_chunks (inventory_id, component_id);

CREATE INDEX IF NOT EXISTS idx_rag_chunks_hnsw
    ON rag_chunks USING hnsw (embedding vector_cosine_ops);

CREATE INDEX IF NOT EXISTS idx_rag_chunks_tsv
    ON rag_chunks USING gin (content_tsv);