-- Migration 011 : fiche technique des types de fixtures (T3).
-- Dimensions en cm, masse en kg, puissance en watts. 0 ou vide = non renseigne.

ALTER TABLE fixture_type ADD COLUMN category TEXT NOT NULL DEFAULT '';

ALTER TABLE fixture_type ADD COLUMN width_cm REAL NOT NULL DEFAULT 0.0;

ALTER TABLE fixture_type ADD COLUMN height_cm REAL NOT NULL DEFAULT 0.0;

ALTER TABLE fixture_type ADD COLUMN depth_cm REAL NOT NULL DEFAULT 0.0;

ALTER TABLE fixture_type ADD COLUMN weight_kg REAL NOT NULL DEFAULT 0.0;

ALTER TABLE fixture_type ADD COLUMN connectors TEXT NOT NULL DEFAULT '';