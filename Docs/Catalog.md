# Catalogue de types et import GDTF — E10

Étape **E10** du plan [`App.md`](../App.md).

Un `.gdtf` importé devient une ligne `fixture_type` du projet : fabricant, modèle, footprint,
modes, fichier brut. Le ré-import met à jour, il ne duplique pas.

---

## 1. `FScenoTypeLibrary`

`ScenoCAD/Public/GDTF/ScenoTypeLibrary.h` — au-dessus du parseur `FGdtfParser` existant.

| Opération | Comportement |
|---|---|
| `ImportFile(path)` | parse (`description.xml` ou `.gdtf` ZIP), mappe vers la ligne de base, écrit, rend un rapport d'une entrée |
| `ImportDirectory(path, récursif)` | importe tous les `*.gdtf`, additionne les compteurs, **continue après un échec** |
| `List`, `Find`, `FindByManufacturerModel`, `Remove`, `Count` | lecture et suppression |

### Identité et dédoublonnage

L'identifiant est **dérivé de l'identité métier** : `MakeTypeId("Sceno Test", "MH-1")` →
`sceno-test.mh-1`. À l'import :

1. un type existe déjà à cet identifiant → **mise à jour** ;
2. sinon un type porte déjà ce couple fabricant + modèle → **mise à jour de cette ligne**,
   identifiant existant conservé ;
3. sinon → **création**.

### Ce qui est conservé

- `Footprint` = celui du **mode par défaut** (le premier du fichier), pas le maximum : un
  GDTF multi-mode ne doit pas gonfler la place occupée en DMX.
- `ModesJson` = `[{"name":"Basic","footprint":16},{"name":"Extended","footprint":24}]`,
  guillemets des noms neutralisés.
- `GdtfBlob` = le fichier tel quel, **borné à 4 Mio** ; au-delà, le blob est omis avec un
  avertissement mais le type est quand même importé.
- Un fabricant vide devient `Inconnu` (une ligne sans fabricant n'est pas exploitable dans
  une bibliothèque).

## 2. Données de test

`Plugins/ScenoCAD/TestData/GDTF/` — cinq fichiers écrits pour ces tests (aucun GDTF tiers,
donc aucune question de licence) :

| Fichier | Contenu |
|---|---|
| `ScenoTest_MH1.gdtf` | « Sceno Test / MH-1 », 2 modes (16 et 24 canaux) |
| `ScenoTest_Wash1.gdtf` | « Sceno Test / Wash-1 », 1 mode (14 canaux) |
| `ScenoTest_Multi.gdtf` | « Sceno Test / Multi-3 », 3 modes (3, 8, 15 canaux) |
| `Broken.gdtf` | ZIP **sans** `description.xml` |
| `Garbage.gdtf` | octets quelconques, pas un ZIP |

## 3. Correction de la dérivation d'étiquette (E09)

Le préfixe d'étiquette était pris sur l'identifiant brut tronqué à 4 caractères : tous les
types `type.*` donnaient `TYPE-01`. `FScenoFixtureActorState::PrefixFromTypeId` sépare
maintenant sur les séparateurs **et** sur les majuscules internes, jette les segments
génériques (`type`, `fixture`, `gdtf`, `sceno`, `default`) et les segments numériques, puis :

| Identifiant | Préfixe |
|---|---|
| `type.moving_head` | `MH` |
| `type.movinghead` | `MO` |
| `type.movingHead` | `MH` |
| `fixture.wash` | `WA` |
| `type.spot.2` | `SP` |
| `type` | `FX` |

Plusieurs mots → initiales (3 au plus). Un seul mot → ses deux premières lettres : sans
catalogue, `movinghead` ne peut pas donner `MH`, et inventer une correspondance serait pire
que la règle explicite. E10 fournira le nom court réel du type.

## 4. Vérifications mesurées (2 décembre 2026)

| Test | Ce qu'il prouve |
|---|---|
| `Sceno.Catalog.Import` | un GDTF réel → 1 création, 0 échec, 1 ligne ; fabricant, modèle, footprint 16, les deux modes sérialisés (dont 24), blob non vide, identifiant `sceno-test.mh-1` |
| `Sceno.Catalog.Dedupe` | second import = mise à jour, 0 création, toujours **1 ligne** ; une ligne écrite avec un identifiant différent mais même fabricant+modèle est reprise, son identifiant conservé |
| `Sceno.Catalog.Failures` | archive sans `description.xml`, fichier binaire et fichier absent → 1 échec chacun, message non vide, **aucune ligne écrite** ; le dossier complet donne 3 créations et 2 échecs |
| `Sceno.Catalog.Listing` | tri par nom, footprints 3 et 14 corrects, recherche fabricant+modèle, suppression, règles de `MakeTypeId` |
| `Sceno.Scene.ActorState` | préfixes `MH`/`MO`/`WA`/`SP`/`FX`, deux types différents → étiquettes différentes |

| Contrôle | Résultat |
|---|---|
| Build éditeur | **exit 0** |
| Build Game | voir le message de l'étape |
| Suite `Sceno` | **130 tests** (126 avant E10) |

## 5. Changement structurel à connaître

`FScenoFixtureType` désignait **deux structs différents** : l'USTRUCT GDTF de `ScenoCAD` et
la ligne de base de `ScenoData`. Un module ne pouvait pas inclure les deux en-têtes. La ligne
de base est renommée `FScenoFixtureTypeRow` (ScenoData, ScenoLayout, ScenoUI, docs) ; le type
GDTF garde son nom.

## 6. Limites connues

- **Pas de panneau « Bibliothèque de types »** ni de glisser-déposer : la fenêtre principale
  n'a jamais pu être affichée ici. L'import est piloté par le modèle (`FScenoTypeLibrary`).
- **Aucune commande console** d'import n'a été ajoutée : elle demande un module qui voie à la
  fois la base ouverte et le catalogue, donc la même couture que les autres commandes — à
  faire avec le panneau.
- **Résolution du mesh absente** : `FScenoFixtureType` (GDTF) porte `ModelMeshPath`, mais
  rien ne le remplit (le parseur lit `Name`/`Manufacturer`/modes/axes/roues, pas la
  géométrie) et rien ne le résout en asset. `BodyMesh` reste vide.
- **Footprint par défaut, pas par mode** : la ligne de base n'a qu'un footprint ; choisir un
  mode dans l'inspecteur demandera la table de patch (E11).
- **Duplication GDTF partielle** : deux fichiers de fabricants différents portant le même
  modèle produisent deux types (correct), mais renommer un modèle dans un fichier crée un
  **nouveau** type : l'ancien reste. Pas de fusion.
- Le parseur lit `Geometry` comme footprint avant de prendre le nombre de canaux : c'est son
  comportement existant, non modifié ici.
