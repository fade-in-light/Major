-- Migration 008 : accessoires (etape 15) — gobos, gelatines, diffuseurs, iris.
-- La bibliotheque est propre au projet ; une fixture porte jusqu'a quatre accessoires,
-- un par emplacement (slot 1..4).

CREATE TABLE IF NOT EXISTS accessory (
  id TEXT PRIMARY KEY,
  project_id TEXT,
  kind TEXT NOT NULL,
  name TEXT NOT NULL,
  reference TEXT NOT NULL DEFAULT '',
  transmission REAL NOT NULL DEFAULT 1.0,
  mired_shift REAL NOT NULL DEFAULT 0.0,
  angle_degrees REAL NOT NULL DEFAULT 0.0,
  image TEXT NOT NULL DEFAULT '',
  revision INTEGER NOT NULL DEFAULT 0
);

CREATE TABLE IF NOT EXISTS fixture_accessory (
  fixture_id TEXT NOT NULL,
  slot INTEGER NOT NULL,
  accessory_id TEXT NOT NULL,
  PRIMARY KEY (fixture_id, slot)
);

CREATE INDEX IF NOT EXISTS idx_accessory_project ON accessory(project_id);

CREATE INDEX IF NOT EXISTS idx_fixture_accessory_fixture ON fixture_accessory(fixture_id);
