# Étape 11 — Architecture de la base de données unifiée

**Phase 4 — Moteur CAD 2D/3D & Données** · UE 5.5 · Windows · Plugin `ScenoData`

## 1. Livrables

| Fichier | Rôle |
|---|---|
| `Plugins/ScenoData/ScenoData.uplugin` | Plugin runtime, dépend de `SQLiteCore` et `ScenoCore` |
| `Source/ScenoData/Public/Db/ScenoDatabase.h` + `.cpp` | Connexion, pragmas, migrations, intégrité, instantané |
| `Source/ScenoData/Public/Db/ScenoTransaction.h` + `.cpp` | Transaction RAII (`BEGIN IMMEDIATE` / `COMMIT` / `ROLLBACK`) |
| `Source/ScenoData/Public/Repo/ScenoDataTypes.h` | Enregistrements (projet, calque, type, fixture, câble, inventaire) |
| `Source/ScenoData/Public/Repo/ScenoProjectRepo.h` | CRUD projet (+ suppression en cascade de ses enfants) |
| `Source/ScenoData/Public/Repo/ScenoLayerRepo.h` | CRUD calques |
| `Source/ScenoData/Public/Repo/ScenoFixtureRepo.h` | CRUD fixtures, types, import en lot, patch |
| `Source/ScenoData/Public/Repo/ScenoCableRepo.h` | CRUD câblage |
| `Source/ScenoData/Public/Repo/ScenoInventoryRepo.h` | CRUD inventaire |
| `Source/ScenoData/Public/ScenoProjectFile.h` + `.cpp` | Archive `.sceno` (base + assets) |
| `Source/ScenoData/Private/Db/Migrations/001_init.sql` | Schéma v1 |
| `Source/ScenoData/Private/Db/Migrations/002_add_inventory_condition.sql` | Migration v2 |
| `Source/ScenoData/Private/Db/Migrations/003_add_revision.sql` | Migration v3 (ajoutée par l'étape 12) |
| `Source/ScenoData/Private/ScenoZip.cpp` | Écriture/lecture ZIP « store » (l'archive `.sceno`) |
| `Source/ScenoData/Private/ScenoDataProbe.cpp` | `Sceno.DataBench`, `Sceno.DataImport`, `Sceno.DataBackup`, `Sceno.DataMigrate`, `Sceno.DataCorrupt`, `Sceno.DataStatus` |
| `Source/ScenoData/Private/Tests/ScenoDataTests.cpp` | 7 tests automation |

## 2. Schéma relationnel (v1)

Six tables : `project`, `layer`, `fixture_type`, `fixture`, `cable`, `inventory_item`, plus les index
`idx_fixture_patch (project_id, universe, address)`, `idx_fixture_layer (layer_id)` et
`idx_cable_project (project_id)`. Les positions et rotations sont stockées en centimètres et degrés
(repère Unreal) ; les champs extensibles passent par `meta_json` / `modes_json`, jamais par le cœur.

La migration **v2** ajoute `inventory_item.condition` (`NOT NULL DEFAULT 'good'`) et
`idx_inventory_project` : une colonne et un index, sans perte de données.

La migration **v3** (étape 12) ajoute `revision INTEGER NOT NULL DEFAULT 0` à `fixture`, `layer`,
`cable` et `inventory_item` : quatre `ALTER TABLE`, sans perte de données.

## 3. Migrations

- Table `schema_migrations(version, applied_at)` créée avant la première migration.
- Fichiers numérotés lus à l'exécution depuis `Source/ScenoData/Private/Db/Migrations`
  (chemin résolu via `IPluginManager`), découpés en instructions et appliqués **un par un dans une
  transaction** : une migration est tout ou rien.
- Sauvegarde automatique `project.db.bak-v<ancienne version>` avant la première migration.
- Une base de version **supérieure** au logiciel est refusée à l'ouverture avec un message explicite.
- `OpenAtVersion(path, N)` permet de créer une base ancienne (tests et banc de migration) ; le
  chemin de production utilise `Open`, qui migre jusqu'à la version logiciel (3 depuis l'étape 12).

## 4. Couche d'accès

- `FScenoDatabase` : ouverture, pragmas, migrations, `integrity_check`, `VACUUM INTO`.
- `FScenoTransaction` : `BEGIN IMMEDIATE` à la construction, rollback automatique en destruction,
  `Commit()` explicite. Aucune donnée partielle possible.
- Repositories : seuls `Private/Repo` et `Private/Db` contiennent du SQL. L'UI et les vues ne
  manipulent que des structures (`FScenoProject`, `FScenoFixture`...).
- Import : `FScenoFixtureRepo::InsertBatch` réutilise **une requête préparée** dans **une seule
  transaction** ; au premier échec (identifiant en double), tout le lot est annulé.

## 5. Archive `.sceno`

Archive ZIP sans compression (le moteur n'expose pas d'écrivain ZIP utilisable à la fois en jeu et
en édition) contenant `project.db` et `assets/<fichier>`. La base est copiée de façon cohérente par
`VACUUM INTO` (voir §9 : le fichier est ouvert en exclusif, il ne peut pas être lu pendant qu'il est
ouvert). À la restauration : extraction, ouverture, `PRAGMA integrity_check` ; en cas d'échec, la
base extraite est supprimée et l'échange est refusé.

Vérification du format : `backup.sceno` renommé en `.zip` puis extrait par `Expand-Archive` de
Windows → `project.db` (376 832 o) et `assets/sample.gdtf` (4 096 o), sans erreur.

## 6. Résultats mesurés

Banc : `UnrealEditor-Cmd.exe ScenoSuite.uproject /Game/Maps/L_ScenoLaserTest -game -RenderOffscreen
-ResX=640 -ResY=360 -ExecCmds="…"`, base dans `Saved/ScenoData/`.

### 6.1 10 000 fixtures (`Sceno.DataBench 10000`)

| Fixtures | Insérées | Ouverture (schéma + 2 migrations, mesuré à l'étape 11) | Insertion (1 transaction) | Débit | Fichier |
|---|---|---|---|---|---|
| 10 000 | **10 000** | 14,2 ms | **88,3 ms** | **113 200 fixtures/s** | 3 280 896 o |

| Écriture + relecture | Moyenne | p99 | Max |
|---|---|---|---|
| Même connexion (200 itérations) | **3,135 ms** | 14,144 ms | 23,979 ms |

Log : `Saved/Logs/ScenoDataBench.log`. Les 3,1 ms sont dominées par la synchronisation disque de
chaque `COMMIT` (journal `TRUNCATE` + `synchronous=FULL`, cf. §9) : la base est en autocommit par
opération, un lot transactionnel serait bien plus rapide.

### 6.2 Import de 50 fixtures (`Sceno.DataImport 50`)

| Fixtures | Insérées | Durée | Transactions | Cible |
|---|---|---|---|---|
| 50 | **50** | **2,97 ms** | 1 | < 100 ms : **atteinte** |

### 6.3 Sauvegarde / restauration (`Sceno.DataBackup`)

| Contenu | Sauvegarde | Archive | Entrées | Restauration | Intégrité | Relu |
|---|---|---|---|---|---|---|
| 1 000 fixtures + 1 câble + 1 inventaire + 1 asset | **6,2 ms** | 381 158 o | `project.db`, `assets/sample.gdtf` | **4,6 ms** | **ok** | 1 000 / 1 / 1 / 1 |

### 6.4 Migration v1 → v3 (`Sceno.DataMigrate`)

Mesure refaite après l'étape 12 (la migration 003 s'ajoute aux deux précédentes).

| Avant | Après | Durée | Fixtures conservées | Nouvelles colonnes | Version 99 |
|---|---|---|---|---|---|
| v1 | **v3** | **13,98 ms** | 25 / 25 | `condition`, `revision` (0 → 1, écriture optimiste ok) | **refusée** : « base en version 99, logiciel en version 3 : mettre le logiciel à jour avant d'ouvrir ce projet » |

Sauvegarde automatique écrite avant migration : `Saved/ScenoData/migration.db.bak-v1`.

### 6.5 Corruption simulée (`Sceno.DataCorrupt`)

| Cible | Corruption | Résultat | Détection | Message |
|---|---|---|---|---|
| Base (en-tête b-tree de la page 1) | 64 octets à `0xFF` | **ouverture refusée** | **1,9 ms** | « verification d'integrite echouee (…corrupt.db) : database disk image is malformed » |
| Archive `.sceno` | 1 octet inversé dans `project.db` | **restauration refusée** | — | « archive corrompue : CRC de 'project.db' invalide » |

## 7. Tests automation

`Automation RunTests Sceno` : **49/49 `Result={Success}`, 0 échec**
(`Saved/Logs/ScenoTestsStep11.log`), dont les 7 tests de cette étape (55/55 après l'ajout des 6
tests de l'étape 12, cf. `Tests/Perf/Step12.md`) :

| Test | Vérifie |
|---|---|
| `Sceno.Data.Schema.Versioning` | version = version logiciel, journal effectif (WAL ou repli TRUNCATE), `foreign_keys=1`, migration rejouable, `integrity_check` |
| `Sceno.Data.Repo.Crud` | projet/calque/type/fixture/câble/inventaire, blob GDTF, position-rotation, `meta_json`, patch, cascade de suppression |
| `Sceno.Data.Transaction.Rollback` | rollback sans écriture, commit persistant, lot en double refusé = 0 fixture |
| `Sceno.Data.Migrate.PreservesData` | base v1 avec 25 fixtures → version logiciel, données conservées, colonne `condition` disponible |
| `Sceno.Data.Batch.Import50` | 50 fixtures en une transaction < 100 ms, écriture + relecture < 50 ms |
| `Sceno.Data.ProjectFile.RoundTrip` | `.sceno` avec 100 fixtures + câble + asset : deux entrées, restauration, intégrité, asset présent |
| `Sceno.Data.Corrupt.Rejected` | base corrompue refusée à l'ouverture, archive altérée refusée |

## 8. Definition of Done

| Point | État |
|---|---|
| Schéma relationnel complet et versionné (migrations) | **fait** : 6 tables, 3 index, `schema_migrations`, v1 → v3 en 13,98 ms (mesure refaite à l'étape 12), version supérieure refusée |
| Couche d'accès sans SQL dans l'UI | **fait** : SQL confiné dans `Private/Repo` et `Private/Db`, API par structures |
| Transactions atomiques et rollback | **fait** : RAII + `BEGIN IMMEDIATE`, rollback testé, lot d'import tout ou rien |
| Mise à jour < 50 ms entre écriture et lecture | **atteinte** sur une connexion : 3,135 ms de moyenne, 23,979 ms au pire sur 10 000 fixtures. **Non mesurable entre deux connexions** : le SQLiteCore du moteur refuse la seconde ouverture (§9) |
| Sauvegarde/restauration d'un projet | **fait** : `.sceno` 381 158 o, 6,2 ms / 4,6 ms, intégrité vérifiée, archive standard (extractible par Windows) |

## 9. Non fait / bloqué

| Point | Cause réelle |
|---|---|
| **Mode WAL** | `SQLiteCore` est précompilé avec `bCompileCustomSQLitePlatform=True` (couche HAL maison, sans mémoire partagée) : `PRAGMA journal_mode=WAL` répond `delete`. Activer WAL exige `bCompileCustomSQLitePlatform=False`, mais UBT refuse côté projet : « ScenoSuiteEditor modifies the values of properties: [ bCompileCustomSQLitePlatform: False != True ]. This is not allowed, as ScenoSuiteEditor has build products in common with UnrealEditor. » Il faudrait un build environment unique (recompilation des modules moteur) ou une version de SQLite amalgamée dans le plugin. Repli implémenté et mesuré : `journal_mode=TRUNCATE` + `synchronous=FULL` |
| Deuxième connexion (lectures concurrentes) | Le VFS du SQLiteCore ouvre le fichier en exclusif : une seconde `FSQLiteDatabase` sur le même fichier échoue (`0` lecture croisée sur 200 tentatives). La mesure « écriture → lecture entre deux connexions » n'est donc pas exerçable ici |
| Copie du fichier de base pendant l'ouverture | Même cause : `FFileHelper::LoadFileToArray` échoue sur un fichier ouvert. Contourné par `VACUUM INTO` (instantané cohérent, base ouverte) |
| Autosave toutes les 5 min | La primitive existe (`CreateSnapshot` + `FScenoProjectFile::Save`) mais aucun timer ne la déclenche : pas de sauvegarde périodique automatique |
| Cache mémoire des fixtures actives | non fait : le bus de l'étape 12 fournit l'invalidation, le cache lui-même n'est pas écrit |
| Écriture concurrente multi-processus | non testée : un seul `FScenoDatabase` par fichier, conformément au risque « un seul writer » |
| Chargement GDTF dans `fixture_type.gdtf_blob` | la colonne et le type sont en place et un blob de 64 octets fait l'aller-retour ; aucun parseur GDTF (étape suivante) |

## 10. Commandes

```
Sceno.DataBench <fixtures>      (défaut 10 000 : insertion, écriture/lecture, secondes connexions)
Sceno.DataImport <fixtures>     (défaut 50 : import en une transaction)
Sceno.DataBackup                (sauvegarde .sceno puis restauration vérifiée)
Sceno.DataMigrate               (base v1 → v3, données conservées, refus d'une version 99)
Sceno.DataCorrupt               (corruption de base et d'archive, refus attendu)
Sceno.DataStatus                (version, journal, projets, fixtures, taille)
```
