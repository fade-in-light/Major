# Câblage et énergie — E16

Étape **E16** du plan [`App.md`](../App.md). Suite de [`Patch.md`](Patch.md) (DMX) et de
[`Accessories.md`](Accessories.md) (E15).

Un plan de tournée ne se contente pas de placer des projecteurs : il dit **ce qui est relié à
quoi** et **ce qui tient sur le disjoncteur**. E16 livre le modèle de câble, les chaînes DMX,
les circuits électriques, le calcul de charge, l'alerte et l'export CSV.

---

## 1. Schéma (migration 009)

| Élément | Rôle |
|---|---|
| `circuit` | circuit électrique : nom, phase, tension, disjoncteur, cos φ |
| `fixture.circuit_id` | circuit d'une fixture (vide = non affectée) |
| `fixture_type.power_watts` | puissance d'un type (0 = inconnue) |
| `cable` (existant) | de fixture à fixture, connecteur, longueur, notes |

La puissance n'est **pas** lue dans le GDTF : elle n'y est pas exploitable de façon uniforme.
Elle se saisit par type (`FScenoPowerRepo::SetTypePower`) et 0 signifie « inconnue » — le calcul
signale alors ces fixtures au lieu de les compter pour zéro watt, ce qui sous-estimerait la
charge en silence.

## 2. Calcul de charge

`ScenoPower::Evaluate` (`Scene/ScenoPowerModel.h`) applique `P = U·I·cosφ`, donc `I = P / (U·cosφ)`.

| Règle | Valeur |
|---|---|
| Marge de tournée | `I / I_disjoncteur > 0,8` → **avertissement** |
| Disjonction | `I / I_disjoncteur > 1,0` → **surcharge** |
| Circuit sans fixture | état `vide` |
| Tension ou cos φ nuls | courant 0, jamais une division infinie |

Cas chiffrés (`Sceno.Power.Model`, U = 230 V, cos φ = 0,95, disjoncteur 16 A) :

| Cas | Résultat |
|---|---|
| 2185 W | **10,00 A** (cas connu, valeur exacte) |
| Charge recommandée | 16 A × 0,8 = 12,8 A → **2796,8 W** |
| 6 × 575 W = 3450 W | **15,79 A**, charge 98,7 % → avertissement |
| 7 × 575 W = 4025 W | **18,42 A**, charge 115 % → surcharge |
| 2791,8 W / 2801,8 W | ok / avertissement (le seuil bascule à 2796,8 W) |
| 1000 W + une fixture sans puissance | 1000 W comptés, 1 fixture signalée sans puissance |

Les fixtures sans puissance déclarée restent comptées dans `FixtureCount` et listées dans
`UnratedFixtureIds` : la charge affichée est un **minorant** tant qu'elles existent.

## 3. Chaînes DMX

`ScenoCabling::BuildDmxChains` ne suit que les câbles dont le connecteur est du signal
(`XLR`, `DMX`, `daisy`) ; un câble secteur (Schuko, PowerCON, CEE) ne crée pas de chaîne.

| Cas | Comportement |
|---|---|
| Chaîne simple A→B→C | une chaîne, ordre du signal conservé |
| Changement d'univers en cours de chaîne | chaîne **coupée** avec la raison (« changement d'univers : 1 puis 2 ») |
| Boucle (C→A) | `bHasLoop`, la marche s'arrête à la première répétition |
| Plus de 32 appareils | `bTooLong` (un splitter devient nécessaire) |
| Fixture sans câble | hors chaîne |

Une fixture n'a qu'une sortie DMX : la première liaison tracée gagne, les suivantes sont
ignorées plutôt que de dupliquer le signal.

## 4. Commandes

| Commande | Refus |
|---|---|
| `CreateCable` | extrémité vide ou identique, connecteur vide, fixture absente, projets différents, **doublon (même paire, même connecteur)** |
| `SetLength` | ≤ 0 (une longueur nulle rendrait le plan inutilisable) |
| `SetConnector` / `SetNotes` | connecteur vide |
| `DeleteCable` | — |
| `CreateCircuit` | nom vide, phase hors L1/L2/L3, tension hors 110..480 V, disjoncteur hors 0..400 A, cos φ hors 0..1 |
| `SetBreaker` / `SetCosPhi` / `SetPhase` | mêmes bornes |
| `DeleteCircuit` | circuit encore chargé par au moins une fixture |
| `AssignFixture` | fixture ou circuit absent |
| `ClearFixture` | — |

Une longueur à 0 à la création est **mesurée** sur les positions (mètres, arrondi au décimètre) :
un plan faux de trois mètres se paie en tournée.

L'affectation écrit `fixture.circuit_id` par change set `Fixture` : elle s'annule comme
n'importe quelle édition, sans table d'affectation intermédiaire.

## 5. Export CSV

`ScenoCablingCsv::Build` produit un plan lisible dans un tableur : section circuits (nom, phase,
disjoncteur, tension, cos φ, nombre de fixtures, watts, ampères, charge %, état avec le nombre
de puissances inconnues), total, section câbles, section chaînes DMX (univers, nombre, ordre,
état). Séparateur `;`, guillemets doublés, cellules contenant `;` échappées, CRLF.

```
Circuits
Nom;Phase;Disjoncteur (A);Tension (V);Cos phi;Fixtures;Watts;Amps;Charge;Etat
Pupitre 1;L1;16.0;230;0.95;6;3450;15.79;98.7 %;avertissement
...
Cables
De;Vers;Connecteur;Longueur (m);Notes
fixture.a;fixture.b;XLR5;1.00;"tendu; proche du praticable"
```

## 6. Viewport et panneau « Câbles & DMX » (T4)

Le viewport trace les câbles entre les fixtures et permet de les créer à la souris :
sélectionner une fixture, appuyer sur **K**, puis cliquer la fixture de destination. La longueur
est mesurée à la création et affichée dans la fiche du câble ; `Suppr` supprime le câble
sélectionné, `Échap` annule le mode câble. Un clic près d'une ligne sélectionne le câble (8 px).
La longueur mesurée peut ensuite être ajustée (mise au point sur le terrain) depuis la liste.

L'onglet **Câbles & DMX** de l'espace de travail liste les câbles (tri par extrémités ou par
longueur décroissante, filtre texte sur les extrémités, le connecteur et les notes) et le patch
de chaque fixture. Les chevauchements de canaux sont marqués **CONFLIT** en rouge. Une fixture
du patch peut être sélectionnée pour saisir son univers et son adresse ; le bouton
**Patch auto 1..8** compacte les adresses des univers 1 à 8.

Les conflits affichés utilisent le footprint du mode DMX actif (`ScenoTypeModes::ResolveFootprint`),
pas seulement le début de l'adresse.

## 7. Étiquettes terrain (P1)

Chaque câble reçoit à sa création un libellé lisible sur le terrain, attribué **une seule fois** :
il n'est jamais recalculé, ni lors d'un déplacement, ni lors d'un tri.

**Hypothèse de numérotation (modifiable).** `<PRÉFIXE>-<NNN>` :

- **Préfixe** : trois caractères majuscules tirés du nom du calque de la fixture de départ
  (« Cour » → `COU`, « jardin 2 » → `JAR`) ; séparateurs ignorés, nom vide → `CAB`.
- **Numéro** : premier libre pour ce préfixe dans le projet, sur trois chiffres (`COU-001`) ;
  au-delà de 999 il garde tous ses chiffres (`COU-1000`).
- **Jamais de réemploi** : le suivant est `max(existant) + 1`. Supprimer `COU-001` ne
  redistribue pas son numéro, sinon l'étiquette restée collée désignerait un autre câble.
- **Une série par préfixe** : deux câbles partis de calques différents ouvrent deux séries
  (`COU-001`, `JAR-001`) ; un câble qui arrive avec un libellé le conserve.

Rien de tout cela n'est figé au-delà de la colonne : la règle vit dans `ScenoCableLabels`
(`Plugins/ScenoData/Source/ScenoData/Public/Scene/ScenoCableLabels.h`) ; changer le format ou le
préfixe se fait dans `MakePrefix` / `FormatLabel`, sans migration.

**Mise en œuvre.**

- migration **013** : colonne `cable.label` (vide pour les câbles antérieurs) et index unique
  partiel `(project_id, label) WHERE label <> ''` ;
- `FScenoCableCommands::CreateCable` remplit le libellé si l'appelant n'en fournit pas : c'est
  le seul point d'attribution, donc viewport, imports et tests passent tous par lui ;
- export JSON : champ `label` ; viewport : libellé affiché au milieu du câble quand les
  étiquettes sont visibles, surligné pour le câble sélectionné.

### 7.1 Planche d'étiquettes A4

`ScenoLayoutExport::WriteLabelSheetPdf` imprime la planche du projet (`ScenoLabelSheet`,
`Plugins/ScenoLayout/Source/ScenoLayout/Public/Layout/ScenoLabelSheet.h`). Chaque cellule porte
le repère en gros (10 mm), puis `DE <type> <suffixe>`, `VERS <type> <suffixe>`, le connecteur et
la longueur : les deux extrémités se lisent sur l'étiquette elle-même, sans ouvrir la fiche du
câble.

| Réglage (`FScenoLabelSheetOptions`) | Défaut | Effet |
|---|---|---|
| Papier | A4 portrait | `EScenoPaperSize` ; 12 mm de bande réservés au titre et au pied |
| Cellule | 87 × 32 mm | deux colonnes sur A4, 4 mm d'écart |
| Grille | calculée | 2 × 7 = 14 étiquettes par page, jamais de débordement |
| Exemplaires | 2 par câble | un repère à chaque extrémité |
| Traits de coupe | activés | pointillés autour de la cellule |

Les textes sont **mesurés avant d'être écrits** : `ScenoLabelSheet::TextWidthMm` applique les
métriques Helvetica de la police du PDF. Un repère trop large rétrécit (10 mm au plus, 5 mm au
moins), un nom de type long passe sur deux lignes à 2,6 mm, et au-delà il est tronqué avec `...`
plutôt que de déborder sur l'étiquette voisine ; les cas tronqués sont comptés dans
`FScenoLabelSheetSummary::TruncatedCount` et signalés dans les avertissements. L'interligne se
resserre quand un nom est replié, pour que la dernière ligne reste toujours à 3,5 mm du bord bas
de la cellule.

Un câble sans repère (antérieur à la migration 013) n'est **pas** imprimé à blanc : il est compté
dans `FScenoLabelSheetSummary::UnlabeledCount` et signalé par un avertissement. Un projet sans
câble étiqueté fait échouer la sortie avec un message explicite, jamais un PDF muet. La planche
utilise le même assembleur que le dossier technique (`SavePdfPages`) : une page par feuille,
police Helvetica, noir et blanc.

**Depuis l'application.** L'onglet **Export** de l'espace de travail porte la case
**Planche d'étiquettes** : elle écrit `etiquettes.pdf` dans le dossier d'export, à côté du plan et
des CSV. La ligne sous la case porte les réglages : **exemplaires par câble** (1 à 4), **format
papier** (A4 à A0) et **traits de coupe**. Sans y toucher : A4, deux exemplaires, traits actifs.
Les noms affichés et les formats exportés sortent de `ScenoLabelSheet::PaperChoices()`, une seule
liste : le combo ne peut pas proposer un papier que l'export ne connaît pas. Un projet sans câble étiqueté n'échoue pas : la planche est signalée en avertissement
avec son motif, et les avertissements de troncature y figurent aussi.

**Reste ouvert** : le préfixe reste dérivé du nom de calque ; le choisir par projet demanderait
une colonne de réglage.

## 8. Vérifications

| Contrôle | Résultat |
|---|---|
| Build éditeur / Game | exit 0 / exit 0 |
| `Sceno.Power.Model` | réussi (valeurs du §2, seuils, puissance inconnue, tension nulle) |
| `Sceno.Power.Commands` | réussi : circuits, validations, affectations, undo/redo, suppression refusée puis acceptée, persistance |
| `Sceno.Cabling.Chains` | réussi : ordre du signal, coupure d'univers, boucle, secteur hors DMX, > 32 appareils |
| `Sceno.Cabling.Commands` | réussi : **50 câbles** saisis, longueur mesurée 1,00 m, doublon/auto-liaison refusés, undo, CSV |
| `Sceno.Viewport.Cabling` | réussi : câble 5,00 m, doublon/suppression, mode câble, conflits DMX, auto-patch |
| `Sceno.Cabling.Labels` | réussi : préfixe/format, numéro jamais réutilisé, libellé importé conservé, persistance |
| `Sceno.Layout.Labels.Sheet` | réussi : 3 câbles lus, 1 sans repère signalé, extrémités résolues, grille 2 × 7, PDF avec 2 exemplaires et 1 page |
| Preuve à l'écran (`-ScenoProofLabels`) | 6 fixtures et 7 câbles : repères `COU-001` à `JAR-004` lisibles au milieu des tracés (capture `Saved/Screenshots/labels-viewport.png`) |
| Planche vérifiée à l'image | 3 pages A4 de 14 cellules : repères `COU-001` à `COU-1000`, noms de type longs repliés, texte et pointillés de coupe à l'intérieur des cellules |
| Suite `Sceno` | **191 tests**, 0 échec |

## 9. Limites

- **Tracé en ligne droite** : le viewport relie les centres des fixtures, sans chemin de câble
  ni spline ; la longueur affichée reste la distance à vol d'oiseau.
- **Connecteur par défaut XLR5** : la création au viewport utilise ce connecteur ; les autres
  valeurs passent par `SetConnector` (pas encore de sélecteur dans la fiche câble).
- **Longueur mesurée à vol d'oiseau** : pas de chemin de câble, pas de mou, pas de détour par
  une perche. La longueur réelle d'une tournée est toujours plus grande.
- **Pas de calcul triphasé équilibré** : chaque circuit est monophasé ; le déséquilibre entre
  L1/L2/L3 n'est pas agrégé.
- **Pas de chute de tension** : ni section de câble, ni longueur maximale admissible.
- **Puissance par type seulement** : pas de puissance par mode DMX, pas de facteur de
  puissance par appareil.
- **sACN seulement logique** : un câble réseau est classé `Network` mais ne crée pas de chaîne
  et n'est pas routé.
- **Rien dans le MVR** : câbles et circuits ne sont ni lus ni exportés en MVR.
- **Planche sans code** : le repère est du texte, pas un QR ni un code-barres ; un câble renommé
  demande une réimpression.
- **Pas de filtre** : la planche imprime tous les câbles étiquetés du projet, sans sélection par
  calque, par univers ni par circuit.
- **Deux exemplaires par défaut** : un choix, pas une règle ; `CopiesPerCable = 1` suffit pour un
  câble très court.
