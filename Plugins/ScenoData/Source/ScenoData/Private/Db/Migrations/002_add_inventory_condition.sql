-- Migration 002 : etat du materiel d'inventaire + index de listing par projet.
-- Ajout de colonne uniquement : les lignes existantes sont conservees avec la valeur par defaut.

ALTER TABLE inventory_item ADD COLUMN condition TEXT NOT NULL DEFAULT 'good';

CREATE INDEX idx_inventory_project ON inventory_item(project_id);
