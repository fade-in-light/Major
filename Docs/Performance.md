# Version 60 fps et profiling — T12

Étape **T12** de [`App2.md`](../App2.md). Cette étape mesure, optimise ce qui peut l'être, et
tranche sur la cible 60 fps. Les mesures de E17 ([`Viewport.md`](Viewport.md#6-mesure-de-cadence--le-critère-60-fps-nest-pas-atteint))
n'avaient jamais été faites avec des fixtures : c'est maintenant chose faite, sur 300 volumes et
565 câbles.

---

## 1. Méthode

Trois mesures, toutes exécutées sur ce poste (Ryzen 7 5700G, Radeon RX 580, UE 5.5) :

| Mesure | Outil | Ce qu'elle isole |
|---|---|---|
| Passe volumes, avant/après | test `Sceno.Perf.ViewportVolumes`, 300 fixtures, 10 passes de chauffe puis 3 séries de 120 passes (meilleure retenue) | le code de projection, hors GPU et hors `FCanvas` |
| Fenêtre réelle | `run_60fps.sh` (`-game -ScenoProof`, 1280 × 720, `t.MaxFPS 60`) | la cadence réelle, grille + volumes + câbles + libellés |
| Découpage par image | log `[ScenoViewport] … timing:` toutes les 120 images | `BuildGrid`, `Volumes`, `Canvas`, `Total` |

La scène de démonstration (`-ScenoProof`) construit **300 fixtures** et **565 câbles** ; 260
volumes et 485 câbles sont effectivement dessinés à l'écran.

## 2. Ce qui coûtait cher

`ScenoViewport::ProjectToScreen` reconstruisait la **matrice de vue à chaque point** (trigonométrie
du lacet et de l'élévation, translation, inversion). Pour 300 volumes à 8 coins, cela faisait
**2400 constructions de matrice par image**, plus 970 projections de câbles et 260 marqueurs. Le
reste du coût venait des allocations par fixture : une boîte (`TArray` de 8 coins), deux tableaux
de projection, une copie de structure avec son libellé, puis un tri de ces structures.

## 3. Ce qui a été changé

| Changement | Effet |
|---|---|
| `ScenoViewport::FScenoScreenProjector` | matrice de vue, focale et pixels/cm calculés **une fois par image** ; `ProjectToScreen` devient un projecteur à un point (résultat identique) |
| `FScenoPreviewBatch` | lot réutilisé : coins projetés dans des tableaux plats, horodatage d'ordre par indices, aucune allocation après la première image |
| Client de viewport | la grille, les guides, les câbles, les marqueurs et les volumes utilisent un seul projecteur par image |

Aucune géométrie, aucun seuil, aucune couleur n'a changé : le lot projette exactement les mêmes
coins que `MakeBox` + `ProjectBox` (test de parité à 1e-6).

## 4. Résultats mesurés

### Passe volumes (test `Sceno.Perf.ViewportVolumes`, même processus)

| Chemin | 300 fixtures | Rapport |
|---|---|---|
| Précédent (une boîte et deux tableaux par fixture) | **0,502 – 0,532 ms** | — |
| Lot avec projecteur précalculé | **0,156 – 0,158 ms** | **×3,17 – 3,42** |

Sans le projecteur, le lot seul donnait 0,501 ms (×1,16) : l'essentiel du gain vient bien de la
matrice de vue, pas du tri.

### Fenêtre réelle (300 fixtures, 565 câbles, 1280 × 722)

| Mesure | Avant | Après |
|---|---|---|
| Cadence à 8 s | 29,8 fps | 33,8 fps |
| Cadence à 24 s | 29,9 fps | **31,1 fps** |
| Pire image | 177,0 ms | 176,2 ms |
| `BuildGrid` | 0,019 ms | 0,019 ms |
| `Volumes` | 0,79 – 1,05 ms | **0,43 – 0,61 ms** |
| `Canvas` (tout le dessin) | 1,05 – 1,37 ms | 0,57 – 0,80 ms |
| `Total` de notre code | 1,07 – 1,39 ms | **0,59 – 0,83 ms** |

Le travail CPU de notre code passe de **~1,2 ms à ~0,65 ms par image** (−46 %). La cadence gagne
~1 fps, ce qui reste dans le bruit d'une mesure plafonnée par le pipeline.

## 5. Verdict sur la cible 60 fps

**Non atteinte, et pas atteignable sur ce poste.** À 31 fps, une image dure 32,2 ms : notre code
en occupe **0,65 ms (2 %)**. Même en le ramenant à zéro, il resterait ~31,5 ms de pipeline
Slate/RHI/GPU. Le plafond observé en E17 (~37 fps, grille désactivée) est confirmé : à 300
fixtures, `Total` reste sous 1 ms alors que la boucle moteur mesure 31,5 fps.

Deux variantes restent proposées :

| Version | Cible | Cadence mesurée (300 fixtures) | Script |
|---|---|---|---|
| **30 fps** | machines limitées | 30,0 fps stable, pire image 111 ms | `run_30fps.sh` |
| **60 fps** | machines performantes | **31,1 fps** ici (plafond matériel), `t.MaxFPS 60` | `run_60fps.sh` |

La variante 60 fps est désormais **testée** : elle ne bride rien sur ce poste puisque la machine
n'atteint pas 60 fps ; sur un GPU capable de 60 fps, `t.MaxFPS 60` reste le bon réglage.

## 6. Compromis

- **Mémoire par viewport** : le lot garde ses tableaux (300 × 8 coins ≈ 40 Ko). C'est le prix de
  l'absence d'allocation par image, et c'est borné par le nombre de fixtures.
- **Précision** : le projecteur précalcule la matrice en double précision, comme avant ; aucun
  arrondi supplémentaire n'est introduit.
- **Deux chemins de projection** : `ProjectToScreen` (un point, recompose la matrice) reste pour
  les appelants isolés ; les boucles chaudes passent par le projecteur ou le lot. Les deux donnent
  le même résultat, le test de parité le vérifie.
- **Pas de culling** : 260 des 300 volumes restent visibles dans la scène de démonstration ;
  éliminer les volumes hors champ ne changerait rien ici et modifierait le rendu des cas limites.

## 7. Vérifications

| Contrôle | Résultat |
|---|---|
| Build éditeur | exit 0 |
| Build Game | exit 0 |
| `Sceno.Perf.ViewportVolumes` | parité des coins (1e-6), même nombre de volumes visibles, tri du plus loin au plus près, lot sous 2 ms, lot au moins 25 % plus rapide que le chemin précédent, capacité conservée entre images |
| `Sceno.Viewport.*`, `Sceno.Preview3D` | inchangés, aucune régression de navigation, projection ou volume |
| Suite `Sceno` | **186 tests**, 0 échec |
| Fenêtre réelle | 300 fixtures / 565 câbles, 31,1 fps à 24 s, pire image 176,2 ms |

## 8. Robustesse de la mesure

Le test mesure trois séries de 120 passes et retient **la meilleure de chacune** : un pic machine
(compilation, antivirus, autre processus) ne peut qu'ajouter du temps, donc la meilleure série
est la moins bruitée. Le seuil d'amélioration demande **25 %** de gain alors que le lot mesure
plus de trois fois plus rapide : le test ne doit pas échouer parce que la machine est chargée.

## 9. Limites

- **Pas de profilage GPU** : PIX et VTune ne sont pas installés sur ce poste (`aqProf.dll`,
  `VtuneApi.dll`, `WinPixGpuCapturer.dll` absents du chargement). Le plafond est attribué au
  pipeline de rendu par élimination (notre code < 1 ms), pas par une trace GPU.
- **Une seule machine** : les chiffres valent pour ce matériel ; aucune mesure sur un GPU capable
  de 60 fps.
- **Scène de démonstration** : 300 fixtures en grille et 565 câbles, sans salle ni obstacles ;
  une scène réelle plus dense en câbles aura un `Canvas` plus lourd.
- **Libellés désactivés** : la mesure se fait sans étiquettes 3D (`bLabelsVisible = false`), le
  chemin avec libellés ajoute un `FCanvasTextItem` par volume visible.
- **Mesure de test en contexte éditeur** (`-nullrhi`) : elle isole le CPU, elle ne dit rien du
  rendu.
