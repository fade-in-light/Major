# Étape 07 — Simulation des lasers & effets spéciaux

## 1. Livrables

| Fichier | Rôle | État |
|---|---|---|
| `Plugins/ScenoCore/Source/ScenoCore/Public/Laser/ScenoLaserShow.h` | `FScenoLaserPoint/Frame/Show` + `FScenoLaserPlayer` | créé |
| `Plugins/ScenoCore/Source/ScenoCore/Public/UScenoLaserComponent.h` | composant laser (paramètres, rendu de frame, timecode) | créé |
| `Plugins/ScenoCore/Source/ScenoCore/Private/UScenoLaserComponent.cpp` | implémentation (mesh, MID, spot light, `ApplyTimecode`) | créé |
| `Plugins/ScenoCore/Source/ScenoCore/Public/Laser/IldaParser.h` | interface parseur (exportée : `SCENOCORE_API`) | créé |
| `Plugins/ScenoCore/Source/ScenoCore/Private/Laser/IldaParser.cpp` | import ILDA (0/1/4/5 + palette 2) et CSV | créé |
| `Plugins/ScenoCore/Source/ScenoCore/Public/Safety/ScenoSafetyZone.h` | `FScenoSafetyZone` + `ScenoCheckSafetyInterlock` | créé |
| `Content/VFX/NS_ScenoSparkFountain` | étincelles en fontaine (3 m) | généré |
| `Content/VFX/NS_ScenoSparkGerbe` | étincelles en gerbe (8 m) | généré |
| `Content/VFX/NS_ScenoFlame` | flamme (5 m) | généré |
| `Content/VFX/NS_ScenoCO2Jet` | jet CO2 (2 m) | généré |
| `Content/Maps/L_ScenoLaserTest.umap` | carte de test : 4 lasers (coins) + 4 effets pyro + caméra de mesure | généré |
| `Plugins/ScenoVolumetrics/Source/ScenoVolumetrics/Private/ScenoLaserProbe.cpp` | sonde `Sceno.MeasureLaser` (framerate + synchro + ILDA) | créé |

## 2. Modèle laser

```cpp
USTRUCT() struct FScenoLaserPoint { FVector2D Galvo; FLinearColor Color; float Intensity = 1.f; };
USTRUCT() struct FScenoLaserFrame { TArray<FScenoLaserPoint> Points; float DurationMs = 16.666f; };
USTRUCT() struct FScenoLaserShow  { TArray<FScenoLaserFrame> Frames; float Fps = 60.f; FString SourceFormat; };
```

`FScenoLaserPlayer` : `SetShow`, `Seek(TimeSeconds)`, `Tick(DeltaTime)`, `GetCurrentFrame()`,
`IsFinished()`. Le lecteur est piloté par un temps absolu, ce qui permet de le brancher sur le
timecode maître (étapes 12/17) sans dérive : la frame courante est retrouvée par accumulation
des `DurationMs`, pas par comptage de ticks.

## 3. Composant laser

`UScenoLaserComponent` expose `PowerWatts`, `DivergenceDeg`, `BeamColor`, `ScanAngleDeg`,
`GalvoSpeed`, `CurrentFrame`, `bEnableRealLight`. `SetFrame()` publie le motif courant ;
`ApplyLaser()` écrit couleur/puissance/divergence dans le MID et met à jour la spot light
(couleur, intensité, cônes). `GalvoToWorld()` convertit les coordonnées scanners (−1..1) en
décalage plan en cm.

Pour la synchronisation, le composant expose `SetShow()`, `ApplyTimecode(Seconds)` (pousse un
temps **absolu** au lecteur puis publie la frame) et les compteurs de vérification
`GetLastAppliedTimecode()`, `GetLastAppliedFrameIndex()`, `GetTimecodeApplyCount()`,
`ResetTimecodeStats()`.

**Rendu des points (ajouté le 29/11)** : `SetFrame()` reconstruit maintenant la géométrie du
motif. Un `UInstancedStaticMeshComponent` (`LaserPoints`, sphère engine) reçoit une instance par
point **non blanké**, placée par `GalvoToWorld(Galvo, ProjectionDistanceCm)` sur le plan de
projection du laser (1 200 cm par défaut), à `PointSizeCm` (40 cm) de diamètre, en espace
**relatif au composant** — les 4 lasers dessinent donc autour de leur propre position. Les points
à `Intensity = 0` sont ignorés, ce qui rend le blanking directement visible sous forme de trous
dans les figures. Compteur exposé : `GetRenderedPointCount()` (36 sur 40 points pour le show de
démonstration). Les composants (`LaserBeam`, `LaserPoints`, `LaserSpotLight`) sont créés dans le
constructeur (`CreateDefaultSubobject`) : créés dans `OnRegister`, ils n'étaient ni rendus ni
sérialisés.

Le cône engine + `DefaultParticle` restent le faisceau provisoire en attendant
`M_ScenoLaserBeam` (cœur blanc saturé + halo coloré + bloom), qui relève du pipeline matériau HDR
de l'étape 09.

## 4. Import ILDA

`FScenoIldaParser::Parse` lit les en-têtes « ILDA », la longueur de nombre de points et le
format `FormatChar` à l'offset 7 :

| Format | Taille point | Contenu |
|---|---|---|
| 0 | 8 o | x, y, z, status/couleur indexée |
| 1 | 6 o | x, y, status/couleur indexée |
| 4 | 10 o | x, y, z, r, g, b, status |
| 5 | 8 o | x, y, r, g, b, status |
| 2 | 4 o | palette (256 entrées) |

Coordonnées normalisées par 32767, blanking = bit 0x80 du status (format 4/5) ou 0x8000
(format 0/1). `ParseCsv` couvre l'export Pangolin simplifié (`x,y,r,g,b[,intensity]`).

## 5. Pyrotechnie

`ScenoBuildPyroSystems()` (déclenché par `Sceno.CreatePyroAssets`) génère les 4 systèmes avec
un émetteur Niagara réel (factory + `AddScriptModuleToStack`), modules
`GravityForce` → `WindForce` → `SolveForcesAndVelocity` → `Color` → `ScaleSpriteSize`, et
paramètres exposés `User.Rate`, `User.Color`, `User.Height`, `User.Duration`,
`User.SafetyRadius`.

**Liaisons réelles des paramètres utilisateur** (correctif : les `User.*` n'étaient reliés à
aucun module, donc les régler ne changeait rien) :

| Paramètre exposé | Module cible | Entrée liée |
|---|---|---|
| `User.Rate` | `SpawnRate` | `SpawnRate` |
| `User.Color` | `Color` | `Color` |
| `User.Height` | `ScaleSpriteSize` | `Scale Factor` |

Chaque système est lié en 3 points et recompilé sans erreur ; le journal
`Saved/Logs/ScenoPyroBuild2.log` montre `1 lien(s)` par liaison, soit **3 liaisons × 4 systèmes
= 12 liaisons** effectives (même mécanisme que les 5 liaisons de `NS_ScenoHaze`).
`User.Duration` et `User.SafetyRadius` restent des métadonnées (aucun module Niagara standard
ne les consomme) : ils pilotent la logique C++ (durée d'effet, rayon d'interlock), pas le
système Niagara.

| Système | Vitesse initiale | Gravité | Rayon de sécurité | Débit par défaut |
|---|---|---|---|---|
| `NS_ScenoSparkFountain` | 520 cm/s | −980 cm/s² | 3 m | 900/s |
| `NS_ScenoSparkGerbe` | 900 cm/s (35°) | −980 cm/s² | 8 m | 600/s |
| `NS_ScenoFlame` | 180 cm/s | +180 cm/s² | 5 m | 400/s |
| `NS_ScenoCO2Jet` | 700 cm/s | −60 cm/s² | 2 m | 500/s |

Compilation Niagara : 4/4 systèmes compilés sans erreur, assets sauvegardés
(`NS_*` ≈ 464 Ko, `NE_*` ≈ 82 Ko). Les liaisons sont vérifiées par le journal de génération
(log ci-dessus, une ligne par liaison et par système).

Modules d'émission ajoutés le 29/11 (les émetteurs n'en avaient aucun, d'où un système muet) :
`SpawnRate` (Emitter Update), `InitializeParticle` (Particle Spawn, `Lifetime ← User.Duration`) et
`AddVelocity` (Particle Spawn, `Velocity ← User.Velocity`, nouveau paramètre vecteur calculé à
partir de la vitesse et de l'inclinaison du tableau). Les handles d'émetteur sont explicitement
activés et les bornes fixées à ±2 000 cm (`EmitterData->FixedBounds`). Diagnostic de génération :
16 modules par émetteur, 1 renderer, `System->IsReadyToRun() = 1` — et pourtant **aucune particule
n'apparaît** (voir §10.1) : l'émission reste un défaut ouvert.

## 6. Sécurité & interlocks

`FScenoSafetyZone` (Nom, Type Public/Structure/Technical, Centre, Demi-extents) ;
`ScenoCheckSafetyInterlock(Zones, Location, Radius, &Reason)` refuse un déclenchement dès que
la sphère de sécurité de l'effet intersecte une zone Public ou Structure, et renvoie la zone
fautive dans `Reason`. Les zones Technical ne bloquent pas.

## 7. Carte de test et protocole de mesure

`L_ScenoLaserTest` (générée par `Sceno.BuildLaserTest`) contient :

- 4 `UScenoLaserComponent` aux quatre coins (±1500 cm), orientés vers le centre, 2 W,
  divergence 0,5°, couleurs rouge/vert/bleu/blanc ;
- 4 `UNiagaraComponent` pyro (fontaine, gerbe, flamme, jet CO2) aux quatre coins ;
- un `APlayerStart` à (0, 0, 2500) regardant vers le bas : les 4 lasers et les 4 effets sont
  dans le champ ;
- un soleil directionnel et une `SkyLight`, ajoutés **après** une première capture entièrement
  noire : une carte créée par `NewLevel` ne contient aucune lumière, la scène était donc noire
  et aucune vérification visuelle n'était possible.

> **Correctif de sérialisation** : les composants étaient créés par `NewObject` +
> `RegisterComponent` sans `AddInstanceComponent`, donc **non sauvegardés** dans la carte
> (fichier de 21 Ko, 0 composant au chargement). Les cartes `L_ScenoLaserTest` **et**
> `L_ScenoVolumetricTest` ont été régénérées après ajout de `AddInstanceComponent`
> (34 Ko et 52 Ko) ; toutes les mesures ci-dessous et celles de l'étape 06 ont été refaites
> sur ces cartes corrigées.

`Sceno.MeasureLaser <images> <warmup> <mode>` (`ScenoLaserProbe.cpp`) :

1. construit un show de démonstration de **150 frames à 60 i/s** (40 points/frame) ;
2. force `t.MaxFPS 0`, `r.VSync 0`, `r.DynamicRes.OperationMode 0`, `r.ScreenPercentage 100` ;
3. warmup puis échantillonne `N` images ;
4. à chaque image, pousse **le même timecode maître** (`FPlatformTime::Seconds()` depuis le
   début du show) sur les 4 composants via `ApplyTimecode`, et compare le temps appliqué et
   l'index de frame à la référence (temps maître) : écart max en ms, en frames, et dispersion
   entre lasers sur une même image ;
5. vérifie le parseur par aller-retour sur un ILDA synthétique (format 5, 4 frames × 250 points)
   et rapporte le pourcentage de points conservés.

Modes : `0` scène normale, `1` lasers + pyro désactivés (référence de coût), `2` auto-test de
désynchronisation (le 4ᵉ laser reçoit un timecode retardé de 2 frames — sert à prouver que la
mesure **détecte** un écart), `3` **capture d'écran** unique (`FScreenshotRequest`) à l'image 30,
servant seulement à la vérification visuelle : la capture bloque le thread de rendu (p99 ≈ 630 ms),
donc le mode 3 ne sert jamais à produire un chiffre de performance.

Commande utilisée :

```bash
UnrealEditor-Cmd.exe ScenoSuite.uproject /Game/Maps/L_ScenoLaserTest \
  -game -RenderOffscreen -ResX=1920 -ResY=1080 \
  -ExecCmds="Sceno.MeasureLaser 300 120 <mode>" \
  -ScenoExitWhenDone -unattended -nopause -nosplash -log -abslog=Saved/Logs/ScenoLaserPerf_<mode>.log
```

**Environnement** : Windows, UE 5.5, **AMD Radeon RX 580 8 Go**, D3D12 SM6, rendu
`-RenderOffscreen`, VSync désactivé, 300 images après 120 d'échauffement.

## 8. Résultats mesurés (4 lasers, 1920×1080)

Mesures refaites sur la carte **avec éclairage** (soleil + SkyLight), la seule version expédiée :
les chiffres publiés avant l'ajout des lumières (39,74 FPS) ne correspondaient plus à la carte.

Mesures refaites après l'écriture du rendu des points (144 instances de sphères sur la scène),
carte éclairée et sauvegardée :

| Mode | FPS moyen | ms moyen | ms p99 | FPS 1 % | GPU ms |
|---|---|---|---|---|---|
| 0 — 4 lasers + 4 effets pyro | **34,95** | 28,61 | 31,40 | 31,85 | 25,03 |
| 1 — 4 lasers + 4 effets pyro désactivés | 36,41 | 27,46 | 33,02 | 30,29 | 24,09 |
| 2 — auto-test (4ᵉ laser retardé de 2 frames) | 35,71 | 28,00 | 30,65 | 32,62 | 24,82 |

Écart de coût entre mode 0 et mode 1 : **1,15 ms** (4 %), du même ordre que le bruit de mesure
sur 300 images, mais cohérent avec l'ajout des 144 sphères instanciées. Le poste dominant reste
Lumen (25,03 ms de GPU sur 28,61 ms). Le mode 1 journalise le masquage effectif
(`Masquage : 4 laser(s) et 4 effet(s) pyro desactives`), donc le A/B porte bien sur des effets
réellement présents puis désactivés. Chaîne de mesures : lumières (25,16 → 27,38 ms) puis rendu
des points (27,38 → 28,61 ms) ; aucun de ces écarts ne change le diagnostic : la scène est
limitée par Lumen, pas par les lasers.

### 8.1 Synchronisation (timecode maître commun)

| Mode | Écart max vs maître | Dispersion entre lasers | Mises à jour | ILDA |
|---|---|---|---|---|
| 0 — normal | **0,000 ms / 0 frame** | **0,000 ms** | 1200 / 1200 | 100,00 % (1000/1000 points, 4 frames) |
| 2 — auto-test | **33,334 ms / 2 frames** | 33,334 ms | 1200 / 1200 | 100,00 % |

Lecture : avec le timecode maître poussé sur les 4 composants, l'écart mesuré est **nul** sur
300 images et 1200 applications (aucune frame sautée : `maj_observees == maj_attendues`), donc
sous la frame à 60 i/s (16,67 ms). L'auto-test injecte volontairement 2 frames de retard sur un
laser : la sonde rapporte exactement 33,334 ms / 2 frames — elle n'est donc pas aveugle, et le
0,000 ms du mode 0 est un vrai résultat, pas un défaut de mesure.

## 9. Tests automation

Trois tests ajoutés à `Sceno.Core` (suite `Sceno`), tous verts :

| Test | Vérifie |
|---|---|
| `Sceno.Laser.CsvParse` | 2 points lus, couleur rouge, intensité 0,5 |
| `Sceno.Laser.Player.Seek` | frame courante à t=0, `IsFinished` après la durée |
| `Sceno.Safety.Interlock` | blocage en zone publique + raison, autorisation à 20 m |

Résultat global : **20/20 `Result={Success}`**, 0 échec (`Saved/Logs/ScenoTests7.log`).

## 10. Ce qui n'est pas fait / non vérifié

| Point | État |
|---|---|
| Blanking visuel (pas de trait parasite entre points) | **vérifié le 29/11** : les points `Intensity=0` ne sont pas instanciés, les 4 anneaux de la capture présentent un trou net (36 points dessinés sur 40, §10.1) |
| Rendu visuel des 4 lasers | **vérifié le 29/11** : 4 anneaux de points colorés (vert, rouge, bleu, jaune) autour des 4 coins, capture `ScenoLaserTest.png` (§10.1) |
| Émission des 4 effets pyro | **non obtenue** : les 4 systèmes chargent avec leurs liaisons et se déclarent « prêts » (`ready=1`), mais restent inactifs (`actif=0`) et ne dessinent aucune particule (§10.1) |
| Import ILDA sur un vrai `.ild` | parseur validé par aller-retour synthétique (format 5, 100 % de conservation) ; **aucun échantillon `.ild` réel** dans le dépôt |
| `M_ScenoLaserBeam` (HDR, bloom) | non créé ; rendu provisoire avec `DefaultParticle` |
| `NS_ScenoLaserBeam` mesh ruban | non créé |
| Overlay de visualisation des zones de sécurité | non créé |
| Journal d'audit des déclenchements | non créé |
| Synchronisation avec un vrai timecode SMPTE/LTC | non testé : le timecode maître est une horloge locale poussée aux 4 composants (le branchement SMPTE relève des étapes 12/17) |
| 60 FPS avec 4 lasers | **non atteint sur cette configuration** : 34,95 FPS en 1080p, limité par Lumen (25,03 ms GPU), pas par les lasers |

### 10.1 Vérification visuelle du 29/11 (capture headless)

Commande : `Sceno.MeasureLaser 60 30 3` sur `L_ScenoLaserTest`, 1920×1080, caméra forcée en
(0, -900, 7 000) en vue plongeante (pitch −78°, yaw 90°) pour cadrer les 4 coins, capture
`FScreenshotRequest` à l'image 30 (`Saved/Screenshots/WindowsEditor/ScenoLaserTest.png`, 708 Ko,
log `Saved/Logs/ScenoCapFinal.log`).

**Ce que montre l'image** (inspectée à 960×540) : 4 anneaux de points, un par laser, autour des
4 coins de la dalle — vert en bas à gauche, rouge en bas à droite, bleu en haut à droite, jaune en
haut à gauche — chacun avec un **trou net** (les 4 points blankés). Le sol, le soleil et la
SkyLight sont visibles. **Aucune particule pyro ne s'affiche**.

**Ce que disent les logs du même run** :

| Constat | Valeur exacte |
|---|---|
| Lasers | 4 composants, `points_dessines=36` / `points_frame=40` chacun, positions exactes aux 4 coins (±1500, ±1500, 600) |
| Blanking | 4 points sur 40 non instanciés (`Intensity = 0`), visibles comme un trou dans chaque anneau |
| Systèmes pyro | 4 chargés, instance système valide (`instance=1`), `ready=1` (scripts compilés) |
| Paramètres pyro poussés | `rate_lu` = 900 / 600 / 400 / 500, `hauteur_lue` = 520 / 900 / 180 / 700 |
| État d'activation pyro | `actif=0` à l'image 1, réactivés explicitement à l'image 10 (`Activate(true)` + `SetPaused(false)`), **toujours `actif=0` à l'image 30** |

**Ce qui a été corrigé pour arriver à cette image** :

1. **Rendu des points** : `SetFrame()` ne faisait que changer les paramètres du matériau ; il
   instancie désormais une sphère par point non blanké (`GalvoToWorld`, espace local).
2. **Composants enfants** : créés dans `OnRegister`, ils n'étaient ni rendus ni sérialisés ; ils
   sont maintenant créés dans le constructeur (`CreateDefaultSubobject`).
3. **Positions** : `SetRootComponent` avec un composant neuf remettait l'acteur à l'origine, donc
   les 4 lasers **et** les 4 effets pyro se superposaient en (0,0,0) ; `SetActorLocationAndRotation`
   est rappelé après création du root (carte régénérée, 40 654 o).
4. **Espace des instances** : `AddInstance(..., bWorldSpace=true)` avec des offsets locaux
   ramenait les 4 anneaux à l'origine ; corrigé en espace relatif.
5. **Émetteurs pyro** : aucun module d'émission (`SpawnRate`, `InitializeParticle`, `AddVelocity`)
   n'était présent, les handles d'émetteur n'étaient pas explicitement activés et les bornes
   n'étaient pas fixées ; les trois points sont corrigés (16 modules par émetteur, 1 renderer,
   `ready` passe de 0 à 1).

**Défaut ouvert — pyro** : malgré des scripts compilés, un renderer sprite avec matériau et bornes
fixes, les 4 composants restent inactifs et n'émettent rien ; un `SpawnSystemAtLocation()` de
contrôle sur les 4 mêmes assets n'a rien dessiné non plus. Le blocage est donc dans le système
Niagara généré, pas dans le niveau. Piste la plus probable, non vérifiée : le module `EmitterState`
de l'émetteur de base (boucle « Once » de durée nulle) termine l'émetteur dès la première image.

**Conséquence sur le reste du rapport** : les chiffres des §8 et §8.1 portent sur cette carte et
ces composants ; l'écart mode 0 / mode 1 de 1,15 ms mesure le coût des 144 sphères instanciées
(les effets pyro, eux, ne coûtent rien puisqu'ils ne dessinent rien).

> ⚠️ **Avertissement** : ce module est une **simulation**. Il ne remplace ni un
> contrôleur laser certifié, ni les procédures de sécurité laser/pyrotechnie en vigueur.
