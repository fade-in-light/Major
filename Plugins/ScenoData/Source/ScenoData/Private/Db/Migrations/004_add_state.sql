-- Migration 004 : etat structure persistant (profils photometriques, grilles, rigging).
-- Le blob porte le fichier ou le CSV d'origine ; le JSON porte les champs structures.

CREATE TABLE IF NOT EXISTS sceno_state (
  id TEXT PRIMARY KEY,
  project_id TEXT NOT NULL,
  kind TEXT NOT NULL,
  meta_json TEXT NOT NULL,
  payload BLOB NOT NULL,
  updated_at INTEGER NOT NULL
);

CREATE INDEX IF NOT EXISTS idx_sceno_state_kind ON sceno_state(project_id, kind, updated_at DESC);
