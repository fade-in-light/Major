-- Migration 006 : calques colorises et verrouillables (etape 12).
-- `color` est stockee en texte (#RRGGBB) : lisible dans un export et modifiable a la main.

ALTER TABLE layer ADD COLUMN color TEXT DEFAULT '#808080';

ALTER TABLE layer ADD COLUMN locked INTEGER NOT NULL DEFAULT 0;
