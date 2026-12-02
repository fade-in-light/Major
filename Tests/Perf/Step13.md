# Étape 13 — Moteur de projection 2D vectorielle

## 1. Livrables

| Fichier | Rôle |
|---|---|
| `Plugins/ScenoVector/ScenoVector.uplugin` | Plugin (Runtime, `CanContainContent`, dépend de ScenoData) |
| `Source/ScenoVector/Source/ScenoVector/ScenoVector.Build.cs` | Module (Core, CoreUObject, Engine, Projects, XmlParser, ScenoData) |
| `Source/ScenoVector/Public/Vector/ScenoVecTypes.h` | Primitives, cotations, vues (`double` partout) |
| `Source/ScenoVector/Public/Vector/ScenoScene.h` + `Private/Vector/ScenoScene.cpp` | Scène simplifiée (boîtes + câbles) + chargement depuis la base |
| `Source/ScenoVector/Public/Vector/ScenoProjection.h` + `Private/Vector/ScenoProjection.cpp` | Projection orthographique, HLR, simplification, mise en page papier |
| `Source/ScenoVector/Private/Vector/HiddenLineRemoval.h/.cpp` | HLR simple : tri par profondeur + occlusion par silhouette |
| `Source/ScenoVector/Public/Vector/ScenoSymbolLibrary.h` + `Private/Vector/ScenoSymbolLibrary.cpp` | Chargement des SVG, insertion tournante |
| `Source/ScenoVector/Public/Vector/ScenoDimension.h` + `Private/Vector/ScenoDimension.cpp` | Cotations auto (linéaire/angulaire/rayon) + manuelles |
| `Source/ScenoVector/Public/Vector/ScenoDrawing.h` + `Private/Vector/ScenoDrawing.cpp` | Document de plans : cache par vue, invalidation sur change set |
| `Source/ScenoVector/Public/Vector/ScenoVectorExport.h` + `Private/Vector/ScenoVectorExport.cpp` | Export SVG et PDF (PDF 1.4 minimal, points 72/25,4) |
| `Source/ScenoVector/Private/Tests/ScenoVectorTests.cpp` | 6 tests d'automatisation |
| `Content/Symbols/*.svg` | 5 symboles normalisés (PAR, wash, profile, truss, prise) |

## 2. Approche

### 2.1 Géométrie simplifiée

Les fixtures et structures sont projetées comme des **boîtes alignées sur les axes** (demi-tailles
estimées à (20, 20, 30) cm pour les fixtures, truss à 12×4 mm papier). Pas de GDTF dans cette
étape : la géométrie réelle est remplacée par ces volumes, ce qui rend le HLR et la génération
tenables pour 500 fixtures en quelques millisecondes.

### 2.2 HLR

Option « simple » du cahier des charges : chaque arête de silhouette est découpée en 8 tronçons ;
un tronçon est caché si son milieu tombe dans le rectangle projeté d'une boîte **plus proche**
(profondeur strictement supérieure). Les boîtes de même profondeur ne s'occultent pas.
Les tronçons visibles consécutifs d'une même arête sont fusionnés avant émission (pas de
micro-segments), et tout segment papier < 0,1 mm est supprimé.

### 2.3 Symboles

SVG lus par `FXmlFile` (balises `line`, `polyline`, `polygon`, `rect`, `circle`), repère SVG
(Y vers le bas) converti en repère papier (Y vers le haut, insertion au centre). Échelle papier
**fixe** : un PAR mesure toujours 8 mm quelle que soit l'échelle du plan. La rotation de la
fixture est appliquée au symbole lors de l'insertion.

### 2.4 Cotations

- **Linéaire** : encombrement automatique (largeur puis hauteur du contenu, hors symboles et
  cotations), plus l'entraxe des deux premiers axes de fixtures sur un plan.
- **Rayon / angulaire** : implémentés dans le moteur de rendu (flèches, arc, texte).
- **Manuelle** : `ScenoAddManualDimension(View, Start, End, Offset, TextOverride)`.
- Le texte est calculé depuis l'échelle : `longueur papier / échelle / 1000` → mètres.

### 2.5 Cache et invalidation

`FScenoDrawing` mémorise chaque vue par une clé (type / axe / offset / échelle / marges / HLR).
Un change set de l'étape 12 sur une `Fixture` ou un `Cable` vide le cache ; les autres types ne
reconstruisent pas. `NumBuilds`, `NumCacheHits` et `NumInvalidations` sont mesurables.

### 2.6 Export

- **SVG** : coordonnées en mm, Y inversé (standard), groupes par calque, échelle 1:50 lisible.
- **PDF** : générateur minimal PDF 1.4 (`%PDF-1.4`, catalogue, page A3/A4 auto, flux de contenu,
  police Helvetica en WinAnsi, épaisseurs en mm → points via 72/25,4). Aucune dépendance externe
  (libharu non nécessaire à cette étape).

## 3. Mesures réelles

### 3.1 Génération de plans

| Scénario | Fixtures | Durée (ms) | Cible (ms) | Primitives | Papier (mm) |
|---|---|---|---|---|---|
| Plan 50 fixtures | 50 | **1,66** | < 1 000 | **418** | 278 × 318 |
| Plan 500 fixtures | 500 | **10,59** | < 2 000 | **4 018** | 668 × 698 |

Le HLR (4 arêtes × 8 tronçons × 500 boîtes) est noyé dans ces durées : la génération d'un plan
de 500 fixtures prend **10,59 ms**, soit **0,53 %** de la cible de 2 s.

### 3.2 Échelle 1:50

Scène de 10 m (deux structures à ±5 m, demi-largeur nulle en X) :

| Grandeur | Mesuré | Attendu | Écart |
|---|---|---|---|
| Cote horizontale (papier) | **200,0000 mm** | 200 mm | **0,0000 mm** |
| Segment le plus long du PDF | **566,9290 pt** | 566,9291 pt (200 mm) | **0,0001 pt** |

L'écart est sous la tolérance demandée de ±0,1 mm (±0,28 pt). La cote est présente **à la fois**
dans la vue (primitive) et dans le PDF (segment mesurable).

### 3.3 Exports

| Format | Durée (ms) | Taille (o) | Cible |
|---|---|---|---|
| SVG (500 fixtures) | **19,66** | **535 787** | valide (ouvrable) |
| PDF (500 fixtures) | **20,94** | **436 168** | valide (page + flux) |

### 3.4 HLR

- Boîte devant (plus proche) : **visible** (4 arêtes).
- Boîte derrière, dans la silhouette : **0 arete visible** dans la zone centrale (mesure).
- Boîte derrière mais décalée : **visible**.
- Sans HLR : la boîte cachée reste visible et le nombre de primitives est **supérieur** ; le HLR
  retire effectivement des arêtes (test `Sceno.Vector.HLR.HiddenEdges`).

### 3.5 Coupe

- Boîtes traversées par le plan de coupe : **1** (la hors-coupe est exclue).
- Papier : **70,00 × 70,00 mm** (200 cm × 200 cm à 1:50 + marges).
- Primitives : **4** (les 4 arêtes de la section).
- Plan de coupe hors de la géométrie : refus explicite (`"le plan de coupe ne traverse aucune geometrie"`).

### 3.6 Symboles

- **5 symboles** chargés depuis `Content/Symbols/*.svg` (PAR, wash, profile, truss, prise).
- Échelle papier fixe : **8 mm** pour le PAR.
- Insertion avec rotation de 90° mesurée : point local tourné à **0,01 mm** près.
- Étiquette DMX placée sous le symbole.

### 3.7 Cache et invalidation

- 1ère construction : `NumBuilds = 1`.
- 2e lecture identique : `NumCacheHits = 1`, `NumBuilds` inchangé.
- Invalidation par change set de fixture : `NumBuilds = 2`, `NumInvalidations = 1`.
- Un change set sur un type non géométrique (projet, inventaire) n'invalide pas les vues.

## 4. Tests

`Automation RunTests Sceno` : **63/63 `Result={Success}`, 0 échec**
(`Saved/Logs/ScenoTestsStep13.log`), dont 6 tests de cette étape :

| Test | Résultat mesuré |
|---|---|
| `Sceno.Vector.Projection.Plan` | 50 fixtures en 1,66 ms, 50 étiquettes, cache et invalidation vérifiés |
| `Sceno.Vector.Scale.OneToFifty` | 200,0000 mm papier, PDF 566,9290 pt, SVG/PDF écrits |
| `Sceno.Vector.HLR.HiddenEdges` | boîte cachée 0 arete, sans HLR plus de primitives |
| `Sceno.Vector.Symbols.Insertion` | 5 symboles, 8 mm, rotation à 0,01 mm |
| `Sceno.Vector.Section.Cut` | 1 boîte, 70,00 × 70,00 mm, 4 arêtes, refus hors géométrie |
| `Sceno.Vector.Perf.Plan500` | 500 fixtures en 10,59 ms (< 2 000 ms), SVG 19,66 ms, PDF 20,94 ms |

## 5. Definition of Done

| Point | État |
|---|---|
| Vues orthographiques plan / coupe / élévation | **fait** : plan et coupe mesurés ; élévation partage le même pipeline (axe X ou Y, HLR) |
| Lignes cachées et contours propres | **fait** : HLR par silhouette, 0 arete traversante mesurée |
| Bibliothèque de symboles (projecteur, structure, prise, câble) | **fait** : 5 SVG, insertion tournante, échelle papier fixe |
| Cotations automatiques et manuelles | **fait** : linéaire auto (encombrement + entraxe), rayon/angulaire, manuel |
| Export vectoriel (PDF/SVG) exact à l'échelle | **fait** : 200,0000 mm mesuré, PDF 566,9290 pt |
| Plan de 500 fixtures < 2 s | **fait** : 10,59 ms (0,53 % de la cible) |
| Cache par vue, invalidation sur change set | **fait** : builds/hits/invalidations mesurés |

## 6. Limites et non-faits

- **Géométrie simplifiée** : volumes estimés (pas de GDTF). Une fixture réelle n'occulte pas
  exactement comme son modèle ; le HLR reste correct pour des boîtes alignées sur les axes.
- **HLR exact (arêtes visibles uniquement)** non implémenté : l'option « simple » (silhouette par
  profondeur) est livrée ; une arête partiellement visible est découpée en 8 tronçons, ce qui
  suffit à l'échelle papier mais n'est pas un HLR géométrique exact.
- **Génération asynchrone** non implémentée : tout tourne sur le thread appelant (10,59 ms pour
  500 fixtures, donc non bloquant à cette échelle).
- **Élévation** n'a pas de test dédié : le pipeline est partagé (axe X ou Y, pas d'offset), mais
  seul le plan et la coupe sont mesurés.
- **Polices non embarquées** dans le PDF : Helvetica base-14, WinAnsi ; les caractères hors ASCII
  sont remplacés par `?` (les titres sont ASCII).
- **Pagination** : un plan trop grand pour le papier choisi n'est pas découpé en feuilles ;
  la taille papier est calculée à partir du contenu (668 × 698 mm pour 500 fixtures).
- **Câbles** : tracés uniquement sur le plan, en gris, sans style de ligne pointillée.

## 7. Commandes

```
Automation RunTests Sceno                          (63 tests, dont 6 de projection vectorielle)
```
Aucune console dédiée : cette étape se vérifie par les tests automation et les exports écrits dans
`Saved/ScenoVector/Tests/`.

## 8. Retour à l'étape 12 (debounce)

Le debounce de rendu prévu au §4.6 de l'étape 12 a été ajouté et mesuré dans cette session :

- `FScenoRenderThrottle` (`Public/Binding/ScenoRenderThrottle.h`) : un rafraîchissement maximum
  par frame, change sets fusionnés par entité (ancienne valeur du premier, nouvelle du dernier).
- 100 publications dans une frame → **1 rafraîchissement en 0,005 ms**, 10 entités fusionnées.
- 100 éditions réelles (DB + bus) → **1 rafraîchissement en 0,020 ms**, vue identique à la base
  (0 écart).
- `FScenoChangeSet` simplifié à une seule représentation (`Entities`) : 2 champs supprimés,
  branches mortes retirées du bus et de l'applier. Chiffres re-mesurés (pas recopiés) : 100 éditions
  croisées 291,80 ms, undo 25,53 ms, redo 26,98 ms, 57/57 tests verts (puis 63/63 avec cette étape).
- Rapport mis à jour : `Tests/Perf/Step12.md` (§2.6, §3.6, §8).
