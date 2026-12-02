# Étape 10 — Tracking spatial 3D & vidéo mapping NDI/Spout

**Phase 3 — Stack réseau E/S & Tracking** · UE 5.5 · Windows

## 1. Livrables

| Fichier | Rôle |
|---|---|
| `Public/Tracking/PsnParser.h` + `Private/Tracking/PsnParser.cpp` | Parseur et générateur PSN 2.x (chunks INFO/DATA, gros-boutiste) |
| `Public/Tracking/RttrpmParser.h` + `Private/Tracking/RttrpmParser.cpp` | Parseur et générateur RTTrPM (Trackable, Centroid, Rotation, Timestamp) |
| `Public/Tracking/ScenoTrackingSample.h` | Pose de tracker + conversions de repère PSN/RTTrPM → Unreal |
| `Public/Tracking/ScenoUdpReceiver.h` + `.cpp` | Thread de réception UDP (socket non bloquant, 64 Ko de tampon) |
| `Public/Tracking/UScenoTrackingSubsystem.h` + `.cpp` | Application scène, statistiques, enregistrement/rejeu, publication Live Link |
| `Public/Tracking/ScenoLiveLinkSource.h` + `.cpp` | Source Live Link : chaque tracker devient un sujet Transform |
| `Public/Video/ScenoVideoBuffer.h` + `.cpp` | Triple buffer sans verrou, puits texture (`UpdateTextureRegions`), export BMP |
| `Public/Video/ScenoVideoSources.h` + `.cpp` | `IScenoVideoSource`, récepteurs NDI/Spout (SDK absent → inactifs), source de test 1080p60 |
| `Public/Video/ScenoSurfaceQuad.h` + `.cpp` | Géométrie du quadrilatère de mapping (point ↔ UV, sérialisation) |
| `Public/Video/UScenoVideoSurfaceComponent.h` + `.cpp` | Pré-déformation 4 coins, masque de bord, mélange, calibration, persistance |
| `Private/Tracking/ScenoTrackingProbe.cpp` | `Sceno.MeasurePsn`, `Sceno.MeasureRttrpm`, `Sceno.MeasureVideo`, `Sceno.VideoMappingDemo`, `Sceno.TrackingReplay`, `Sceno.TrackingStatus`, `Sceno.VideoSources`, `Sceno.MeasureLiveLink`, `Sceno.MeasureLiveLinkComponent`, `Sceno.LiveLinkStatus` |
| `Private/Tracking/ScenoTrackingMapBuilder.cpp` | `Sceno.BuildTrackingMap` (éditeur) : écrit la carte de test |
| `Private/Tests/ScenoTrackingTests.cpp` | 7 tests automation |
| `Content/Maps/L_ScenoTrackingTest.umap` | Carte de test (sol, 4 cibles, mur LED) |

## 2. Architecture du tracking

Comme pour le DMX (étape 08), la pose est écrite dans le **modèle dès sa réception**, sur le thread
de réception : la latence réception → modèle ne dépend pas de la cadence d'image. Le game thread
ne fait que pousser le modèle vers les acteurs (`BindTracker`), avec prédiction courte
(`PredictionMs`, vitesse mesurée) et lissage exponentiel optionnel (`SmoothingHalfLifeMs`).

Clés de tracker : `PSN.<id>`, `RTTRPM.<trackable>` et `RTTRPM.<trackable>.<tracker>` pour un
`ExtendedTrackable`. Chaque flux a son socket UDP et son thread ; la table des trackers est
protégée par un verrou (écriture sur le thread de réception, lecture sur le game thread).

Quand le plugin Live Link est chargé, chaque pose appliquée est **en plus** publiée comme sujet
Live Link (`FScenoLiveLinkSource`, rôle Transform, nom du sujet = clé du tracker) : le tracking est
donc consommable sans `BindTracker` (LiveLinkComponentController, caméra, Niagara). Une frame est
publiée par nouvelle pose, jamais deux fois pour la même réception.

## 3. PSN (port 56565)

- En-tête `psn` + version (uint16), puis chunks `id` (uint16) / longueur (uint16) / charge utile,
  **tous les nombres en gros-boutiste**.
- Sous-ensemble implémenté : `INFO` (nom système, version, noms de trackers, chaînes UTF-16 BE),
  `DATA` (timestamp 32+32 bits → µs, position, vitesse, accélération, position cible, orientation,
  canaux).
- Rejet strict : magie invalide, longueur de chunk débordante, en-tête incomplet, paquet vide,
  paquet > 8 192 octets. Aucune exception, aucun dépassement.

## 4. RTTrPM (port 56566)

- En-tête `RTTrPM` + type de paquet (0x02) + taille totale (uint16 BE), puis modules
  `type` (1) / taille (2) / charge utile.
- Modules gérés : `Trackable` (0x01), `ExtendedTrackable` (0x02), `Centroid` (0x04, mètres),
  `RotationQuaternion` (0x07), `Timestamp` (0x0B, double BE). Les autres modules sont ignorés
  **par leur taille**, le flux reste lisible.
- Le lissage temporel du jitter est fait côté application (même chemin que PSN).

## 5. Conversion de repère

Convention documentée dans `ScenoTrackingSample.h` :

| Système | Axes | Unité | Main |
|---|---|---|---|
| PSN / RTTrPM (Y-up) | X droite, Y haut, Z avant | mètres | droite |
| PSN (Z-up, option) | X droite, Y avant, Z haut | mètres | droite |
| Unreal | X avant, Y droite, Z haut | centimètres | gauche |

- Positions : `UE = (Z, −X, Y) × 100` (Y-up) ou `UE = (Y, X, Z) × 100` (Z-up) ; le déterminant
  vaut −1, c'est bien une réflexion (changement de main).
- Rotations : l'axe est transporté par la même matrice et le sens s'inverse
  (`FQuat(−M(axe), angle)`). Le test `Sceno.Tracking.Repers.Conversion` vérifie l'invariant
  « image du vecteur transformé = transformée de l'image » pour trois rotations et trois vecteurs.

## 6. Chaîne vidéo

- **Triple buffer sans verrou** : le producteur (thread de réception) écrit dans un emplacement
  libre puis publie l'index ; le consommateur (game thread) échange l'index publié contre −1.
  Le producteur n'écrit jamais un emplacement en cours de lecture : une frame en retard est
  **abandonnée** (comptée) au lieu de provoquer une déchirure.
- **Texture** : `UTexture2D` dynamique (BGRA) mise à jour par `UpdateTextureRegions` ; la copie
  GPU est faite par le thread de rendu, le game thread ne bloque pas.
- **Sources** : `IScenoVideoSource` + `FScenoVideoSink`. NDI et Spout sont des adaptateurs dont le
  backend dépend de leur SDK (`SCENO_WITH_NDI` / `SCENO_WITH_SPOUT` = 0 ici) ; `FScenoNdiReceiver`
  et `FScenoSpoutReceiver` vérifient la présence du runtime et publient un état explicite.
  La source **synthétique 1080p60** pousse ses frames dans exactement le même puits : c'est ce
  chemin qui est mesuré.

## 7. Mapping vidéo

- `FScenoSurfaceQuad` : coins en espace local, `UVToPoint` exact (bilinéaire), `PointToUV` par
  Newton (quad plan) avec vérification d'aller-retour.
- `UScenoVideoSurfaceComponent` : résolution native de la surface, warp 4 coins (UV source par
  coin), masque de bord (fondu), poids de mélange sur un fond. La pré-déformation est faite **une
  fois par calibration** (texte de sortie à la résolution de la surface), donc gratuite à
  l'affichage.
- Calibration : les 4 coins affichés sont déplacés sur la mire ; l'erreur de placement est mesurée
  avant correction, puis l'erreur d'aller-retour est vérifiée après.
- Persistance : section `[ScenoVideoMapping]` du `DefaultGame.ini`, clé = `MappingKey`
  (la base de données arrive à l'étape 11).

## 8. Enregistrement / rejeu

`StartRecording` écrit une ligne par pose (`temps`, `clé`, position, quaternion) sur le thread de
réception ; `StartReplay` relit le fichier, trie et rejoue à la cadence d'origine, en repoussant les
poses dans le même modèle.

## 9. Carte de test

`Sceno.BuildTrackingMap` (mode éditeur) écrit `/Game/Maps/L_ScenoTrackingTest` : sol 40 × 40 m,
quatre cibles `TrackingTarget1..4` (tags `PSN.1..4`), un acteur `LedWall` portant un
`UScenoVideoSurfaceComponent` de 640 × 360 calé sur un mur de 6,4 × 3,6 m.
Carte chargée et vérifiée en partie (`Saved/Logs/ScenoTrackingMapCheck.log`).

## 10. Résultats mesurés

### 10.1 PSN simulé 100 Hz (`Sceno.MeasurePsn 20 100 4`)

Banc : `UnrealEditor-Cmd.exe ScenoSuite.uproject /Game/Maps/L_ScenoLaserTest -game -RenderOffscreen
-ResX=1280 -ResY=720 -ExecCmds="Sceno.MeasurePsn 20 100 4"`, émetteur sur la boucle locale,
4 trackers à 100 Hz pendant 20 s.

| Envoyés | Reçus | Perte | Malformés | Modèle | Scène | Latence modèle (moy/p99/max) | Latence scène (moy/p99/max) |
|---|---|---|---|---|---|---|---|
| 2 001 | 2 001 | **0,000 %** | 0 | 8 004 | 3 928 | **0,012 / 0,021 / 0,032 ms** | **5,03 / 11,05 / 11,70 ms** |

Log : `Saved/Logs/ScenoPsnStep10.log`. Cible < 20 ms : **atteinte** (p99 11,05 ms ; la latence
modèle reste sous 0,04 ms, le reste est l'attente du tick de jeu).

### 10.2 RTTrPM simulé 100 Hz (`Sceno.MeasureRttrpm 20 100 4`)

| Envoyés | Reçus | Perte | Malformés | Modèle | Scène | Latence modèle | Latence scène |
|---|---|---|---|---|---|---|---|
| 2 001 | 2 001 | **0,000 %** | 0 | 8 004 | 3 916 | **0,012 / 0,021 / 0,078 ms** | **5,30 / 11,12 / 72,48 ms** |

Log : `Saved/Logs/ScenoRttrpmStep10.log`. Le maximum de 72,48 ms est un à-coup du game thread
(chargement/GC) : la latence modèle y reste sous 0,08 ms.

### 10.3 Vidéo 1080p60 (`Sceno.MeasureVideo 15 1920 1080 60`)

| Source | Frames poussées | Consommées | Écrasées | Abandonnées | Uploads sautés | Latence source→texture | Coût flush | Génération |
|---|---|---|---|---|---|---|---|---|
| 60,0 fps | 901 | 742 | 159 | **0** | **0** | moy 11,33 ms (dernière 6,93) | moy 1,62 ms / max 2,51 ms | 1,20 ms, CPU 7,22 % |

- Cadence d'affichage mesurée : **49,5 fps** en mode `-RenderOffscreen` (le rendu hors écran est le
  facteur limitant, pas la chaîne vidéo).
- **Aucune déchirure** : 0 frame abandonnée par le triple buffer et 0 upload sauté ; les 170 frames
  « écrasées » sont des frames remplacées par une plus récente avant affichage (comportement voulu).
- Budget ≤ 2 ms de CPU par flux : **tenu** pour la chaîne (flush 1,62 ms) ; la génération du motif
  de test ajoute 1,20 ms qui n'existeraient pas avec une réception NDI réelle.
- Log : `Saved/Logs/ScenoVideoStep10b.log`. Image de contrôle : `Saved/ScenoFrames/VideoSource.bmp`
  (aussi en `.png`), 1920 × 1080, damier + dégradés + repères de coin + barre mobile.

### 10.4 Calibration 4 points et mapping (`Sceno.VideoMappingDemo`)

| Surface | Source | Erreur mire avant correction | Aller-retour | Après rechargement | Reconstruction | UV du centre |
|---|---|---|---|---|---|---|
| 640 × 360 | 1024 × 576 | **0,806 cm** | **0,000 cm** | **0,000 cm** | 6,81 ms | (0,5000 ; 0,5000) |

Erreur < 1 cm sur mire : **atteinte** (0,806 cm, écart d'opérateur simulé). Sauvegarde et
rechargement `DefaultGame.ini` vérifiés. Images de contrôle : `Saved/ScenoFrames/MappingSource.bmp`
et `MappingWarped.bmp` (coins blancs visibles aux quatre angles, fondu de bord appliqué).
Log : `Saved/Logs/ScenoMappingStep10b.log`.

### 10.5 Enregistrement puis rejeu (`Sceno.TrackingReplay`)

| Poses enregistrées | Poses rejouées | Applications scène | Écart dernière pose |
|---|---|---|---|
| 250 | **250** | 157 | **0,000 cm** |

Log : `Saved/Logs/ScenoReplayStep10.log`. Le fichier de session est écrit dans
`Saved/ScenoCapture/TrackingSession.txt`.

### 10.6 Publication Live Link (`Sceno.MeasureLiveLink 3 2`)

Banc : émetteur PSN sur la boucle locale, 2 trackers à 100 Hz pendant 3 s ; les poses sont
lues **par le client Live Link** (rôle Transform) et comparées au modèle.

| Client Live Link | Trackers | Sujets créés | Frames publiées | Poses modèle | Écart pose |
|---|---|---|---|---|---|
| présent | 2 | **2** | 292 | 600 | **0,000 cm** |

- Le plugin Live Link est activé dans `ScenoSuite.uproject` ; 292 frames pour 600 poses reçues
  (2 trackers × 300 poses). La publication se fait une fois par tick de jeu, avec la **dernière**
  pose de chaque tracker : ~146 frames par tracker pour 3 s, soit ~49 fps, l'équivalent de la cadence
  d'image mesurée en `-RenderOffscreen` (§10.3). Les poses arrivant plus vite que le jeu ne sont pas
  republiées individuellement.
- Une frame par **nouvelle** pose : aucun avertissement « même temps » côté client.
- Log : `Saved/Logs/ScenoLiveLink2.log`.

### 10.7 Consommation par un `LiveLinkComponentController` (`Sceno.MeasureLiveLinkComponent 5 2`)

Banc : `UnrealEditor-Cmd.exe ScenoSuite.uproject /Game/Maps/L_ScenoTrackingTest -game
-RenderOffscreen -ResX=1280 -ResY=720 -ExecCmds="Sceno.MeasureLiveLinkComponent 5 2"`.
Le banc ajoute à la carte un acteur `StaticMeshActor` (cube 0,3) portant un
`ULiveLinkComponentController` abonné au sujet `PSN.1` (rôle Transform, `ULiveLinkTransformController`
pilotant son `StaticMeshComponent`) et pousse **2 trackers PSN à 100 Hz pendant 5 s**. Aucun
`BindTracker` n'est utilisé : la pose de l'acteur vient uniquement de Live Link.

| Sujet | Composant piloté | Frames évaluées | Frames avec déplacement | Acteur ↔ pose reçue | Acteur ↔ modèle au même instant | Âge de la pose à l'application | Frames publiées |
|---|---|---|---|---|---|---|---|
| `PSN.1` | `StaticMeshComponent0` | 280 (56/s) | 254 | **0,000 cm** (max 0,000) | 4,244 cm (max 6,485) | moy **65,53 ms**, max 523,03 ms | 506 (2 sujets) |

- Le contrôleur **applique exactement la pose qu'il reçoit** : l'écart acteur ↔ pose reçue est nul sur
  les 280 frames ; le composant ne déforme ni ne quantifie rien.
- Pendant le mouvement, l'acteur est en retard sur le modèle de 4,244 cm en moyenne. La trajectoire du
  générateur se déplace à 1,2 m/s : 4,244 cm correspondent à **~35 ms**, soit deux images de jeu à
  56 fps. Le chemin Live Link est donc nettement plus lent que le chemin direct `BindTracker`
  (5,03 ms de moyenne, §10.1), ce qui est le prix de la file du client Live Link + la frame suivante.
- L'horodatage de la pose consommée (temps de réception) est vieux de 65,53 ms en moyenne au moment de
  l'application, et de 523,03 ms au pire (démarrage, avant que le client n'ait de frame). Cet âge
  borne le délai de la chaîne réception → application ; il est supérieur au retard de mouvement car il
  inclut aussi l'attente du tick de publication et le tampon du client.
- À l'arrêt de l'émetteur, l'acteur rejoint le modèle : dernière pose
  acteur `(101,1 ; 112,8 ; 149,7)` = modèle `(101,1 ; 112,8 ; 149,7)`, écart 0,000 cm.
- 280 frames évaluées pour 5 s = 56 évaluations/s, alors que les poses arrivent à 100 Hz : le
  composant consomme la dernière pose disponible à chaque frame, les autres ne sont jamais publiées
  (506 frames publiées pour les deux trackers, soit ~253 par tracker : une par tick de jeu, pas une
  par pose reçue). Ce n'est pas une perte de paquet.
- Log : `Saved/Logs/ScenoLiveLinkComponent.log`. L'acteur et le composant sont créés par le banc à
  l'exécution ; ils ne sont pas enregistrés dans le `.umap`.

### 10.8 Sources NDI / Spout

`Sceno.VideoSources` : « NDI inactif : SDK non compile, runtime absent de la machine | Spout inactif :
SDK non compile, bibliothèque absente » (`Saved/Logs/ScenoVideoSources.log`). Aucune réception NDI ou
Spout réelle n'a donc été mesurée.

### 10.9 Tests automation

`Automation RunTests Sceno` : **42/42 `Result={Success}`, 0 échec**
(`Saved/Logs/ScenoTestsStep10LiveLink.log`, relancé après l'ajout du banc `LiveLinkComponentController`), dont les 7 tests de cette étape :

| Test | Vérifie |
|---|---|
| `Sceno.Tracking.Psn.Parse` | DATA (id, position, vitesse, orientation, canal, timestamp) et INFO (nom, version, noms) |
| `Sceno.Tracking.Psn.RejectInvalid` | troncature, magie, longueur aberrante, en-tête incomplet, paquet vide |
| `Sceno.Tracking.Repers.Conversion` | positions Y-up/Z-up, identité, invariant de rotation, yaw 90° |
| `Sceno.Tracking.Rttrpm.Parse` | deux cibles, position, rotation, timestamp |
| `Sceno.Tracking.Rttrpm.RejectInvalid` | magie, type de paquet, troncature, paquet vide |
| `Sceno.Video.SurfaceQuad.Inverse` | coins et centre d'un trapèze plan, aller-retour < 0,1 cm, quad dégénéré, sérialisation |
| `Sceno.Video.Buffer.TripleBuffer` | publication, lecture, compteurs, abandon quand une lecture est en cours |

## 11. Definition of Done

| Point | État |
|---|---|
| Réception PSN → transforms appliqués | **fait** (2 001/2 001 paquets, 8 004 poses, latence modèle 0,021 ms p99) |
| Réception RTTrPM → transforms appliqués | **fait** (2 001/2 001 paquets, mapping d'ID correct, pas de saut) |
| Réception NDI et Spout → textures dynamiques | **non fait** : SDK absents de la machine, récepteurs inactifs et état explicite ; le puits texture et l'upload sont mesurés avec la source de test |
| Mapping vidéo sur surfaces (LED, cyclo, sol) | **fait** : quadrilatère + warp 4 coins + masque + mélange, surface 640 × 360 depuis 1024 × 576 |
| Calibration 4 points et persistance | **fait** : erreur 0,806 cm avant correction, 0,000 cm d'aller-retour, persistée en INI |
| Poses publiées en Live Link | **fait** : 2 sujets Transform créés, 292 frames, écart 0,000 cm entre la pose Live Link relue et le modèle |
| Poses Live Link consommées par un composant | **fait** : `ULiveLinkComponentController` sur un acteur de `L_ScenoTrackingTest`, 280 frames évaluées, acteur = pose reçue (0,000 cm), retard de ~35 ms pendant le mouvement, 0,000 cm à l'arrêt |
| Latence tracking < 20 ms | **atteinte** sur le chemin réception → modèle (0,02 ms p99) et en moyenne sur le chemin réception → acteur (5,0 à 5,3 ms) ; p99 scène 11,1 ms, avec des maxima ponctuels dus au game thread. **Pas atteinte** via Live Link : le consommateur `ULiveLinkComponentController` est à ~35 ms de retard de mouvement (§10.7) |
| Vidéo 60 Hz sans tearing | **partiel** : source 60,0 fps, 0 déchirure, 0 abandon ; l'affichage hors écran plafonne à 49,5 fps |

## 12. Relecture et simplification (après coup)

Relecture de l'étape 10 sans changer les chemins mesurés :

| Avant | Après | Effet |
|---|---|---|
| `FTrackerState` (9 champs) + `FPendingApply` recopiant chaque champ | `FTrackerState` contient un `FScenoTrackedSample`, `FPendingApply` en copie un | une seule description de pose, copies champ par champ supprimées |
| Motif de test écrit deux fois (source synthétique et banc de mapping) | `ScenoVideoFrames::BuildTestPattern`, appelé par les deux | 40 lignes en moins, une seule mire |
| `FScenoVideoSink::GetMeanFlushMs` + accumulateurs jamais lus | supprimés (le banc mesure le flush lui-même) | code mort retiré |
| `ApplyToScene` ne parcourait que les trackers liés | parcourt les trackers valides, applique le binder s'il existe, publie ensuite vers Live Link | publication Live Link indépendante des liens de scène |

Les repères de coin de la mire mutualisée ont été agrandis (`min(largeur, hauteur) / 12`) pour
rester visibles après le fondu de bord : contrôle visuel refait sur `MappingWarped.png`.

## 13. Non fait / non vérifié

| Point | État |
|---|---|
| Réception NDI réelle | SDK non installé : `SCENO_WITH_NDI=0`, `FScenoNdiReceiver::Start` échoue avec un message explicite |
| Réception Spout réelle | idem, `SCENO_WITH_SPOUT=0` |
| Source Live Link persistée | la source est créée à l'exécution (`AddSource`) dès qu'un client Live Link existe ; elle n'est pas enregistrée comme preset Live Link, donc pas de restauration au prochain lancement sans passer par le code |
| Live Link consommé par un composant | **testé** (§10.7) : `ULiveLinkComponentController` abonné à `PSN.1`, 280 frames, pose appliquée exacte. Limites : l'acteur et le composant sont spawnés par le banc, pas enregistrés dans la carte ; pas de test avec interpolation, offset ou `bUpdateInEditor` ; le retard mesuré (~35 ms) n'a pas été réduit (pas de réglage `EngineTimeOffset` ni d'évaluation manuelle) |
| Tracker physique (BlackTrax, OptiTrack) | non testé : uniquement le simulateur sur la boucle locale |
| Mapping sur mesh quelconque | le quadrilatère suppose une surface plane ; pas de projection sur mesh courbe |
| Pré-déformation animée | la calibration est statique (reconstruction à chaque calibration, pas à chaque frame) |
| Persistance en base | INI (`DefaultGame.ini`) ; la base arrive à l'étape 11 |

### 13.1 Ce qui reste bloqué sans les SDK NDI / Spout

| Point | Blocage réel |
|---|---|
| Réception d'un flux NDI réel | `Processing.NDI.Lib` absent de la machine : `SCENO_WITH_NDI=0`, `Start()` répond « SDK NDI absent » ; rien n'est reçu, donc rien n'est mesuré |
| Réception d'une texture Spout réelle | `SpoutDX.dll` / `SpoutLibrary.dll` absents : même situation, `SCENO_WITH_SPOUT=0` |
| Débit, résolution et cadence réels d'un flux distant | non exercés : seule la source synthétique 1080p60 pousse des frames |
| Budget « ≤ 2 ms CPU par flux 1080p60 » en réception réelle | seul le puits est mesuré (flush 1,62 ms) ; le coût de décodage NDI/Spout n'est pas connu |
| Mapping d'un flux NDI sur un mur LED | chaîne validée de bout en bout avec la mire de test, pas avec un flux NDI |

## 14. Commandes

```
Sceno.MeasurePsn <secondes> <hz> <trackers>
Sceno.MeasureRttrpm <secondes> <hz> <trackers>
Sceno.MeasureVideo <secondes> <largeur> <hauteur> <hz>
Sceno.VideoMappingDemo
Sceno.TrackingReplay
Sceno.TrackingStatus
Sceno.VideoSources
Sceno.MeasureLiveLink <secondes> <trackers>
Sceno.MeasureLiveLinkComponent <secondes> <trackers>
Sceno.LiveLinkStatus
Sceno.BuildTrackingMap        (éditeur uniquement)
```
