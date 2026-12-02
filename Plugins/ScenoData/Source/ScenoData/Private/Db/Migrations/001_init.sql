-- Migration 001 : schema v1 de la base unifiee ScenoSuite.
-- Une instruction par point-virgule (le lanceur decoupe sur ';' hors chaine).

CREATE TABLE project (
  id TEXT PRIMARY KEY,
  name TEXT NOT NULL,
  created_at INTEGER,
  updated_at INTEGER,
  schema_version INTEGER
);

CREATE TABLE layer (
  id TEXT PRIMARY KEY,
  project_id TEXT REFERENCES project(id),
  name TEXT,
  visible INTEGER DEFAULT 1,
  sort_order INTEGER
);

CREATE TABLE fixture_type (
  id TEXT PRIMARY KEY,
  name TEXT,
  manufacturer TEXT,
  gdtf_blob BLOB,
  footprint INTEGER,
  modes_json TEXT
);

CREATE TABLE fixture (
  id TEXT PRIMARY KEY,
  project_id TEXT,
  layer_id TEXT,
  type_id TEXT REFERENCES fixture_type(id),
  dmx_mode TEXT,
  universe INTEGER,
  address INTEGER,
  pos_x REAL,
  pos_y REAL,
  pos_z REAL,
  rot_pitch REAL,
  rot_yaw REAL,
  rot_roll REAL,
  meta_json TEXT
);

CREATE TABLE cable (
  id TEXT PRIMARY KEY,
  project_id TEXT,
  from_fixture TEXT,
  to_fixture TEXT,
  connector TEXT,
  length_m REAL,
  notes TEXT
);

CREATE TABLE inventory_item (
  id TEXT PRIMARY KEY,
  project_id TEXT,
  type_id TEXT,
  quantity INTEGER,
  owner TEXT,
  daily_rate REAL
);

CREATE INDEX idx_fixture_patch ON fixture(project_id, universe, address);

CREATE INDEX idx_fixture_layer ON fixture(layer_id);

CREATE INDEX idx_cable_project ON cable(project_id);
