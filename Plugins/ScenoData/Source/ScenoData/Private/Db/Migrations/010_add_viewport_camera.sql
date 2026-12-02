-- Migration 010 : camera du viewport applicatif (etape 17), une par projet.
-- Les distances sont en centimetres (espace du moteur) ; le viewport convertit a l'affichage.

CREATE TABLE IF NOT EXISTS viewport_camera (
  project_id TEXT PRIMARY KEY,
  target_x REAL NOT NULL DEFAULT 0.0,
  target_y REAL NOT NULL DEFAULT 0.0,
  target_z REAL NOT NULL DEFAULT 0.0,
  yaw REAL NOT NULL DEFAULT 0.0,
  pitch REAL NOT NULL DEFAULT 0.0,
  distance REAL NOT NULL DEFAULT 1200.0,
  ortho_width REAL NOT NULL DEFAULT 1200.0,
  b_ortho INTEGER NOT NULL DEFAULT 0,
  view_mode TEXT NOT NULL DEFAULT 'shaded',
  bloom INTEGER NOT NULL DEFAULT 1,
  exposure REAL NOT NULL DEFAULT 1.0,
  revision INTEGER NOT NULL DEFAULT 0
);
