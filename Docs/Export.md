# Export PDF, CSV et JSON — T6

Étape **T6** de [`App2.md`](../App2.md). Les exports permettent de sortir un dossier vers les
outils existants sans remplacer le flux de travail : plan imprimable, liste de matériel et
instantané de scène relisible.

---

## 1. Contrats

| Format | Producteur | Rôle |
|---|---|---|
| PDF | `ScenoLayoutExport::WriteDossierPdf` | plan des feuilles, viewports, cartouches et légende |
| CSV matériel | `ScenoLayoutExport::WriteCsvEquipment` | quantités par type, puissance, poids, dimensions, inventaire |
| CSV patch | `ScenoLayoutExport::WriteCsvPatch` | une ligne par fixture avec univers, adresse, footprint et calque |
| CSV câblage | `ScenoLayoutExport::WriteCsvCabling` | câbles, connecteurs, longueurs et notes |
| Planche d'étiquettes | `ScenoLayoutExport::WriteLabelSheetPdf` | repère et extrémités de chaque câble, A4, deux exemplaires par câble |
| JSON scène | `ScenoSceneJson::WriteFile` | format canonique versionné, relisible par l'application |

Les CSV sont écrits en UTF-8 avec BOM, avec un séparateur configurable (`;` par défaut). Les
cellules contenant le séparateur, un guillemet ou un retour ligne sont échappées.

## 2. JSON de scène

Format `sceno.scene`, version **1** :

```json
{
  "format": "sceno.scene",
  "version": 1,
  "exported_at": "2026-12-03T...",
  "project": { "id": "...", "name": "...", "schema_version": 11 },
  "layers": [ ... ],
  "fixture_types": [ ... ],
  "fixtures": [ ... ],
  "circuits": [ ... ],
  "cables": [ ... ]
}
```

Le JSON contient les positions en centimètres, rotations en degrés, patch DMX, circuit,
métadonnées de fixture, dimensions/puissance des types, circuits électriques et câbles. Le blob
GDTF n'est **pas** inclus : un export doit rester lisible et diffusable, pas devenir une archive
binaire.

`ScenoSceneJson::FromJson` vérifie le format, la version et les champs obligatoires, puis
reconstruit `FScenoSceneSnapshot`. `WriteFile` écrit via un fichier temporaire puis renomme : un
export interrompu ne remplace jamais le précédent. `ReadFile` relit le même contrat.

**L'import dans SQLite n'est pas réalisé en T6** : le JSON est un format d'échange et de contrôle,
pas encore une restauration de base. C'est volontairement hors du périmètre « pas d'import
bidirectionnel ».

## 3. PDF

Le PDF reprend le `FScenoSheetDocument` du Layout : une page par feuille, cadres, viewports,
cartouches et légende. Si le document ne contient aucune feuille, l'export crée une feuille A3
paysage avec un cartouche et une vue générale à l'échelle 1:50.

La vue générale est construite par `FScenoDrawing` depuis la base : fixtures, symboles, étiquettes
et câbles. Les viewports existants utilisent cette vue par défaut ; les cartouches sont remplis
depuis le projet (`ScenoLayoutExport::FillTitleBlock`).

Le texte PDF reste limité au jeu ASCII du writer existant : les caractères accentués sont
remplacés par `?`. C'est une limite connue du rendu basique, pas une erreur d'encodage des CSV
ou du JSON.

## 4. UI

Nouvel onglet **Export** :

- dossier de sortie éditable, avec bouton **Ouvrir** ;
- cases **PDF plan**, **JSON scène**, **CSV matériel**, **CSV patch**, **CSV câblage**,
  **Planche d'étiquettes** ;
- réglages de la planche, actifs quand la case est cochée : **exemplaires par câble** (1 à 4),
  **format papier** (A4 à A0) et **traits de coupe**. Les noms du combo et les enums exportés
  viennent de la même liste, `ScenoLabelSheet::PaperChoices()` : un format ajouté là apparaît
  dans le panneau et sort en PDF sans autre retouche ;
- séparateur CSV (le premier caractère saisi est utilisé) ;
- bouton **Exporter** ;
- résultat détaillé : fichiers écrits, erreurs éventuelles, avertissements et dossier cible.

Les fichiers sont nommés `plan.pdf`, `scene.json`, `materiel.csv`, `patch.csv`, `cablage.csv` et
`etiquettes.pdf`. Un projet sans câble étiqueté ne fait pas échouer l'export : la planche est
signalée en avertissement, avec le motif (« aucun câble étiqueté à imprimer »). Sans réglage
touché, la planche sort en A4, deux exemplaires par câble, traits de coupe actifs.

## 5. Vérifications

| Contrôle | Résultat |
|---|---|
| Build éditeur | exit 0 |
| Build Game | exit 0 |
| `Sceno.Export.Json` | réussi : snapshot, aller-retour JSON, champs, fichier, version inconnue refusée |
| `Sceno.Layout.Csv.Exports` | réussi : patch, inventaire, câblage, matériel agrégé, BOM, séparateur |
| `Sceno.Workspace.Export` | réussi : 6 fichiers sur un chemin complet, planche A3 1 exemplaire sans traits de coupe, défauts A4 2 exemplaires avec traits, projet sans repère averti sans échec, dossier occupé par un fichier refusé |
| Liste des papiers | `Sceno.Layout.Labels.Sheet` : 5 formats, A4 en tête, A0 en dernier, enums et noms distincts, largeurs croissantes |
| Preuve `-ScenoProofExport` | `Saved/Screenshots/export-settings.png` (1240 × 822) : section Export ouverte, ligne de réglages lisible (2 exemplaires, A4, traits de coupe) et contrôles inactifs tant que la case est décochée |
| Tests PDF existants | `Sceno.Layout.Pdf.*`, `Sceno.Layout.TitleBlock.Database`, `Sceno.Layout.Legend.Automatic` |
| Suite `Sceno` | **191 tests**, 0 échec |

**Preuve à l'écran.** `UnrealEditor.exe ScenoSuite.uproject -ScenoProofExport -windowed -log` ouvre
la fenêtre ScenoSuite sur la section Export, attend que Slate ait calculé la mise en page, écrit
`Saved/Screenshots/export-settings.png` puis ferme la fenêtre. La capture passe par
`FSlateApplication::TakeScreenshot` sur le widget de la fenêtre : aucun clic, aucun handle de
bureau. C'est une image de contrôle, pas une assertion : une régression visuelle ne la fait pas
échouer.

## 6. Limites

- **Pas de DWG/DXF** : hors périmètre du premier lot.
- **Pas d'import bidirectionnel** : le JSON est relu en mémoire, pas réinjecté dans une base.
- **Une vue PDF par défaut** : chaque viewport du document réutilise la vue générale 1:50 ; il
  n'y a pas encore de sélection viewport -> vue personnalisée dans cet onglet.
- **Pas de PDF photoréaliste** : traits, symboles et textes uniquement, avec les limites du
  writer ASCII existant.
- **Widgets non cliqués** : aucun test ne clique la case ni les réglages de la planche. C'est la
  demande construite par l'onglet et `ScenoWorkspaceExport::Run` qui sont couverts
  (`Sceno.Workspace.Export`), et `-ScenoProofExport` n'en donne qu'une image ; la géométrie
  Slate et la valeur des contrôles ne sont pas vérifiées.
- **Pas de mise en page automatique des feuilles** : le PDF suit le document du Layout ; seule
  la feuille A3 de secours est créée quand le document est vide.
- **Pas de téléchargement cloud** : les fichiers restent dans le dossier choisi.
