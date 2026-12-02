# Étape 14 — Layout Editor & export PDF / CSV

## 1. Livrables

| Fichier | Rôle |
|---|---|
| `Plugins/ScenoLayout/ScenoLayout.uplugin` | Plugin (Runtime, dépend de ScenoData et ScenoVector) |
| `Source/ScenoLayout/ScenoLayout.Build.cs` | Module (Core, CoreUObject, Engine, ScenoData, ScenoVector) |
| `Source/ScenoLayout/Public/Layout/ScenoSheet.h` | Formats papier, cartouche, feuille, document, révisions |
| `Source/ScenoLayout/Public/Layout/ScenoViewport.h` | Fenêtre de vue (cadre papier, échelle, verrou) |
| `Source/ScenoLayout/Public/Layout/ScenoSheetEditor.h` + `Private/Layout/ScenoSheetEditor.cpp` | Opérations de l'éditeur : grille 5 mm, déplacement/redimensionnement bornés, validation, densité |
| `Source/ScenoLayout/Public/Layout/ScenoLegend.h` + `Private/Layout/ScenoLegend.cpp` | Légende automatique : symboles utilisés, fixtures (univers/adresse/type/calque), filtre par calque |
| `Source/ScenoLayout/Public/Layout/ScenoLayoutExport.h` + `Private/Layout/ScenoLayoutExport.cpp` | Dossier PDF multi-pages, cartouche, légende dessinée, CSV patch/inventaire/câblage, listing |
| `Source/ScenoLayout/Private/Tests/ScenoLayoutTests.cpp` | 9 tests d'automatisation |
| `Source/ScenoLayout/Private/ScenoLayoutModule.cpp` | `IMPLEMENT_MODULE` |

Deux écarts assumés par rapport à la table du cahier des charges, pour éviter des fichiers coquilles
vides :

- `SheetEditor.cpp` (UI Slate) et `TitleBlockRenderer.cpp` sont fusionnés dans
  `ScenoSheetEditor.cpp` / `ScenoLayoutExport.cpp` : **il n'existe aucune UI Slate dans ce
  projet** (aucun précédent, aucun `Slate`/`SlateCore` dans les dépendances). L'éditeur est donc
  le modèle document + ses opérations testables, pas une fenêtre.
- `PdfDossierExporter.cpp` et `CsvExporter.cpp` sont les fonctions `WriteDossierPdf` /
  `WriteCsv*` de `ScenoLayoutExport.cpp`, qui partagent le même échappement PDF/CSV.

## 2. Approche

### 2.1 Modèle de feuille

`EScenoPaperSize` (A4, A3, A2, A1, A0) × `bLandscape` donne les dimensions en mm
(A4 portrait 210 × 297, A3 paysage 420 × 297, A0 paysage 1189 × 841). `FScenoSheet` porte les
marges (10 mm par défaut), les viewports et les cartouches ; `FScenoSheetDocument` possède les
feuilles et l'historique des exports.

`FScenoViewport` référence une vue de l'étape 13 par `DrawingViewId` (GUID du document de plans),
et non par un pointeur : le document reste sérialisable. `Scale` (0,02 = 1:50) et `bLockScale`
sont portés par le viewport, mais le rendu **adapte** la vue au cadre (`FitScale` =
min(largeur, hauteur) des ratios) : un viewport à la taille papier de la vue donne 1:1 exactement.

### 2.2 Éditeur (modèle + opérations)

Sans Slate, l'éditeur est un ensemble de fonctions pures sur `FScenoSheet` :

- `SnapToGrid` : aimantation (5 mm dans les tests).
- `MoveViewport` / `ResizeViewport` : position et taille aimantées puis **bornées** à la zone
  imprimable (feuille − 2 × marge) ; taille minimale 10 mm.
- `AddViewport` : refuse un GUID invalide, une taille nulle ou un cadre hors zone imprimable.
- `ValidateSheet` : bloquant si un viewport sort de la zone imprimable, est de taille nulle ou
  recouvre un cartouche ; avertissement si deux viewports se chevauchent ou si la densité de
  remplissage dépasse **60 %** (suggestion de découpage, §7 du cahier des charges).
- `FitScale` : échelle d'adaptation d'une vue 2D dans un cadre.

La validation est ce qui garantit « pas de coupure » à l'impression : un viewport hors marge est
refusé avant l'export.

### 2.3 Cartouches

`FScenoTitleBlock` : projet, client, lieu, auteur, révision, échelle, date, cadre.
`ScenoLayoutExport::FillTitleBlock(Database, ProjectId, Revision, …)` lit le projet **dans la
base** à chaque export (nom courant, date du jour) ; un projet supprimé laisse le cartouche
inchangé et retourne `false`. La ligne de titre (« Feuille <nom> - A0 - échelle voir
cartouche ») est écrite en haut de page ; le cartouche est dessiné avec ses 7 champs.

### 2.3 bis Légende automatique

`ScenoLegendBuilder::Build(Database, ProjectId, Scene, LayerIds, Legend, Error)` construit la
légende d'une feuille à partir des deux sources de vérité :

- **symboles utilisés** depuis la scène de l'étape 13 (`FScenoBoxInstance::SymbolId`), comptés par
  symbole, triés du plus utilisé au moins utilisé, avec leur signification
  (`SymbolMeaning` : PAR, Wash, Découpe, Structure, Prise) ; les structures ne sont pas des
  symboles ;
- **fixtures du patch** depuis la base : identifiant, type, univers, adresse, footprint, calque ;
- **filtre par calque** : `LayerIds` vide = tous les calques ; sinon ne restent que les fixtures
  de ces calques **et les symboles sont recomptés** sur ces seules fixtures. Un identifiant de
  calque qui ne donne aucune fixture est une erreur explicite, pas une légende vide muette.

La légende est portée par `FScenoSheet::Legend` (rectangle papier, sections activables,
`bEnabled`) et dessinée par `WriteDossierPdf` : cadre 0,25 mm, titre `LEGENDE`, une ligne par
symbole (`Projecteur Wash - projector_wash x3`), une ligne par fixture
(`<id> U2/100 Wash LED [Scene] FP16`). Le nombre de lignes est borné par la hauteur du cadre et
les textes restent soumis au plancher de 6 pt.

### 2.4 Dossier PDF multi-pages

PDF 1.4 écrit à la main (pas de libharu, cohérent avec l'étape 13) :

- une page par feuille, `/MediaBox` aux dimensions papier converties en points (72/25,4) ;
- un flux de contenu par feuille : cadre 0,5 mm, cadres de viewports 0,18 mm, primitives de la
  vue reprojetées dans le cadre (échelle d'adaptation), cartouches 0,25 mm, légende automatique ;
- police base-14 `/Helvetica` + `/WinAnsiEncoding` (pas de substitution, mais non embarquée : §6) ;
- métadonnées `/Title`, `/Author`, `/Subject` ;
- table `xref` avec offsets réels (le brouillon d'objets de la première version a été remplacé par
  une construction unique : objets page/contenu/police puis objet Info).

**Planchers d'impression** : `DrawTextPdf` borne toute taille à **6 pt** et chaque trait de
primitive à **0,1 mm** papier, quel que soit le facteur d'adaptation du viewport. Les cadres
(0,18 / 0,25 / 0,5 mm) sont au-dessus du plancher.

### 2.5 CSV

Trois fichiers UTF-8 **avec BOM**, séparateur configurable (`;` par défaut, `,` accepté),
échappement des guillemets et retours ligne :

| Fichier | Colonnes |
|---|---|
| `patch.csv` | `Fixture;Type;Univers;Adresse;Footprint;Calque` |
| `inventaire.csv` | `Type;Quantite;Prestataire;TauxJournalier` |
| `cablage.csv` | `De;Vers;Connecteur;Longueur;Notes` |

Les lignes viennent des repositories (`ListByProject`), pas de copies en mémoire : le CSV reflète
la base au moment de l'export. Les trois writers partagent les mêmes constructeurs de lignes que
`BuildListingLines`, qui produit l'instantané utilisé par les révisions (une ligne par
enregistrement, préfixée `patch | `, `inventaire | ` ou `cablage | `).

### 2.6 Révisions et diff des listings

`FScenoSheetDocument::MakeRevision(PageCount, Author, Hash, Notes)` incrémente
`NextRevisionNumber` et étiquette `R01`, `R02`, … (via `RevisionLabel`, `R%02d`). L'historique
garde date, auteur, nombre de pages, hash et notes.

`RecordRevision(Document, Database, ProjectId, Author, Notes, Out, Error)` complète cette
révision : il lit le listing en base (`BuildListingLines`), en calcule le MD5 (32 caractères
hex), prend le nombre de feuilles du document et stocke l'instantané des lignes dans
`FScenoLayoutRevision::Listing`. Le hash ne dépend **que** du listing : ajouter une feuille change
`PageCount` sans changer le hash, ce qui distingue un changement de mise en page d'un changement
de données.

`DiffRevisions(Before, After)` compare les deux instantanés et rend `Added` (lignes présentes
seulement après), `Removed` (seulement avant), `bIdentical`, `NumChanges()` et les nombres de
pages avant/après. Le diff est ensembliste et ordonné (ordre du listing de `After` pour les
ajouts, de `Before` pour les retraits) : une ligne modifiée apparaît une fois retirée et une fois
ajoutée, ce qui est le comportement attendu pour un listing ligne à ligne.

## 3. Mesures réelles

Machine : poste de développement Windows, UE 5.5, build Development Editor, tests `-game`
`-RenderOffscreen`. Toutes les valeurs ci-dessous sont **extraites du log**
`Saved/Logs/ScenoTestsStep14.log` de la dernière campagne (72/72 verts).

### 3.1 Feuille A0, 5 vues

Scène de 100 fixtures + 1 structure, 5 vues (2 plans 1:50 et 1:100, 1 coupe, 2 élévations),
5 viewports 300 × 330 mm, cartouche 250 × 110 mm, grille 5 mm.

| Mesure | Valeur |
|---|---|
| Export PDF (5 vues, 1 page) | **20,15 ms** (cible < 3000 ms) |
| Taille du PDF | **313 753 octets** |
| `/MediaBox` A0 paysage | 3370,394 × 2383,937 pt (1189 × 841 mm) |
| Cadres de viewports | 5, aucun hors zone, aucun chevauchement |
| Densité de remplissage | 51,6 % (sous le seuil de 60 %) |

Sur les 8 exécutions de la campagne (avant et après les planchers d'impression), l'export A0 à
5 vues varie de **15,5 à 24,4 ms** ; la dernière mesure retenue est 20,15 ms.

### 3.2 Échelle verrouillée

Deux structures de 10 cm dont les centres sont à 10 m, vue plan 1:50, viewport à la taille papier
de la vue (adaptation 1:1), 2 feuilles A3 (paysage + portrait).

| Mesure | Valeur |
|---|---|
| Export 2 pages | **1,31 ms** |
| Cote de 10 m dans le PDF | **566,9290 pt** (attendu 566,9291 pt) |
| Écart | **0,0001 pt**, soit 0,000035 mm (0,035 µm) |
| Cadre de feuille A3 | 1190,5510 pt (420 mm), plus long que la cote |
| Pages | 2 (une par feuille) |

### 3.3 Impression

Extraction des opérateurs `w` et `Tf` du PDF A0 :

| Mesure | Valeur | Cible |
|---|---|---|
| Trait minimal | **0,100 mm** | ≥ 0,1 mm |
| Texte minimal | **6,00 pt** | ≥ 6 pt |
| Texte de légende | 2,5 mm = 7,09 pt | ≥ 6 pt |
| Texte de cartouche | 3,0 mm = 8,50 pt | ≥ 6 pt |

### 3.4 CSV

Projet de test : 3 fixtures (2 types), 1 câble, 1 ligne d'inventaire.

| Mesure | Valeur |
|---|---|
| 3 fichiers écrits | **3,49 ms** |
| `patch.csv` | 226 octets, entête + 3 lignes |
| `inventaire.csv` | 76 octets, entête + 1 ligne |
| `cablage.csv` | 133 octets, entête + 1 ligne |
| BOM | `EF BB BF` vérifié octet par octet |
| Couverture | 3/3 fixtures (100 %) retrouvées par identifiant |
| Séparateur virgule | entête `Fixture,Type,...` vérifié |

### 3.5 Cartouche lié à la base

| Mesure | Valeur |
|---|---|
| Nom initial | `Dossier Test` (depuis la base) |
| Après renommage en base | `Dossier Renomme` |
| Révision R01 → R02 | libellés exacts, PDF contient les deux champs |
| Historique | R01 (1 page), R02 (2 pages), hash distincts, `NextRevisionNumber` = 3 |

### 3.6 Éditeur

| Mesure | Valeur |
|---|---|
| Aimantation (22,0 ; 23,0) sur grille 5 mm | (20,0 ; 25,0) |
| Taille 103 mm aimantée | 105 mm |
| Redimensionnement −500 mm avec minimum 10 mm | 10 × 10 mm |
| Déplacement à (2000 ; 2000) | borné à 305 mm en X (420 − 10 − 105) et 212 mm en Y |
| Feuille valide (viewport loin du cartouche) | 0 avertissement |
| Densité 86 % | avertissement « densite 86 % > 60 % » |
| `FitScale` demi-cadre | 0,5 (vérifié à 0,001) |

### 3.7 Légende automatique

Projet de test : 4 fixtures sur 2 calques (1 PAR + 3 Wash), 3 symboles distincts dans la scène
plus 1 structure (ignorée), feuille A3 paysage, cadre de légende 380 × 120 mm.

| Mesure | Valeur |
|---|---|
| Construction de la légende (4 fixtures, 2 symboles) | **0,451 ms** |
| PDF 1 page A3 avec légende dessinée | **0,665 ms**, **1756 octets** |
| Symboles listés | 2 : Wash ×3 (le plus utilisé), PAR ×1 |
| Fixtures listées | 4, avec `U2/100`, `Wash LED`, calque `Scene`, `FP16` |
| Filtre sur le calque `Scene` | 1 fixture, **1 symbole** (recompté à 1) |
| Filtre sur un calque inconnu | refus (`false`), 0 fixture |
| Contenu du PDF | `LEGENDE`, `Projecteur Wash`, `x3`, `U2/100`, `Wash LED`, `Scene`, identifiant de fixture |

### 3.8 Diff de révisions

Même projet (3 fixtures, 1 câble, 1 ligne d'inventaire), 1 feuille A3.

| Mesure | Valeur |
|---|---|
| `RecordRevision` R01 (8 lignes de listing) | **0,906 ms** |
| Hash R01 | `a17ff482…` (32 caractères, MD5 du listing) |
| Listing | 4 lignes `patch`, 2 `inventaire`, 2 `cablage` |
| R02 après ajout d'une fixture | diff **1 ajout / 0 retrait**, hash différent |
| Ligne ajoutée | celle de la nouvelle fixture (identifiant retrouvé) |
| R03 après ajout d'une 2ᵉ feuille | `PageCount` 1 → 2, listing **identique**, hash stable |
| R01 comparée à elle-même | `bIdentical` = true |

## 4. Tests

`Automation RunTests Sceno` : **72 tests, 72 succès, 0 échec** (63 des étapes 1–13 + 9 de l'étape 14).

| Test | Ce qui est vérifié |
|---|---|
| `Sceno.Layout.Paper.Formats` | A4/A0 portrait et paysage, nom A3, `R01`/`R12`, document, `AddSheet` |
| `Sceno.Layout.Editor.Grid` | Aimantation, bornes, taille minimale, validation, densité, `FitScale` |
| `Sceno.Layout.Pdf.ScaleLocked` | 2 pages, cote 566,9290 pt, cadre plus long que la cote |
| `Sceno.Layout.Pdf.A0FiveViews` | 5 vues, export < 3 s, 1 page, `MediaBox`, cartouche, métadonnées, planchers 0,1 mm / 6 pt |
| `Sceno.Layout.Csv.Exports` | BOM, entêtes, 3/3 fixtures, lignes inventaire/câblage, séparateur virgule |
| `Sceno.Layout.Revision.History` | R01→R02, historique, pages, hash distincts |
| `Sceno.Layout.Legend.Automatic` | 2 symboles comptés/triés, 4 fixtures avec univers/adresse/type/calque, filtre par calque, refus d'un calque inconnu, contenu du PDF |
| `Sceno.Layout.Revision.Diff` | listing de 8 lignes, hash 32 caractères, 1 ajout / 0 retrait, hash stable si seul le nombre de pages change, identité réflexive |
| `Sceno.Layout.TitleBlock.Database` | Nom depuis la base, renommage, révision, présence dans le PDF |

## 5. Definition of Done

| Exigence | État | Preuve |
|---|---|---|
| Éditeur de feuilles A4/A3/A0 paysage/portrait | **Oui (modèle + opérations)** | `Sceno.Layout.Paper.Formats`, `Sceno.Layout.Editor.Grid` |
| Fenêtres de vue redimensionnables et à l'échelle | **Oui** | `ResizeViewport` borné, `FitScale`, cote exacte à 1:1 |
| Cartouches et légendes automatiques | **Oui** | `FillTitleBlock` (projet, date, révision) ; légende : symboles utilisés + fixtures (univers/adresse/type), filtre par calque |
| Comparaison de deux révisions (diff des listings) | **Oui** | `RecordRevision` (instantané + hash) et `DiffRevisions` (ajouts/retraits) |
| Export PDF multi-pages fidèle | **Oui** | 2 pages, `MediaBox` exacts, xref valide, planchers d'impression |
| Export CSV patch + inventaire + câblage | **Oui** | 3 fichiers, 100 % des fixtures, entêtes conformes |

Critères de validation (§6) :

| Test | Attendu | Mesuré |
|---|---|---|
| Feuille A0 5 vues | < 3 s | **20,15 ms** |
| Échelle verrouillée | cotes exactes | **566,9290 pt** pour 200 mm (écart 0,0001 pt) |
| Cartouche lié à la DB | nom à jour | `Dossier Renomme` après renommage |
| CSV patch | 100 % des fixtures | 3/3, 6 colonnes |
| Impression | traits ≥ 0,1 mm, textes ≥ 6 pt | **0,100 mm / 6,00 pt** |
| Légende | symboles + fixtures complètes, filtrables | 2 symboles / 4 fixtures, filtre 1/1 |
| Révisions | diff exploitable | 1 ajout / 0 retrait, hash stable si pages seules |

## 6. Limites et non-faits

- **Pas d'UI Slate** : l'éditeur est le modèle document + les opérations (aimantation, bornes,
  validation). Aucune fenêtre, aucun drag & drop réel, aucun zoom/pan écran. C'est la limite
  structurelle du projet (aucun module UI existant).
- **Police non embarquée** : PDF base-14 `/Helvetica` + `/WinAnsiEncoding`, pas de fichier de
  police embarqué. Les accents hors WinAnsi et les caractères non latins ne sont pas garantis ;
  le repli est documenté ici plutôt que silencieux.
- **Diff de révisions** : ensembliste, ligne à ligne, sans coloration ni fusion des lignes
  modifiées (une modification = un retrait + un ajout). Les instantanés de listing vivent dans le
  document en mémoire ; ils ne sont pas encore persistés en base, donc un historique rouvert après
  redémarrage ne porte pas les listings (seuls libellé, date, auteur, pages, hash et notes
  survivent si le document est sérialisé).
- **Légende** : elle est construite à partir de la scène fournie par l'appelant
  (`ScenoLegendBuilder::Build`) puis activée sur la feuille ; elle n'est pas recalculée
  implicitement par `WriteDossierPdf`, qui ne reçoit ni base ni scène. Son placement est manuel
  (`RectMinMm` / `RectSizeMm`) et n'est pas contrôlé par `ValidateSheet` (chevauchement possible
  avec un viewport, à la charge de l'appelant).
- **Significations de symboles** : table fixe pour les 5 symboles de la bibliothèque ; un symbole
  inconnu est listé avec son identifiant brut.
- **Modèles de cartouche `.scenotpl`** : non implémentés ; les cartouches sont des structures
  copiables dans le document, pas des fichiers.
- **Aplatissement des transparences** : sans objet, le PDF n'émet aucune transparence.
- **Pas de contrôle visuel automatisé** (comparaison d'images) : la fidélité est vérifiée par les
  dimensions `MediaBox`, les longueurs de segments et les planchers d'impression, pas par
  comparaison de rendus.

## 7. Commandes

Compilation :

```bash
export MSYS2_ARG_CONV_EXCL='*'
"C:/Program Files/Epic Games/UE_5.5/Engine/Build/BatchFiles/Build.bat" ScenoSuiteEditor Win64 \
  Development -Project="<projet>/ScenoSuite.uproject" -WaitMutex -NoHotReloadFromIDE
```

Tests :

```bash
"C:/Program Files/Epic Games/UE_5.5/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" \
  "<projet>/ScenoSuite.uproject" /Game/Maps/L_ScenoLaserTest -game -RenderOffscreen \
  -ResX=640 -ResY=360 -ExecCmds="Automation RunTests Sceno" \
  -TestExit="Automation Test Queue Empty" -ScenoExitWhenDone -unattended -nopause -nosplash \
  -log -abslog="<projet>/Saved/Logs/ScenoTestsStep14.log"
```

## 8. Notes de mise au point

Trois causes réelles ont été corrigées pendant la campagne, et non contournées dans les tests :

1. `ScenoSheet.h` déclarait des `USTRUCT` sans inclure `ScenoSheet.generated.h` : le module ne
   compilait pas (`GENERATED_BODY` non défini, C4430). L'include est la dernière ligne d'include.
2. Le premier essai de test d'échelle utilisait des structures de taille nulle : la scène
   dégénérait et la cote disparaissait du PDF (aucun segment de 566,93 pt). Les structures font
   10 cm, comme à l'étape 13.
3. Le test prenait le **plus long** segment du PDF : c'était le cadre de feuille (1190,55 pt), pas
   la cote. Le test cherche maintenant la cote parmi tous les segments et vérifie en plus que le
   cadre est plus long qu'elle.

4. `RecordRevision` était déclaré avant la définition de `FScenoSheetDocument` : le header ne
   compilait pas. Une déclaration anticipée de la classe suffit, sans déplacer le code.

Le premier jet de `WriteDossierPdf` ajoutait l'objet Info deux fois avec des offsets `xref`
incohérents ; la version livrée construit les objets une fois, dans l'ordre page → contenu →
police → Info, et calcule les offsets après écriture.
