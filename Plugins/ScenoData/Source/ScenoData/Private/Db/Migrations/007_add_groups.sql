-- Migration 007 : groupes de fixtures (etape 12).
-- Un groupe est une selection nommee, orthogonale au calque : une fixture peut etre dans
-- plusieurs groupes et dans un seul calque.

CREATE TABLE IF NOT EXISTS fixture_group (
  id TEXT PRIMARY KEY,
  project_id TEXT,
  name TEXT NOT NULL,
  sort_order INTEGER NOT NULL DEFAULT 0,
  revision INTEGER NOT NULL DEFAULT 0
);

CREATE TABLE IF NOT EXISTS fixture_group_member (
  group_id TEXT NOT NULL,
  fixture_id TEXT NOT NULL,
  PRIMARY KEY (group_id, fixture_id)
);

CREATE INDEX IF NOT EXISTS idx_group_project ON fixture_group(project_id);

CREATE INDEX IF NOT EXISTS idx_group_member_fixture ON fixture_group_member(fixture_id);
