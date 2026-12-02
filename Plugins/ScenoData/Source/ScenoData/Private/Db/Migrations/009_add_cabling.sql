-- Migration 009 : cablage et energie (etape 16) — circuits electriques et puissance par type.
-- La puissance d'une fixture n'est pas dans le GDTF de facon exploitable : elle est saisie
-- par type (0 = inconnue, signalee comme telle dans le calcul).

ALTER TABLE fixture ADD COLUMN circuit_id TEXT;

ALTER TABLE fixture_type ADD COLUMN power_watts REAL NOT NULL DEFAULT 0.0;

CREATE TABLE IF NOT EXISTS circuit (
  id TEXT PRIMARY KEY,
  project_id TEXT,
  name TEXT NOT NULL,
  phase TEXT NOT NULL DEFAULT 'L1',
  voltage REAL NOT NULL DEFAULT 230.0,
  breaker_amps REAL NOT NULL DEFAULT 16.0,
  cos_phi REAL NOT NULL DEFAULT 0.95,
  revision INTEGER NOT NULL DEFAULT 0
);

CREATE INDEX IF NOT EXISTS idx_circuit_project ON circuit(project_id);
