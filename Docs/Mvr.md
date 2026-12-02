# Import MVR — E13

Étape **E13** du plan [`App.md`](../App.md). Suite de [`Scene.md`](Scene.md) (calques) et
[`Catalog.md`](Catalog.md) (types GDTF).

Une scène préparée dans grandMA3, Vectorworks ou Blender arrive en `.mvr` : une archive ZIP
contenant `GeneralSceneDescription.xml` et des modèles GDTF. E13 la lit, la range en calques
et la rend annulable en un geste.

---

## 1. Chemin

`FScenoMvrImporter` (`ScenoCAD/Public/MVR/ScenoMvrImporter.h`) :

| Étape | Détail |
|---|---|
| Lecture | `FMvrParser::ImportFromFile` (ZIP ou XML nu) → `FScenoMvrScene` |
| Type | `gdtfSpec` comparé à la bibliothèque : correspondance explicite, puis nom normalisé, puis identifiant normalisé |
| Type inconnu | création à la demande de `type.inconnu` (« Type inconnu (MVR) », 1 canal), spec listée |
| Calques | réutilisation par nom normalisé, sinon `FScenoSceneCommands::CreateLayer` |
| Fixtures | `FScenoFixtureCommands::Import` : une transaction, un change set agrégé |
| Undo | entrée composite : calques **et** fixtures reviennent ensemble |

Normalisation : casse, espaces, tirets et soulignés ignorés (`Sceno Test MH1.gdtf`,
`sceno-test-mh1` et `Sceno Test MH1` se rejoignent).

## 2. Unités et repère

Le parseur divise les millimètres du MVR par 1000 ; le modèle mémoire travaille en
centimètres, l'import multiplie donc par 100. Une `Location` de `1000, 2000, 3000` mm arrive à
`100, 200, 300` cm, soit `1, 2, 3` m une fois converti par `ScenoChangeApplier`.

**Repère : le fichier porte le repère du modèle, sans miroir.** X, Y et Z gardent leur signe,
le lacet restant `atan2` de l'axe X local. La tentation d'inverser Y à la frontière (parce
qu'Unreal est gauche et MVR droitier) rendait les deux bouts incohérents : l'export écrivait
`-Y` là où l'import relisait `-Y`, donc un aller-retour se validait tout seul pendant qu'un
fichier ouvert dans un autre outil montrait la scène mirroirée. La règle est écrite une fois
dans `ParseMvrMatrix` et une fois dans `FMvrWriter`, et vérifiée par
`Sceno.Catalog.MvrFrame` sur des valeurs fixes (100/200/300 cm → `1000,2000,3000` mm et lacet
90° → axe local `(0, 1, 0)`).

## 3. Identifiants et ré-import

Le MVR ne porte pas d'identifiant stable lisible (le parseur en fabrique un à chaque lecture).
L'import dérive le sien de ce qui ne bouge pas — calque, `gdtfSpec`, univers, adresse et rang
dans le calque — et l'écrit `fixture.mvr.<md5>`. Un ré-import reconnaît ses fixtures
(`Skipped`) au lieu de les dupliquer ; rien n'est écrasé.

## 4. Rapport

`FScenoMvrImportResult` : `FixturesFound`, `Imported`, `Skipped`, `UnknownTypes`,
`UnknownTypeSpecs`, `CreatedLayers`, `ReusedLayers`, `DurationMs`, `Summary()`.

Journal : `LogScenoImport`, `[ScenoImport] mvr fixtures=<n> ok=<n> unknown=<n> skipped=<n> time=<ms>ms`.

## 5. Vérifications

| Contrôle | Résultat |
|---|---|
| Build éditeur / Game | exit 0 / exit 0 |
| `Sceno.Catalog.MvrImport` | réussi |
| `Small.mvr` (2 fixtures, 1 type inconnu) | 2 lues, 2 écrites, 1 inconnue, 8 ms |
| `Wide.mvr` (2 calques, 4 fixtures) | 4 lues, 4 écrites, 2 calques créés |
| Ré-import de `Small.mvr` | 0 écrite, 2 reconnues, calques réutilisés |
| Undo d'un import | une seule entrée ; 0 fixture et 0 calque après annulation, tout revient au redo |
| Suite `Sceno` | **141 tests** |

## 7. Le fichier réel, et ce qu'il a révélé

`Plugins/ScenoCAD/TestData/MVR/FestivalGrandMA3.mvr` est un **export réel** (grandMA3 2.3,
scène « Basic Festival », diffusée par gdtf.eu) : 146 fixtures, 25 calques, 8 specs GDTF,
`verMajor=1 verMinor=5`. Le XML est repris tel quel ; seuls les payloads GDTF ont été retirés
de l'archive (10 Mo → 15 Ko). Provenance et détails : `Plugins/ScenoCAD/TestData/MVR/README.md`.

Ce fichier a cassé le lecteur écrit pour les fichiers synthétiques, sur quatre points :

| Ce que le parseur attendait | Ce que l'export contient | Correction |
|---|---|---|
| `gdtfSpec` / `gdtfMode` en attributs | éléments `<GDTFSpec>` / `<GDTFMode>` | lecture des deux formes |
| `universe` / `address` en attributs | `<Addresses><Address break="0">20993</Address></Addresses>`, **adresse absolue** | `univers = (abs-1)/512+1`, `adresse = (abs-1)%512+1` |
| `<Position><Location x y z>` | élément `<Matrix>` à 12 nombres (mm) | lecture de la matrice, translation + lacet |
| univers ≤ 32 | jusqu'à l'univers **62** | limite portée à **512** (`ScenoCommand.cpp`, `ScenoFixtureActorState`) |

Le silence était le pire des cas : sans ces corrections, les 146 fixtures arrivaient toutes en
univers 1 adresse 1, et l'écriture en lot refusait l'import entier pour chevauchement.

### Mesures

| Contrôle | Résultat |
|---|---|
| Fixtures lues / écrites | **146 / 146**, aucune perdue |
| Calques créés | **25** |
| Types résolus | 47 (Esprite + Spiider préchargés), **99 inconnus** listés |
| Durée | **103 ms** pour 146 fixtures (critère du plan : < 5 s pour 120) |
| Coordonnées | Esprite : matrice `{-1500,-1000,8524}` mm → `(-150, -100, 852,4)` cm, lacet 180° |
| Rotation | Spiider : matrice `{0,1,0}{-1,0,0}` → lacet **+90°** |
| Patch | adresse absolue 20993 → univers **42** adresse **1** |
| Ré-import | 0 écrite, 146 reconnues, aucune entrée d'undo créée |
| Undo | 146 fixtures et 25 calques retirés en une action |

Les rotations hors lacet (pitch/roll) ne sont pas extraites : les matrices du fichier réel
sont un lacet, éventuellement avec un miroir interne que le calcul de lacet absorbe.

## 8. Export (E14)

`FScenoMvrExporter` (`ScenoCAD/Public/MVR/ScenoMvrExporter.h`) lit la base du projet et écrit
une archive MVR 1.5 :

| Étape | Détail |
|---|---|
| Calques | un `<Layer>` par calque ; fixtures sans calque regroupées dans « (sans calque) » |
| Matrices | `{cos,-sin,0}{sin,cos,0}{0,0,1}` + translation en millimètres (cm base → m scène → mm MVR) |
| Spec GDTF | nom du type + `.gdtf`, caractères interdits remplacés |
| Patch | adresse **absolue** `(univers-1)*512 + adresse` |
| Divers | `FixtureID` à partir de 1001, `uuid` généré, `UnitNumber=0` |
| Écriture | `FMvrWriter::WriteToFile` (ZIP, `GeneralSceneDescription.xml`) — éditeur uniquement |
| Repère | coordonnées et lacet du modèle, sans miroir (voir §2) |

Avertissements **non bloquants** (un fichier incomplet mais lisible vaut mieux qu'un refus) :
type absent de la bibliothèque, chevauchement de patch calculé avec le footprint du mode porté,
fixtures sans calque.

`Sceno.Catalog.MvrExport` fait l'aller-retour complet : 3 fixtures (univers 1, 42 et 62 ;
adresses 1, 190 et 512 ; lacets 0°, 90°, -45°) exportées puis réimportées dans un autre
projet. Résultat mesuré : 3/3 fixtures, **positions à moins de 0,1 cm** (1 mm), univers et
adresses identiques, lacets conservés, types retrouvés par le nom de fiche.

## 9. Limites

- **Un seul export réel** : `FestivalGrandMA3.mvr` (grandMA3). Aucun fichier Vectorworks,
  Blender ou Capture n'a été essayé ; les structures `Truss`, `Support`, `Video` et les
  calques imbriqués ne sont pas lus.
- **GDTF de l'archive ignorés** : l'import ne lit pas les `.gdtf` embarqués ; les types sont
  rapprochés par nom. Sur le fichier réel, 99 des 146 fixtures tombent donc sur `type.inconnu`
  faute de bibliothèque.
- **Pas de `Symdef` ni de géométries** : ni truss, ni objets MVR, seules les fixtures sont lues.
- **Matrices non lues** : rotations en degrés (`Rotation`), pas de `Matrix` MVR.
- ~~Pas de dialogue d'aperçu~~ : livré le 2 décembre 2026 (§10).
- **Conflits de patch non arbitrés** : à l'import, si deux fixtures se chevauchent, l'écriture
  en lot refuse ; à l'export, le chevauchement n'est que signalé.
- **Pas de menu** : aucune entrée `Fichier > Exporter > MVR…` ; l'export s'appelle depuis le code.

## 10. Aperçu avant import (panneau, 2 décembre 2026)

Onglet « Import MVR » de la fenêtre `ScenoViewport.Panels` : un chemin, deux boutons
(**Analyser**, **Importer**) et le rapport. `ScenoMvrPreview::Analyze` lit l'archive avec
`FMvrParser::ImportFromFile` et compte **sans écrire** : fixtures, calques, univers, specs GDTF
avec leur nombre d'occurrences, specs absentes de la bibliothèque, adresses (univers, adresse)
portées deux fois, durée de lecture.

Mesuré sur `FestivalGrandMA3.mvr`, dans le panneau :

```
146 fixtures · 25 calques · 22 univers · 8 spec(s) inconnu(s) · 0 adresse(s) en double · 14 ms
Astra LED Technology@AX2-100 PixelBar.gdtf × 24   (type absent de la bibliothèque)
Cluster S2 × 1
Custom@Roxx_Cluster_B4_FC.gdtf × 1
Martin Professional@MAC Viper AirFX.gdtf × 18
Robe Lighting@Robin Esprite.gdtf × 3
Robe Lighting@Robin Spider.gdtf × 44
ROXX@CLUSTER B4-FC.gdtf × 23
Roxx@Cluster S2.gdtf × 32
```

Preuve : `Saved/Screenshots/auto-panels-mvr.png`. « Importer » appelle ensuite
`FScenoMvrImporter::ImportFile` sur la même base, avec la pile d'annulation de l'espace de
travail : l'import reste une seule entrée d'undo. `Sceno.Mvr.Preview` vérifie les deux fichiers
de test, la reconnaissance d'une spec connue (1 connue, 7 inconnues) et le refus d'un fichier
absent.

### Limites de l'aperçu

- **Reconnaissance par nom** : une spec est « connue » si son nom (sans dossier ni extension)
  correspond au **nom** d'un type de la bibliothèque. Les GDTF embarqués ne sont toujours pas
  lus, donc un type présent dans l'archive mais absent de la base reste annoncé inconnu.
- **Pas d'aperçu 3D** : ni positions, ni plan de scène ; seulement des comptes.
- **Conflits de patch partiels** : seules les paires (univers, adresse) rigoureusement
  identiques sont comptées ; un chevauchement de footprint n'est pas détecté.
