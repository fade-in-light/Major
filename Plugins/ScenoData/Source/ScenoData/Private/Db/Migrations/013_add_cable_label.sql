-- Migration 013 : etiquette terrain des cables (P1 de Docs/FieldUsages.md).
-- Le libelle est attribue une seule fois a la creation, puis jamais recalcule : une etiquette
-- deja collee sur un cable ne doit pas changer de valeur. Il est vide pour les cables crees
-- avant cette migration ; l'unicite ne porte donc que sur les libelles renseignes.

ALTER TABLE cable ADD COLUMN label TEXT NOT NULL DEFAULT '';

CREATE UNIQUE INDEX IF NOT EXISTS ux_cable_label ON cable(project_id, label) WHERE label <> '';
