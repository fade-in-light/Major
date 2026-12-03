# Fiches techniques des fixtures — T3

Étape **T3** de [`App2.md`](../App2.md). La fiche d'un type de fixture porte les données
nécessaires à la préparation réelle d'un spectacle, sans dépendre du fichier GDTF.

---

## 1. Schéma (migration 011)

La table `fixture_type` existante reçoit des colonnes à valeurs sûres. `power_watts` existe
depuis la migration 009 ; la migration 011 ajoute le reste :

| Colonne | Type | Valeur par défaut | Rôle |
|---|---|---|---|
| `category` | TEXT | `''` | famille (`Moving head`, `PAR`, `Strobe`...) |
| `width_cm` | REAL | `0` | largeur hors tout, en cm |
| `height_cm` | REAL | `0` | hauteur hors tout, en cm |
| `depth_cm` | REAL | `0` | profondeur hors tout, en cm |
| `weight_kg` | REAL | `0` | masse, en kg |
| `power_watts` | REAL | `0` | puissance maximale, en watts (migration 009) |
| `connectors` | TEXT | `''` | alimentation et signal, texte libre |
| `footprint` | INTEGER | `0` | canaux DMX du mode par défaut (existant) |

`0` et `''` signifient **non renseigné** : l'interface l'affiche `?` ou « non renseigné » au
lieu d'inventer une valeur. Le footprint reste la source des canaux DMX, y compris pour le
patch et le calcul de charge.

## 2. Compatibilité

- Une base antérieure à la migration 011 est migrée à l'ouverture ; les lignes existantes
  reçoivent les valeurs par défaut.
- Le ré-import d'un GDTF rafraîchit l'identité, le footprint, les modes et le blob, mais
  **conserve** catégorie, dimensions, masse, puissance et connecteurs saisis à la main.
- `FScenoFixtureRepo::UpsertType` écrit la fiche complète ; `GetType`, `ListTypes` et
  `FindTypeByManufacturerModel` la relisent.

## 3. Interface

| Emplacement | Contenu |
|---|---|
| Menu de placement (`M`) | fiche du type sélectionné : catégorie, dimensions, poids, puissance, canaux, connecteurs |
| Inspecteur du viewport | fiche de la fixture sélectionnée + univers, adresse et mode DMX |
| Onglet « Fiches techniques » | liste des types et champs modifiables, enregistrés à la validation |

## 4. Vérifications

| Test | Ce qu'il prouve |
|---|---|
| `Sceno.Data.Repo.Crud` | aller-retour complet des nouvelles colonnes |
| `Sceno.Data.Migrate.PreservesData` | une ligne de type v1 traverse la migration 011 avec des valeurs sûres, puis reste modifiable |
| `Sceno.Catalog.Dedupe` | le ré-import d'un GDTF ne perd pas la fiche saisie |
| `Sceno.Viewport.Metadata` | le viewport charge la fiche, la relit après modification et expose celle de la sélection |
