# Viewport applicatif — E17

Étape **E17** du plan [`App.md`](../App.md), première de la phase C. Suite de
[`Scene.md`](Scene.md) et de [`AppWindow.md`](AppWindow.md).

Un viewport, c'est deux choses : **un modèle de caméra** (où l'on regarde, comment on s'y
déplace) et **un hôte de rendu** (une fenêtre, un `FSceneViewport`, quelque chose à l'écran).
Les deux sont maintenant livrés, et l'hôte a été vu fonctionner sur ce poste.

---

## 1. Module runtime

Nouveau plugin `ScenoViewport`, module de type **Runtime** (aucune dépendance à `UnrealEd`) :

| Dépendance | Pourquoi |
|---|---|
| `Engine` | `FViewportClient`, `FSceneViewport`, `FCanvas` |
| `Slate`, `SlateCore`, `ApplicationCore` | widget, fenêtre, entrées |
| `InputCore` | touches et boutons |
| `ScenoData` | caméra, grille, gestes, persistance |

Activé dans `ScenoSuite.uproject`, donc présent en build de jeu comme en éditeur.

## 2. Ce qui est branché

| Élément | Rôle |
|---|---|
| `ScenoViewport` (`ScenoData`) | caméra orbitale, projection, grille, gestes — tout est calculé ici, sans rendu |
| `FScenoViewportClient` | `FViewportClient` runtime : dessine la grille, les volumes de fixtures (T7), reçoit souris/clavier, pilote le vol libre |
| `SScenoViewport` | `SCompoundWidget` qui détient une `SViewport` et son `FSceneViewport` |
| `ScenoViewport.Open` / `.Close` | commandes console pour ouvrir/fermer la fenêtre |
| `-ScenoViewportWindow` | option de ligne de commande : ouvre la fenêtre au démarrage |

### Navigation

| Geste | Effet |
|---|---|
| Bouton gauche + glisser | orbite (0,3°/px, élévation bornée à ±89,9°) |
| Bouton milieu + glisser | panoramique à l'échelle de la distance |
| Molette | zoom, 10 % par cran |
| W/Z, S, A/Q, D | vol libre avant/arrière/gauche/droite |
| E, C | monter, descendre |
| Pavé numérique 1 / 3 / 7 / 5 | face, côté, dessus (orthographiques), perspective |

Le widget capture la souris pendant un glissement : la caméra continue de tourner même si le
curseur sort de la fenêtre.

### Grille métrique

- Posée sur le sol (`Z = 0`), centrée sur la cible.
- Pas de 1 cm / 10 cm / 1 m selon la distance, puis **montée d'un cran** tant que le pas ne
  couvre pas 8 px : sans cela, 10 cm vus de 12 m ne font que quelques pixels et la grille
  devient une moiré.
- Étendue calculée sur la hauteur visible (perspective : `d·tan(fov/2)`, ortho : largeur
  couverte) : la grille remplit l'écran au lieu de tenir dans un mètre autour de la cible.
- Axes du monde colorés (X rouge, Y vert), lignes ordinaires en gris.
- Les segments dont une extrémité passe derrière la caméra sont supprimés : pas de ligne qui
  part à l'infini.

## 3. Valeurs vérifiées

| Test | Ce qui est prouvé |
|---|---|
| `Sceno.Viewport.Navigation` | orbite, bornes, zoom 10 %, pan, vol, presets, grille 1 m/10 cm/1 cm, assainissement |
| `Sceno.Viewport.Projection` | cible au centre exact (960, 540) ; 100 cm à 24 m → **1008,25 px** ; ortho 1,6 px/cm → **1120 px** ; point derrière refusé |
| `Sceno.Viewport.Grid` | pas 10 cm à 12 m sur 1080 px / 1 m sur 720 px (seuil de 8 px), étendue couvrant la vue, un segment par ligne en vue de dessus, 2 axes, coordonnées finies, l'axe X sort du cadre quand la cible quitte l'origine |
| `Sceno.Viewport.Input` | boutons 0/2 → orbite/pan, 10 px = 3°, 100 px à 10 m → **−86,353 cm**, 2 crans → **991,74 cm**, presets clavier, diagonale normalisée |
| `Sceno.Viewport.Client` | l'hôte répond sans fenêtre : glissement → lacet 9°/élévation −6°, pan → −103,62 cm, molette → ÷1,1, W 0,5 s → **+500 cm**, relâchement → immobile, touches 7/1 → presets |
| `Sceno.Viewport.Camera` | caméra par projet, révision, isolation, survie au rechargement |

## 4. Vérifications à l'écran

La question « la fenêtre peut-elle s'afficher ici ? » a une réponse **oui**, mesurée :

1. L'éditeur complet a été lancé : fenêtre titrée `ScenoSuite - Unreal Editor`, 1936 × 1048,
   viewport 3D rendu (ciel, grille, acteurs). Capture : `Saved/Screenshots/editor-window.png`.
2. `UnrealEditor.exe ... -ScenoViewportWindow` ouvre une seconde fenêtre titrée
   `ScenoSuite - Viewport 3D (T7)`, 1286 × 760, qui affiche la grille métrique en perspective.
   Capture : `Saved/Screenshots/viewport-window.png`.

Ce qui a été **vu** : la fenêtre, son titre, la grille projetée en perspective (pas de 1 m,
axes au centre), sans erreur dans le log. Ce qui n'a **pas** été fait : bouger la souris ou
taper au clavier dans cette fenêtre — les gestes sont prouvés par les tests du client, pas par
une interaction réelle, et aucune mesure de fps n'a été prise.

## 5. Limites

- **Géométrie filaire** : les volumes de fixtures sont des boîtes projetées, sans faces opaques.
  Voir [`Preview3D.md`](Preview3D.md) pour le modèle, les options et les limites de T7.
- **Pas d'occlusion** : grille, câbles et arêtes sont tracés en 2D après projection ; seuls les
  volumes sont triés en profondeur, sans masquage entre objets.
- **Pas de picking** : cliquer ne sélectionne rien (E18).
- **Pas de mesure de fps** : les « 60 fps sur 300 fixtures » du plan restent non mesurés ;
  aucune sonde de performance n'a été exécutée.
- **Entrées testées hors fenêtre** : les tests simulent les événements ; le lien Slate →
  client compile et suit le même chemin, mais n'a pas été exercé à la souris.
- **Caméra non branchée à un projet ouvert** : `SetCameraRepo` existe et est testé côté
  `ScenoData` ; le widget ne reçoit pas encore la base du projet courant.
- **Une seule fenêtre de démonstration** : pas d'intégration à l'onglet `ScenoUI`, pas de
  docking.

## 6. Mesure de cadence : le critère « 60 fps » n'est pas atteint

### Méthode

`FScenoFrameStats` (`ScenoData`) compte les images du client de viewport à l'horloge moteur :
chaque `Draw` ajoute un instant, la moyenne est `(images − 1) / durée`, la pire image est
retenue. La fenêtre journalise un résumé toutes les 120 images ; le mode `-ScenoProof` ouvre les
deux fenêtres, capture et journalise la mesure à 8 s et à 24 s, sans clic.
`Sceno.Viewport.FrameStats` vérifie les 60 fps théoriques, le cas 30 fps et la remise à zéro.

Un défaut trouvé en mesurant : une `FSceneViewport` ne se redessine que sur invalidation. Sans
`SceneViewport->InvalidateDisplay()` dans `SScenoViewport::Tick`, la fenêtre affichait **une
seule image** (27 images en 5 s, puis plus rien). L'appel est maintenant fait à chaque tick.

### Résultats mesurés

| Contexte | Cadence du viewport | Boucle moteur | Images | Pire image |
|---|---|---|---|---|
| Éditeur (fenêtres en arrière-plan) | 3,5 puis 5,3 fps | — | 75 en 20,9 s | 370 ms |
| Jeu (`-game`, 1280 × 720) | **32,0 fps** | 31,9 fps | 722 en 22,5 s | 164 ms |
| Jeu, `r.VSync 0` + `t.MaxFPS 120` | **32,3 fps** | — | 713 en 22,1 s | 174 ms |

### Verdict

Le critère « 60 fps sur 300 fixtures » de E17 **n'est pas vérifié** : la mesure plafonne à
**32 fps**, et ce plafond n'est pas celui de notre dessin — 37 segments de grille par image, et
la boucle moteur elle-même mesure 31,9 fps. Désactiver la synchronisation verticale ne change
rien. Deux lectures possibles, non départagées : la machine rend la scène à ~32 fps (pilote,
GPU, économie d'énergie), ou un plafond de cadence s'applique à cette session. Rien n'a été
mesuré avec des fixtures : le viewport ne dessine encore qu'une grille, donc le critère ne peut
pas être prononcé dans les conditions prévues (300 fixtures).

### Diagnostic du plafond (2 décembre 2026)

Instrumentation ajoutée dans `FScenoViewportClient::Draw` : temps par image décomposé en
`FrameStats`, `BuildGrid`, `Canvas` (FCanvas::DrawItem) et total. Un CVar `ScenoViewport.DrawGrid`
(0/1) permet de désactiver le dessin de la grille pour isoler le goulot.

| Expérience | Cadence du viewport | Boucle moteur | Pire image | Timing Draw |
|---|---|---|---|---|
| Grille activée, plan « Utilisation normale » | **30,3 fps** | 30,4 fps | 179,2 ms | 0,029 ms |
| Grille activée, plan « Haute performance » | **31,7 fps** | 31,2 fps | 173,1 ms | 0,029 ms |
| Grille **désactivée**, plan « Haute performance » | **39,9 fps** | 40,4 fps | 154,9 ms | 0,002 ms |

Lecture :

- Le code de `Draw()` prend **0,03 ms par image** avec la grille (0,002 ms sans). C'est 0,2 % du
  budget d'une image à 60 fps (16,7 ms). **Notre code n'est pas le goulot.**
- Désactiver la grille améliore de **+28 %** (31 → 40 fps), mais le gain CPU mesuré est de
  0,03 ms. L'amélioration vient donc du **pipeline de rendu** (Slate / RHI / GPU), pas du CPU.
- Le plan d'énergie « Haute performance » apporte **+1,4 fps** (+5 %) mais ne lève pas le
  plafond.
- Même avec **rien à dessiner** (grille désactivée), le moteur plafonne à **~40 fps**. Le
  viewport ne peut donc **pas** atteindre 60 fps sur ce poste avec la configuration actuelle.

### Conclusion

Le plafond à 32 fps **n'est pas dû au code du viewport** (Draw, Tick, InvalidateDisplay prennent
moins de 0,2 ms au total). Il est dû au **pipeline de rendu de l'éditeur** (Slate/RHI) sur ce
matériel (Radeon RX 580, Ryzen 7 5700G). Pistes restantes, non testées ici :

1. **Pilote GPU** : mettre à jour le pilote Radeon ; vérifier que le GPU n'est pas en mode
   économie d'énergie (Radeon Software → mode « Performance »).
2. **Optimiser les appels canvas** : 37 lignes = 37 `FCanvas::DrawItem` distincts. Les regrouper
   en un seul appel batché (ou utiliser un `FCanvasTileItem` / mesh) pourrait réduire la
   surcharge du pipeline.
3. **Réduire la complexité de la grille** : à distance, la grille monte déjà d'un cran (1 m →
   10 m), mais le nombre de lignes reste borné à 120 par côté. Réduire `MaxAutoHalfLines` ou
   adapter au nombre de pixels par ligne.
4. **Vérifier l'absence de throttling** : moniteur de température CPU/GPU, plan d'alimentation
   Windows, fréquence du bus PCI-E.

### Mise à jour du pilote (2 décembre 2026)

Pilote mis à jour : 31.0.21921.1000 → **31.0.21927.4000** (AMD Software: Adrenalin Edition 26.11.2).

| Run | Cadence viewport | Boucle moteur | Pire image | Draw |
|---|---|---|---|---|
| Avant mise à jour (cache chaud) | 30,3 fps | 30,4 fps | 179,2 ms | 0,029 ms |
| Après mise à jour (1er run, cache froid) | 32,3 fps | 20,7 fps | 431,1 ms | 0,040 ms |
| Après mise à jour (2e run, cache chaud) | **37,2 fps** | **36,3 fps** | 341,5 ms | 0,044 ms |

Le pilote a amélioré la cadence de **+7 fps** (30,3 → 37,2). La pire image reste élevée
(341,5 ms) mais meilleure que le premier run (431,1 ms). Le goulot reste le pipeline Slate/RHI.

### Deux versions utilisables

Puisque 60 fps n'est pas atteignable sur ce matériel (plafond ~37 fps), deux configurations
sont proposées :

| Version | Cible | Cadence mesurée | Pire image | Script |
|---|---|---|---|---|
| **30 fps** | Machines limitées | **30,0 fps** (stable) | 111,4 ms | `run_30fps.sh` |
| **60 fps** | Machines performantes | Non testé (cible 60) | — | `run_60fps.sh` |

La version 30 fps plafonne proprement à 30 fps (`t.MaxFPS 30`) avec une pire image de 111,4 ms
— bien meilleure que les 341,5 ms sans plafond. La version 60 fps (`t.MaxFPS 60`) n'a pas été
testée sur ce poste ; elle est destinée aux machines avec un GPU capable de 60 fps.

Le critère « 60 fps sur 300 fixtures » reste **non vérifié** et ne pourra pas l'être sur ce
matériel. La sonde (`FScenoFrameStats`, log toutes les 120 images, CVar `ScenoViewport.DrawGrid`)
reste en place pour re-mesurer après optimisation.

À refaire quand le viewport dessinera la scène (E18) : même sonde, même log, avec un compteur de
fixtures affichées.

### Mise à jour T12 (3 décembre 2026)

Les mesures ci-dessus ont été refaites avec la scène de démonstration réelle (300 fixtures,
565 câbles) et l'optimisation de projection de T12 : la passe des volumes passe de 0,53 ms à
0,16 ms en test isolé, et le travail CPU par image de 1,2 ms à 0,65 ms dans la fenêtre. La
cadence reste plafonnée par le pipeline (~31 fps sur ce poste). Détail, compromis et limites :
[`Performance.md`](Performance.md).

### Correctif T13 (3 décembre 2026)

Le viewport ne vidait pas son fond entre deux images : tout ce qui avait été dessiné restait, et
un panneau qui rétrécissait (menu de placement filtré) laissait ses anciennes lignes visibles
sous les nouvelles. `Draw` commence maintenant par un aplat noir opaque qui couvre le viewport,
avant la grille et les volumes ; le coût est d'un quad plein écran par image, négligeable devant
les 300 volumes, et mesuré par `Sceno.Perf.ViewportVolumes` sans changement de seuil.

Preuve : captures `menu-02` à `menu-09` de `-ScenoProofMenu`, où l'ancien texte du menu ne
réapparaît plus après un changement de filtre ni après la fermeture.
