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