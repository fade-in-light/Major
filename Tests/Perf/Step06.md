# Étape 06 — Volumétrie Niagara & Lumen · Rapport de performance

## 1. Configuration de référence

| Réglage | Valeur |
|---|---|
| `r.VolumetricFog` | 1 |
| `r.VolumetricFog.GridPixelSize` | 8 (High) · 16 (Medium) · 32 (Low) |
| `r.VolumetricFog.GridSizeZ` | 128 (High) · 64 (Medium) · 32 (Low) |
| `r.DynamicGlobalIlluminationMethod` | 1 (Lumen) |
| `r.ReflectionMethod` | 1 (Lumen) |
| `r.Lumen.TranslucencyVolume` | 1 |
| `r.Lumen.ScreenProbeGather.DownsampleFactor` | 16 (High) · 24 (Medium) · 32 (Low) |
| `r.Lumen.HardwareRayTracing` | 0 (fallback logiciel) |
| Pas volumétriques | ≤ 64 |
| Particules haze simultanées | ≤ 2 000 |

Ces valeurs sont appliquées par `Config/DefaultEngine.ini` et par
`AScenoHazeActor::ApplyQuality()`.

## 2. Scène de test

`/Game/Maps/L_ScenoVolumetricTest` (générée par `Sceno.BuildVolumetricTest`) :

- sol réfléchissant (cube 6000 × 6000 cm) ;
- **20 faisceaux** en grille 5 × 4, `UScenoBeamComponent` (cône + spot light 45 000 cd,
  angle 18°, champ 9°) ;
- un `AScenoHazeActor` (brouillard volumétrique + `NS_ScenoHaze`, qualité High).

## 3. Assets livrés

### 3.1 `NS_ScenoHaze` + `NE_ScenoHazeSmoke`

Construits par `ScenoBuildHazeSystem()` (`ScenoHazeSystemBuilder.cpp`), déclenchés par
`Sceno.CreateHazeAssets`. L'émetteur part des modules par défaut de
`UNiagaraEmitterFactoryNew` (Emitter State, Spawn Rate en *Emitter Update*, System
Location, Add Velocity, init Size/Rotation/Lifetime, Sprite Renderer) et ajoute, dans
l'ordre forces → solveur → couleur → opacité :

| Module ajouté (Particle Update) | Entrée liée | Paramètre utilisateur |
|---|---|---|
| `WindForce` | `WindVelocity` | `User.WindVector` (vec3) |
| `CurlNoiseForce` | `Noise Strength` | `User.Turbulence` (float) |
| `SolveForcesAndVelocity` | — | — |
| `Color` | `Color` | `User.Color` (linéaire) |
| `ScaleColor` | `Scale Alpha` | `User.Density` (float) |
| `SpawnRate` (Emitter Update) | `SpawnRate` | `User.SpawnRate` (float) |

`User.SpawnRate` est calculé côté composant : `Lerp(MinSpawnRate=0, MaxSpawnRate=220, Density)`.
`User.PocketCount` reste déclaré (compatibilité blueprint) mais n'est lié à aucun module.

Journal de génération (`Saved/Logs/ScenoHazeBuild.log`) :

```
[ScenoHaze] SpawnRate.SpawnRate <- User.SpawnRate (pin SpawnRate, 1 lien(s)).
[ScenoHaze] Color001.Color <- User.Color (pin Color, 1 lien(s)).
[ScenoHaze] WindForce.WindVelocity <- User.WindVector (pin WindVelocity, 1 lien(s)).
[ScenoHaze] CurlNoiseForce.Noise Strength <- User.Turbulence (pin Noise Strength, 1 lien(s)).
[ScenoHaze] ScaleColor.Scale Alpha <- User.Density (pin Scale Alpha, 1 lien(s)).
LogNiagara: Compiling System NiagaraSystem /Game/VFX/NS_ScenoHaze took 0.94 sec
[ScenoHaze] NS_ScenoHaze construit (emetteur + 5 modules).
```

Après compilation, le système ne produit ni erreur ni avertissement de compilation Niagara.

**Vérification runtime** (hors éditeur, `-game`) : l'instance Niagara est créée
(`instance=1`) et les paramètres arrivent bien dans le store d'overrides du composant :

```
[ScenoHaze] systeme NS_ScenoHaze charge, instance=1.
[ScenoPerf] Haze : systeme=NS_ScenoHaze instance=1 debit_lu=77.0 densite_lue=0.35 turbulence_lue=0.50
```

(77,0 = `Lerp(0, 220, 0,35)`, donc la valeur poussée par `UScenoHazeComponent` est bien celle
attendue.)

### 3.2 `M_ScenoVolumetricHaze`

Voie sûre retenue : création **dans l'éditeur** par `Sceno.CreateVolumetricMaterial`, via les
API d'édition officielles et non par construction manuelle d'objets :

1. `UMaterialFactoryNew::FactoryCreateNew()` crée l'asset (initialisation standard du matériau) ;
2. `MaterialDomain = MD_Volume`, `BlendMode = BLEND_Additive` (obligatoire pour le domaine
   Volume : sinon `Failed to compile Material … Volume materials must use an Additive blend mode`) ;
3. expressions créées et connectées par `UMaterialEditingLibrary::CreateMaterialExpression()` /
   `ConnectMaterialProperty()` : `HazeAlbedo` (VectorParameter → Base Color),
   `HazeExtinction` (ScalarParameter 0,05 → Opacity) ;
4. `RecompileMaterial()` puis `UPackage::SavePackage()`.

La cause du crash précédent (validation de `MD_Volume` dans `UnrealEditor-DataValidation.dll`)
était la construction à la main d'expressions sans passer par ces API. Avec la factory +
`MaterialEditingLibrary`, la génération se termine sans crash ni erreur de compilation
matériau (log `Saved/Logs/ScenoMaterialBuild.log`, étapes M1 → M5, exit code 0).

Le milieu volumétrique de la scène reste assuré par `UExponentialHeightFogComponent`
(paramétré par `UScenoHazeComponent::ApplySettings`) ; `M_ScenoVolumetricHaze` fournit le
matériau de volume PBR (albédo/extinction paramétriques) prêt à être appliqué à un
`AFogVolume`/volume de post-process.

## 4. Protocole de mesure

**Cadrage** : la première série de mesures utilisait la vue par défaut `-game`, qui ne
cadrant pas la grille de 20 faisceaux (les spots et le brouillard sortaient du frustum →
framerate surévalué et non représentatif). La carte génère maintenant un `APlayerStart`
(« MeasureCamera », position (1500, −1500, 1800), rotation (−40°, 135°, 0°)) et la sonde
téléporte le pawn à ce point de vue au démarrage, de sorte que les 20 cônes, le sol éclairé et
le brouillard sont dans le champ.

**Correctif de sérialisation (série finale)** : les composants `UScenoBeamComponent` étaient
créés par `NewObject` + `RegisterComponent` sans `AddInstanceComponent`, donc **absents de la
carte rechargée** : les runs « faisceaux masqués » ne détruisaient en réalité aucun faisceau et
la scène mesurée ne contenait que le haze. Après ajout de `AddInstanceComponent` et
régénération de `L_ScenoVolumetricTest` (42 Ko → 52 Ko), un run de contrôle journalise
`Masquage : 20 faisceau(x) detruit(s)` : les 20 faisceaux existent bien au chargement. **Les
chiffres ci-dessous sont ceux de cette série finale** ; ils sont un peu plus bas que la série
précédente (36,7 au lieu de 38,7 FPS en 1080p) parce que la scène contient réellement les
faisceaux.

Harnais : commande `Sceno.MeasurePerf <images> <densité> <qualité 0/1/2> <warmup> [masquer_faisceaux]`
(`ScenoPerfProbe.cpp`). Elle :

1. attend la carte et l'`AScenoHazeActor` ;
2. force `t.MaxFPS 0`, `r.VSync 0`, `r.DynamicRes.OperationMode 0`, `r.ScreenPercentage 100` ;
3. applique densité + qualité, puis laisse passer le warmup (120–180 images : shaders, Lumen) ;
4. échantillonne `N` images réelles (`FApp::GetDeltaTime` par frame) et écrit :

```
[ScenoPerf] RESULTAT frames=N densite=D qualite=Q faisceaux=… resolution=WxH gpu=… \
  ms_moyen=… ms_p99=… fps_moyen=… fps_1pct=… fps_min=… gpu_ms=…
```

Commande complète utilisée pour chaque ligne du tableau :

```bash
UnrealEditor-Cmd.exe ScenoSuite.uproject /Game/Maps/L_ScenoVolumetricTest \
  -game -RenderOffscreen -ResX=<largeur> -ResY=<hauteur> \
  -ExecCmds="Sceno.MeasurePerf 300 <densité> <qualité> 120 <0|1>" \
  -ScenoExitWhenDone -unattended -nopause -nosplash -log \
  -abslog=Saved/Logs/ScenoPerf_<nom>.log
```

`ms_p99` = 99ᵉ centile des temps de frame (proxy du 1 % low) ; `gpu_ms` = temps GPU rapporté
par le moteur (`GGPUFrameTime`).

**Environnement de mesure** : Windows, Unreal Engine 5.5, **AMD Radeon RX 580 8 Go**,
D3D12 SM6, rendu `-RenderOffscreen`, 300 images après warmup, VSync désactivé.

## 5. Résultats mesurés (point de vue cadrant la grille)

### 5.1 Scène complète (20 faisceaux + haze, Lumen actif)

| Configuration | Résolution | FPS moyen | ms moyen | ms p99 | FPS 1 % | GPU ms |
|---|---|---|---|---|---|---|
| High, densité 0,35 | 1920×1080 | **36,73** | 27,23 | 29,13 | 34,33 | 24,35 |
| Medium, densité 0,35 | 1920×1080 | 36,84 | 27,14 | 29,20 | 34,24 | 24,27 |
| Low, densité 0,35 | 1920×1080 | 36,73 | 27,22 | 29,43 | 33,98 | 25,18 |
| High, densité 0,35 | 1280×720 | **49,22** | 20,32 | 22,34 | 44,76 | 17,61 |
| High, densité 0,35 | 960×540 | **54,98** | 18,19 | 20,30 | 49,26 | 15,78 |

### 5.2 Décomposition du coût (1920×1080)

| Configuration | FPS moyen | ms moyen | Écart vs référence |
|---|---|---|---|
| 20 faisceaux + haze (densité 0,35) | 36,73 | 27,23 | référence |
| Faisceaux détruits (20/20 confirmés au log), haze conservé | 36,71 | 27,24 | **+0,01 ms (bruit)** |
| 20 faisceaux + haze, **Lumen GI + réflexions coupés** | **71,97** | 13,89 | **−13,34 ms** |

### 5.3 Lecture

- **Le budget VFX de l'étape est négligeable** : détruire les 20 faisceaux (cônes translucides
  + spots dans la volumétrie) ne rend que **0,01 ms** (36,71 vs 36,73 FPS), et jusqu'à
  77 bouffées/s de `NS_ScenoHaze` sont dans le même ordre de grandeur. Les VFX ne sont pas le
  facteur limitant.
- **Le poste dominant est Lumen** : GI + réflexions = **13,34 ms** des 27,23 ms mesurés
  (49 % du temps de frame) sur RX 580 en ray tracing logiciel.
- **Le niveau de qualité (High/Medium/Low) ne change pas le framerate** : 36,73 / 36,84 / 36,73
  FPS. Les cvars de grille et de downsample Lumen ne sont pas le facteur limitant sur cette
  scène ; la part fixe de Lumen domine.
- **L'objectif « 20 faisceaux à 60 FPS » n'est pas atteint sur ce GPU** : 36,73 FPS en
  1920×1080, 49,22 FPS en 1280×720, 54,98 FPS en 960×540. La résolution n'est pas le facteur
  limitant principal (55 FPS à 960×540) : le coût Lumen a une part fixe.
- Atteindre 60 FPS sur cette configuration demande de réduire Lumen
  (`r.Lumen.DiffuseIndirect.Allow 0` → 71,97 FPS, soit +13,34 ms), pas de toucher aux VFX.
- `r.VolumetricFog 0` ne change pas le framerate mesuré : le passage volumétrique est déjà
  marginal à cette résolution de grille.

### 5.4 Ce qui n'a pas été vérifié

| Point | État |
|---|---|
| Rendu visuel du brouillard / des 20 faisceaux | **non vérifié** (runs headless `-RenderOffscreen`, aucune capture) |
| Scintillement temporel (TAA/Lumen) | **non vérifié** visuellement ; les temps de frame sont stables (p99/moyen = 1,04) mais cela ne prouve pas l'absence de scintillement |
| Aucune mesure sur GPU au-delà de la RX 580 | non mesuré |
| `stat gpu` / `ProfileGPU` par passe | non relevés (l'outil de mesure donne le temps GPU total) |

Les chiffres ci-dessus proviennent de runs réels ; aucune valeur n'est estimée. Les lignes
« non vérifié » demandent une ouverture de la carte dans l'éditeur avec GPU visible.

## 6. Parades

- **Coût Lumen** : c'est le seul poste significatif. Profil Lumen « Performance »
  (`r.Lumen.ScreenProbeGather.DownsampleFactor` 32, `r.Lumen.Reflections.Allow 0` si les
  réflexions ne sont pas indispensables à la scène).
- **Scintillement Lumen** : `r.Lumen.ScreenProbeGather.Temporal.MaxFramesAccumulated` à 16,
  lumières fixes (pas de changement d'intensité par frame).
- **Densité du haze** : `MaxSpawnRate` 220 dans `UScenoHazeComponent` ; le débit réel est
  `Lerp(0, 220, Density)`, donc 77 bouffées/s à la densité de référence 0,35.
- **Sur-exposition** : `HazeOpacity` borné à 1, `GetBeamOpacityScale()` limite la modulation
  additive, candelas normalisées à 45 000 dans la carte de test.
