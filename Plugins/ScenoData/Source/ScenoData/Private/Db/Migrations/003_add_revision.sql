-- Migration 003 : revision optimiste sur les entites modifiables (etape 12).
-- Un ecrivain ne modifie une ligne que si sa revision correspond a celle qu'il a lue.

ALTER TABLE fixture ADD COLUMN revision INTEGER NOT NULL DEFAULT 0;

ALTER TABLE layer ADD COLUMN revision INTEGER NOT NULL DEFAULT 0;

ALTER TABLE cable ADD COLUMN revision INTEGER NOT NULL DEFAULT 0;

ALTER TABLE inventory_item ADD COLUMN revision INTEGER NOT NULL DEFAULT 0;
