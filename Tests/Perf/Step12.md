# Étape 12 — Synchronisation bidirectionnelle (3D ↔ patch ↔ listings)

**Phase 4 — Moteur CAD 2D/3D & Données** · UE 5.5 · Windows · Plugin `ScenoData`

## 1. Livrables

| Fichier | Rôle |
|---|---|
| `Source/ScenoData/Public/Binding/ScenoChangeSet.h` | `FScenoFieldChange`, `FScenoEntityEdit`, `FScenoChangeSet`, `EScenoEntityKind`, `EScenoChangeOrigin` |
| `Source/ScenoData/Public/Binding/ScenoChangeBus.h` + `Private/Binding/ScenoChangeBus.cpp` | Bus typé (`FScenoChangeBus`) + sous-système `UScenoChangeBus` |
| `Source/ScenoData/Public/Binding/ScenoCommand.h` + `.cpp` | `FScenoFixtureCommands` : `SetAddress`, `Move`, `Import` |
| `Source/ScenoData/Public/Binding/ScenoUndoStack.h` + `.cpp` | `FScenoUndoStack` (undo/redo unifié) |
| `Source/ScenoData/Public/Binding/ScenoRenderThrottle.h` + `Private/Binding/ScenoRenderThrottle.cpp` | Debounce de rendu : un rafraîchissement par frame, change sets fusionnés par entité |
| `Source/ScenoData/Private/Repo/ScenoChangeApplier.h` + `.cpp` | Application d'un change set (liste blanche de colonnes) |
| `Source/ScenoData/Private/Db/Migrations/003_add_revision.sql` | `revision INTEGER NOT NULL DEFAULT 0` sur `fixture`, `layer`, `cable`, `inventory_item` |
| `Source/ScenoData/Private/Tests/ScenoBindingTests.cpp` | 8 tests d'automatisation |

Repositories étendus : `Revision` lu sur les quatre entités, `revision = revision + 1` dans chaque
`UPDATE`, `FScenoFixtureRepo::UpdateOptimistic` (`WHERE id = ? AND revision = ?`) et
`CountAtAddressInProject` (validation de doublon par projet).

## 2. Architecture

### 2.1 Change set

`FScenoChangeSet` = `TransactionId` + `EntityId` + `Kind` + `Origin` + `Changes` + `Entities` +
`Revision`. Un change set peut porter **plusieurs entités** (`Entities`) : c'est le cas de l'import
(50 fixtures → un seul change set). Les valeurs sont sérialisées en texte : une vue met à jour son
modèle sans requête SQL. `MakeInverse()` produit la version miroir (valeurs échangées) utilisée par
l'undo.

### 2.2 Bus

`FScenoChangeBus` (C++ pur, testable sans monde) + `UScenoChangeBus : UGameInstanceSubsystem`
(un bus par partie, accessible partout).

- Canaux : `All` puis `Fixture.<id>` (idem `Layer.<id>`, `Cable.<id>`...) : une vue ne rafraîchit
  que ce qu'elle affiche.
- Diffusion **par bloc** : un change set est livré entier, jamais champ par champ.
- **Anti-boucle** : un `TransactionId` déjà publié est ignoré (`GetEchoSuppressedCount()`), un
  change set sans `TransactionId` est refusé. Un abonné qui republie ce qu'il vient de recevoir ne
  crée donc aucune récursion — c'est testé explicitement.
- Mémoire des transactions bornée à 4 096 identifiants (FIFO).

### 2.3 Pipeline d'une modification

```
vue (3D / patch / listing / plan) → commande métier → validation → écriture optimiste (1 requête)
                                  → change set → bus → modèles des autres vues → rendu (debounce côté vue)
```

Aucune vue ne reçoit de setter : `FScenoFixtureCommands` est le seul chemin d'écriture.

Validation avant toute écriture : univers 1..32, adresse 1..512, adresse libre dans le projet
(`CountAtAddressInProject`, fixture courante exclue). Un refus ne publie rien et ne change aucune
`revision`.

Une écriture sans changement de valeur (même adresse, même position) renvoie `Applied` **sans**
écriture ni publication : pas de bruit sur le bus.

### 2.4 Verrou optimiste

`UPDATE ... SET ..., revision = revision + 1 WHERE id = ? AND revision = ?`. Zéro ligne affectée =
conflit : la commande relit la ligne pour distinguer `NotFound` de `Conflict`, ne publie rien et
renvoie le message. En mono-utilisateur un conflit reste un bug (une vue qui garde une révision
périmée) ; en multi-utilisateur, la place du merge champ par champ est la fonction `Apply`.

### 2.5 Undo / redo

`FScenoUndoStack` empile les change sets appliqués (une transaction utilisateur = une entrée,
limite 500, FIFO). Undo applique `OldValue` (et redo `NewValue`) dans **une transaction**, via
`ScenoChangeApplier` qui n'accepte qu'une liste blanche de colonnes par type d'entité
(`revision` est ignorée : la requête incrémente elle-même). Chaque undo/redo publie un **nouveau**
change set (`Origin = UndoRedo`, nouvel identifiant) : toutes les vues suivent, quelle que soit
celle qui a déclenché l'action.

### 2.6 Debounce de rendu

`FScenoRenderThrottle` (C++ pur) reçoit les change sets du bus (`Record`) et ne rafraîchit la vue
qu'une fois par frame (`Tick(FrameNumber)`). Les change sets reçus entre deux frames sont
**fusionnés par entité** : les champs d'une même entité sont regroupés (ancienne valeur du premier
change set, nouvelle valeur du dernier), donc une vue applique chaque entité une seule fois et
perd zéro modification intermédiaire.

- Un rafraîchissement maximum par frame : ce qui arrive après le rafraîchissement attend la frame
  suivante (deux `Tick` sur le même numéro de frame ne rafraîchissent qu'une fois).
- Un seul change set fusionné par type d'entité (une frame qui touche fixtures et calques produit
  deux lots, pas cent).
- Compteurs mesurables : `NumReceived`, `NumFlushes`, `NumPending`, `NumEntitiesRefreshed`.

## 3. Résultats mesurés

Banc : `UnrealEditor-Cmd.exe ScenoSuite.uproject /Game/Maps/L_ScenoLaserTest -game -RenderOffscreen
-ResX=640 -ResY=360`, tests locaux dans `Saved/ScenoData/Tests/`.

### 3.1 100 éditions croisées (3 vues, 10 fixtures) — `Sceno.Binding.CrossEdit.100`

| Éditions | Vues | Répartition | Durée totale | Par édition | Désynchronisations | Publications | Diffusions | Échos |
|---|---|---|---|---|---|---|---|---|
| **100** | 3 | alternance `Viewport3D` / `Patch` / `Listing`, déplacement / adresse | **291,80 ms** | **2,918 ms** | **0** | **100** (1/édition) | **300** (3/vue) | **0** |

Chaque édition = lecture de la fixture + validation + `UPDATE` optimiste + publication. Les 2,92 ms
par édition sont du même ordre que l'écriture + relecture mesurée à l'étape 11 (3,135 ms), dominée
par la synchronisation disque du `COMMIT` (`journal_mode=TRUNCATE`, `synchronous=FULL`) : le bus
lui-même ne coûte rien de mesurable à cette échelle.

Comparaison finale : pour chacune des 10 fixtures et chacune des 3 vues, `univers`, `adresse`,
`position (0,01 cm)` et `revision` sont comparés à la base → **0 écart sur 30 comparaisons**.

### 3.2 Undo / redo (`Sceno.Binding.Undo.Redo`)

| Opération | Quantité | Durée totale | Par opération | Résultat |
|---|---|---|---|---|
| Undo | 10 | **25,53 ms** | **2,553 ms** | état identique à l'initial (adresses + positions) |
| Redo | 10 | **26,98 ms** | **2,698 ms** | état final retrouvé (position 900/450/409 cm, adresse 209) |

30 publications au total (10 actions + 10 undo + 10 redo), toutes avec un `TransactionId` distinct (aucun écho supprimé).

### 3.3 Validation (aucune écriture en cas de refus)

| Cas | Résultat | Effet en base |
|---|---|---|
| Adresse déjà utilisée (univers 1, adresse 1) | **rejetée** | adresse et `revision` inchangées, **0 publication** |
| Univers 33 | **rejeté** | — |
| Adresse 0 | **rejetée** | — |
| Adresse 513 | **rejetée** | — |
| Adresse libre (univers 2, adresse 100) | **appliquée** | `revision` 0 → 1, 1 publication |
| Même adresse renvoyée | **appliquée sans écriture** | 0 publication supplémentaire |

### 3.4 Verrou optimiste (`Sceno.Binding.Conflict.Revision`)

| Écriture | Révision attendue | Résultat | Base |
|---|---|---|---|
| `SetAddress(1, 20)` | 0 (= courante) | **appliquée** | adresse 20, `revision` 1 |
| `SetAddress(1, 21)` | 0 (périmée) | **conflit** | adresse 20, `revision` 1, 1 seule publication |
| `Move(500, 250, 600)` | 1 (= courante) | **appliquée** | position écrite, `revision` 2 |

### 3.5 Import (un seul change set)

| Fixtures | Change sets publiés | Entités dans le change set | Fixtures en base |
|---|---|---|---|
| 50 | **1** | **50** | 50 |

Un import hors limites (univers 40) est **refusé** avant écriture : toujours 50 fixtures.

### 3.6 Debounce (`Sceno.Binding.Debounce.*`)

| Scénario | Change sets publiés | Frames | Rafraîchissements | Durée du regroupement |
|---|---|---|---|---|
| 100 publications sur 10 entités, une seule frame | 100 | 1 | **1** | **0,005 ms** |
| 100 éditions réelles (DB + bus), une seule frame | 100 | 1 | **1** | **0,020 ms** (vue rattrapée : 0 écart avec la base) |
| 1 publication puis deux `Tick` du même numéro de frame | 1 | 1 | **0** (reporté à la frame suivante) | — |
| Frame sans modification | 0 | 1 | **0** | — |

Les 100 éditions réelles (écritures disque comprises) coûtent **306,04 ms** ; le regroupement puis
le rafraîchissement unique de la vue coûtent **0,020 ms**, soit 0,007 % du coût des écritures. La
vue est appliquée une fois, sur un lot de 100 change sets fusionnés en 10 entités, et se retrouve
identique à la base (0 écart sur univers, adresse, position et révision).

### 3.7 Migration v1 → v3 (`Sceno.DataMigrate`)

| Avant | Après | Durée | Fixtures conservées | `condition` | `revision` | Version 99 |
|---|---|---|---|---|---|---|
| v1 | **v3** | **13,98 ms** | 25 / 25 | utilisable | 0 → 1, écriture optimiste **ok** | **refusée** : « base en version 99, logiciel en version 3 : mettre le logiciel à jour avant d'ouvrir ce projet » |

Log : `Saved/Logs/ScenoDataMigrate.log`.

## 4. Tests automation

`Automation RunTests Sceno` : **57/57 `Result={Success}`, 0 échec**
(`Saved/Logs/ScenoTestsStep12.log`), dont les 8 tests de cette étape :

| Test | Vérifie |
|---|---|
| `Sceno.Binding.ChangeSet.Echo` | canaux filtrés (`All` / `Fixture.<id>`), écho d'un même `TransactionId` ignoré, abonné qui republie sans récursion, change set sans identifiant refusé |
| `Sceno.Binding.Commands.Validation` | adresse en double, univers 33, adresse 0 et 513 rejetés sans écriture ; adresse libre appliquée ; même valeur = 0 publication |
| `Sceno.Binding.Conflict.Revision` | révision périmée → conflit sans écriture ; révision courante → appliquée, `revision` incrémentée |
| `Sceno.Binding.Undo.Redo` | 10 actions, 10 undo (état initial exact), 10 redo (état final exact), 30 publications |
| `Sceno.Binding.CrossEdit.100` | 100 éditions alternées 3D/patch/listing : 100 publications, 300 diffusions, 0 écho, **0 désynchronisation** |
| `Sceno.Binding.Import.SingleChangeSet` | import 50 = 1 change set de 50 entités ; import hors limites refusé |
| `Sceno.Binding.Debounce.SameFrame` | 100 change sets, une frame → 1 rafraîchissement, 10 entités fusionnées, ancienne valeur du premier / nouvelle du dernier, rien après le rafraîchissement de la même frame |
| `Sceno.Binding.Debounce.CrossEdit` | 100 éditions réelles (DB + bus), 1 rafraîchissement, 100 sets absorbés, 10 entités, vue identique à la base après un seul rafraîchissement |

Les 49 tests des étapes 10 et 11 restent verts.

## 5. Definition of Done

| Point | État |
|---|---|
| Debounce du rendu (1 rafraîchissement max par frame) | **fait** : `FScenoRenderThrottle`, fusion par entité, 100 publications → 1 rafraîchissement en 0,005 ms |
| Bus d'événements typé (`FScenoChangeSet`) avec origine et transaction | **fait** : `TransactionId`, `Origin` (6 valeurs), canaux `All` / par entité, échos mesurés à 0 |
| Binding 3D → DB → vues (et inverse) sans récursion | **fait** : commande → écriture → change set → modèles de vues ; test d'écho avec republication de l'abonné, 0 récursion |
| Undo/redo unifié multi-vues | **fait** : pile de change sets, application transactionnelle, republication : 10 undo → état initial exact, 10 redo → état final exact |
| Résolution de conflits (verrou optimiste par révision) | **fait** : `revision` en base (migration 003), `WHERE id = ? AND revision = ?`, conflit sans écriture |
| Test de 100 éditions croisées : état final identique partout | **fait** : 100 éditions, 3 vues, **0 désynchronisation** (30/30 comparaisons identiques) |

## 6. Non fait / limites

| Point | Cause réelle |
|---|---|
| « Instantané » à l'échelle de la frame (16,6 ms) | Une édition mesurée coûte **3,050 ms** (écriture disque `synchronous=FULL` incluse) : une édition par frame tient dans la frame, mais plusieurs dizaines simultanées ne tiennent pas. Aucune mesure multi-éditions par frame n'a été faite |
| Branchement du debounce dans une vraie vue 3D | le throttle est livré et mesuré (8 tests) mais aucune vue 3D n'existe encore dans le projet : l'appel à `Tick(Frame)` dans le `Tick` de l'acteur appartient à l'étape UI |
| Compression des gros change sets | non implémentée : limite de 500 transactions (FIFO) seulement, pas de compression |
| Undo d'un import | volontairement absent : un import est traité comme une opération non annulable (pas d'enregistrement dans la pile) ; l'undo d'une suppression en cascade appartient à l'étape d'édition |
| Merge multi-utilisateur champ par champ | hors périmètre (post-MVP) : le conflit est signalé, jamais fusionné |
| Vues 3D / patch réellement branchées | non fait : le bus et les commandes sont livrés et testés avec 3 modèles de vue en mémoire ; le rebranchement des vues existantes (viewport, patch UI, listing) appartient à l'étape UI |
| Cache mémoire des fixtures actives | non fait : le bus fournit l'invalidation, le cache n'est pas écrit |

## 7. Commandes

Aucune console dédiée : cette étape se vérifie par les tests automation.

```
Automation RunTests Sceno                          (57 tests, dont 8 de binding)
Sceno.DataMigrate                                  (base v1 → v3, revision et écriture optimiste vérifiées)
```

## 8. Revue de simplification (après la première livraison)

| Simplification | Effet |
|---|---|
| `FScenoChangeSet` n'a plus qu'une seule représentation des changements (`Entities`) : `EntityId` et `Changes` dupliquaient la première entité | 2 champs supprimés, branches mortes retirées du bus et de l'applier (plus de « si `Entities` est vide, reconstruire avec `EntityId` »), `IsValid()` centralise le refus d'un set vide |
| Diffusion du bus : boucle unique sur `Entities` + `DispatchTo` privé | 3 blocs de diffusion (All, entités, cas dégénéré) → 1 boucle ; le compteur de diffusions reste exact (300 sur 100 publications × 3 vues) |
| `Make()` sans identifiant d'entité (l'identifiant n'existe que dans `Entities`) | Appels des commandes et des tests simplifiés, plus de chaîne vide passée en paramètre |

Les chiffres mesurés après simplification ont été re-mesurés (et non recopiés) : 100 éditions
croisées 291,80 ms au lieu de 305,00 ms, undo 25,53 ms, redo 26,98 ms, 57/57 tests verts. Les
écarts sont dans le bruit de la mesure disque, pas dans un changement de comportement.
