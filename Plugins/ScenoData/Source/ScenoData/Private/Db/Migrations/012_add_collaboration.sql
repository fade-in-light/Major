-- Migration 012 : collaboration multi-utilisateur (T11).
-- Trois mecanismes partagent la base du projet : la presence (qui a la scene ouverte),
-- les verrous consultatifs par entite et le journal des modifications avec detection de conflit.

CREATE TABLE IF NOT EXISTS collab_peer (
  id TEXT PRIMARY KEY,
  project_id TEXT NOT NULL,
  display_name TEXT NOT NULL DEFAULT '',
  session_id TEXT NOT NULL DEFAULT '',
  color TEXT NOT NULL DEFAULT '#4FA3E3',
  joined_at INTEGER NOT NULL DEFAULT 0,
  last_seen INTEGER NOT NULL DEFAULT 0
);

CREATE INDEX IF NOT EXISTS idx_collab_peer_project ON collab_peer(project_id, last_seen);

-- Verrou consultatif : une ligne par entite, le detenteur est le pair nomme.
-- `expires_at` borne la duree de vie pour qu'un poste ferme sans quitter ne bloque rien.
CREATE TABLE IF NOT EXISTS collab_lock (
  entity_kind TEXT NOT NULL,
  entity_id TEXT NOT NULL,
  project_id TEXT NOT NULL,
  owner_id TEXT NOT NULL,
  acquired_at INTEGER NOT NULL DEFAULT 0,
  expires_at INTEGER NOT NULL DEFAULT 0,
  PRIMARY KEY (entity_kind, entity_id)
);

CREATE INDEX IF NOT EXISTS idx_collab_lock_project ON collab_lock(project_id);

-- Journal des modifications : `base_revision` est la revision sur laquelle le pair a travaille,
-- `revision` celle attendue apres application. `state` : 0 conflit, 1 en attente, 2 applique.
CREATE TABLE IF NOT EXISTS collab_change (
  seq INTEGER PRIMARY KEY AUTOINCREMENT,
  project_id TEXT NOT NULL,
  peer_id TEXT NOT NULL,
  entity_kind TEXT NOT NULL,
  entity_id TEXT NOT NULL,
  op TEXT NOT NULL,
  base_revision INTEGER NOT NULL DEFAULT 0,
  revision INTEGER NOT NULL DEFAULT 0,
  state INTEGER NOT NULL DEFAULT 1,
  payload TEXT NOT NULL DEFAULT '',
  created_at INTEGER NOT NULL DEFAULT 0
);

CREATE INDEX IF NOT EXISTS idx_collab_change_project ON collab_change(project_id, seq);

-- Un conflit est une modification refusee : l'entite a avance depuis la revision de base.
-- `resolution` vide = non traite.
CREATE TABLE IF NOT EXISTS collab_conflict (
  seq INTEGER PRIMARY KEY AUTOINCREMENT,
  project_id TEXT NOT NULL,
  peer_id TEXT NOT NULL,
  entity_kind TEXT NOT NULL,
  entity_id TEXT NOT NULL,
  base_revision INTEGER NOT NULL DEFAULT 0,
  current_revision INTEGER NOT NULL DEFAULT 0,
  created_at INTEGER NOT NULL DEFAULT 0,
  resolution TEXT NOT NULL DEFAULT ''
);

CREATE INDEX IF NOT EXISTS idx_collab_conflict_project ON collab_conflict(project_id, seq);
