-- Migration 014 : checklists de conformite (P2 de Docs/FieldUsages.md).
-- Une revision par document (numerotee par projet), items dans l'ordre de saisie.
-- `sealed_at` / `sealed_by` figent la revision : une signature ne se reecrit pas, une
-- correction passe par une nouvelle revision.

CREATE TABLE IF NOT EXISTS checklist_run (
  id TEXT PRIMARY KEY,
  project_id TEXT NOT NULL,
  revision INTEGER NOT NULL DEFAULT 1,
  title TEXT NOT NULL DEFAULT '',
  author TEXT NOT NULL DEFAULT '',
  created_at INTEGER NOT NULL DEFAULT 0,
  sealed_at INTEGER NOT NULL DEFAULT 0,
  sealed_by TEXT NOT NULL DEFAULT '',
  note TEXT NOT NULL DEFAULT ''
);

CREATE UNIQUE INDEX IF NOT EXISTS ux_checklist_run_revision ON checklist_run(project_id, revision);
CREATE INDEX IF NOT EXISTS idx_checklist_run_project ON checklist_run(project_id, revision);

-- `rule_id` vide = item saisi a la main ; sinon l'item suit la regle de validation du meme id.
-- `state` : 0 a faire, 1 conforme, 2 non conforme, 3 sans objet.
CREATE TABLE IF NOT EXISTS checklist_item (
  id TEXT PRIMARY KEY,
  run_id TEXT NOT NULL REFERENCES checklist_run(id),
  position INTEGER NOT NULL DEFAULT 0,
  section TEXT NOT NULL DEFAULT '',
  label TEXT NOT NULL DEFAULT '',
  rule_id TEXT NOT NULL DEFAULT '',
  blocking INTEGER NOT NULL DEFAULT 1,
  state INTEGER NOT NULL DEFAULT 0,
  note TEXT NOT NULL DEFAULT '',
  author TEXT NOT NULL DEFAULT '',
  updated_at INTEGER NOT NULL DEFAULT 0
);

CREATE INDEX IF NOT EXISTS idx_checklist_item_run ON checklist_item(run_id, position);
