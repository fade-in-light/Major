# Viewport applicatif — E17

Étape **E17** du plan [`App.md`](../App.md), première de la phase C. Suite de
[`Scene.md`](Scene.md) et de [`AppWindow.md`](AppWindow.md).

Un viewport, c'est deux choses très différentes : **un hôte de rendu** (une fenêtre, un
`FSceneViewport`, une scène affichée) et **un modèle de caméra** (où l'on regarde, comment on s'y
déplace). Cette étape livre le second et documente le premier comme non fait.

---

## 1. Modèle livré

`FScenoViewportCamera` (`Repo/ScenoDataTypes.h`) : cible, lacet, élévation, distance, largeur
orthographique, mode de vue (`wireframe`/`shaded`/`rendered`), bloom, exposition.

Tout est en **centimètres**, sauf les angles. La caméra est un **orbiteur** : elle est placée
derrière la cible à `Distance` le long de l'axe de visée. Conséquence utile — orbite, zoom et
panoramique ne dépendent pas de la position absolue de la scène.

`ScenoViewport` (`Scene/ScenoViewportModel.h`) porte toute la navigation, sans dépendre d'un
moteur de rendu.

| Fonction | Règle |
|---|---|
| `Orbit` | lacet normalisé dans [0, 360), élévation bornée à ±89,9° (un pincement exact rendrait le lacet indéterminé) |
| `Dolly` | un cran de molette = 10 % de distance ; bornes 10 cm .. 1 km ; en ortho la largeur zoome aussi |
| `Pan` | la cible suit la souris ; un pixel vaut `2·d·tan(fov/2)/hauteur` en perspective, `largeur_ortho/largeur_ecran` en ortho |
| `MoveFree` | X avant, Y droite, Z haut, multiplié par `vitesse × dt` |
| `SetPreset` | dessus / face / côté en orthographique, retour en perspective |
| `SetOrtho` | bascule instantanée, largeur calculée pour garder le même cadrage |
| `GridStepCm` | 1 m au-delà de 20 m, 10 cm au-delà de 2 m, 1 cm en deçà |
| `Sanitize` | ramène toute caméra dans ses bornes (lacet infini, distance nulle, NaN) |

## 2. Valeurs vérifiées

`Sceno.Viewport.Navigation` (`ScenoViewportTests.cpp`), FOV 50°, écran 1920 × 1080 :

| Cas | Résultat mesuré |
|---|---|
| Lacet 370° / −10° | **10°** / **350°** |
| Élévation +200° / −400° (cumulés) | **+89,9°** / **−89,9°** |
| Cible (100, 200, 300) à 500 cm, lacet 0 | caméra à **(−400, 200, 300)**, visée **+X** |
| Lacet 90° | visée **+Y** |
| Cible dans l'espace caméra (distance 1200) | **(1200, 0, 0)** — la cible est bien à 1200 cm devant |
| Trois crans de zoom depuis 1200 cm | **901,58 cm** (1200 / 1,1³) |
| Panoramique 100 px à 1000 cm | cible −**86,353 cm** en Y, **+43,177 cm** en Z pour 50 px |
| Panoramique ortho 100 px, largeur 2000 sur 1000 px | **−200 cm** (2 cm/px) |
| Vol libre, 0,5 s à 1000 cm/s | **+500 cm** ; un `dt` nul ne bouge pas |
| Preset dessus | ortho, élévation −89,9°, caméra au-dessus, visée vers le bas |
| Grille à 3000 / 1000 / 100 cm | **1 m / 10 cm / 1 cm** |

## 3. Persistance

Migration **010** : table `viewport_camera`, une ligne par projet, révision incrémentée à chaque
écriture. `FScenoViewportCameraRepo::Save` / `Load` / `LoadOrDefault`.

La caméra **ne passe pas** par un change set ni par l'undo : la déplacer n'est pas une édition du
projet, et annuler un mouvement de caméra serait une surprise, pas un service. C'est la seule
chose de cette étape qui échappe à la règle « une commande = un change set », et c'est
volontaire.

`Sceno.Viewport.Camera` vérifie : absence de caméra pour un projet neuf, défaut appliqué,
enregistrement relu champ par champ, isolation entre deux projets, révision + 1, valeurs hors
bornes ramenées à la lecture, survie à la fermeture/réouverture de la base.

## 4. Vérifications

| Contrôle | Résultat |
|---|---|
| Build éditeur / Game | exit 0 / exit 0 |
| `Sceno.Viewport.Navigation` | réussi (tableau du §2) |
| `Sceno.Viewport.Camera` | réussi : persistance, isolation, révision, assainissement |
| Suite `Sceno` | **149 tests** |

## 5. Ce qui n'est pas fait — l'hôte de rendu

C'est la partie visible de l'étape, et elle n'est **pas** livrée :

- **Aucune fenêtre 3D** : ni `SScenoViewport`, ni `FScenoViewportClient`, ni `FSceneViewport`.
  Rien ne s'affiche, donc les critères « navigation fluide à 60 fps », « grille lisible » et
  « bascule ortho/persp instantanée » sont **non mesurés** — on peut seulement dire que le
  modèle de caméra calcule les bonnes valeurs.
- **Aucune capture, aucune mesure de fps** : la fenêtre de l'app ne s'est jamais affichée sur ce
  poste, donc il n'y a ni preuve visuelle ni sonde de performance.
- **Aucune entrée branchée** : le modèle expose orbite/pan/zoom/vol, mais aucun `FViewportClient`
  ne les appelle ; souris et clavier ne sont pas encore reliés.
- **Aucun rendu** : ni grille dessinée, ni gizmo, ni mode filaire réel. `EScenoViewMode` est une
  donnée enregistrée, pas encore une conséquence sur l'image.
- **Post-process non appliqué** : bloom et exposition sont stockés, pas branchés.
- **`FEditorViewportClient` écarté** : il est éditeur-seulement ; l'hôte devra être un
  `FViewportClient` maison dans un module runtime, ce qui reste le principal coût de
  l'application (risque identifié dans le plan).
- **Pas de caméra par vue de feuille** : une seule caméra par projet ; les vues de dossier (E13)
  gardent leur échelle papier.
