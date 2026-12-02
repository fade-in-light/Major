# Étape 16 — Calcul photométrique dynamique (lux / foot-candles)

## 1. Livrables

| Fichier | Lignes | Rôle |
|---|---|---|
| `Plugins/ScenoPhotometry/ScenoPhotometry.uplugin` | 19 | Plugin Runtime (Core, CoreUObject, Engine) |
| `Source/ScenoPhotometry/ScenoPhotometry.Build.cs` | 25 | Module, UnrealEd/MaterialEditor en éditeur seulement |
| `Source/ScenoPhotometry/Public/Photo/ScenoPhotometricProfile.h` | 104 | Profil commun (angles, candelas, flux, faisceau/champ, symétrie) |
| `Source/ScenoPhotometry/Public/Photo/IesParser.h` | 23 | API parseur IES LM-63 |
| `Source/ScenoPhotometry/Public/Photo/LdtParser.h` | 22 | API parseur EULUMDAT |
| `Source/ScenoPhotometry/Public/Photo/ScenoPhotometry.h` | 111 | Source, géométrie, lux, foot-candles |
| `Source/ScenoPhotometry/Public/Photo/LuxMapper.h` | 159 | Grille, statistiques, panneau, légende, CSV, occlusion |
| `Source/ScenoPhotometry/Private/Photo/ScenoPhotometricProfile.cpp` | 296 | Interpolation bilinéaire, repli de symétrie, flux |
| `Source/ScenoPhotometry/Private/Photo/IesParser.cpp` | 358 | IES, validation et messages d'erreur |
| `Source/ScenoPhotometry/Private/Photo/LdtParser.cpp` | 401 | LDT, symétries, cd/klm → cd |
| `Source/ScenoPhotometry/Private/Photo/ScenoPhotometry.cpp` | 119 | `E = I(θ)·cosθ/d²`, somme, unités |
| `Source/ScenoPhotometry/Private/Photo/LuxMapper.cpp` | 249 | Cartographie, MF, CSV, fausses couleurs |
| `Source/ScenoPhotometry/Private/Photo/ScenoFalseColorMaterial.cpp` | 124 | Commande éditeur `Sceno.CreateFalseColorMaterial` |
| `Source/ScenoPhotometry/Private/Tests/PhotometryTests.cpp` | 568 | 9 tests `Sceno.Photo.*` |
| `Content/Materials/M_ScenoFalseColor.uasset` | 7 002 o | Fausses couleurs log, paramètres `Lux` / `MaxLux` |
| `Tests/Fixtures/IES/*.ies` | 5 fichiers | ETC Source Four 19/36, PAR NSP, Fresnel spot, ColorSource PAR |
| `Tests/Fixtures/LDT/Prolicht_E30-0019_20.ldt` | 1 fichier | Mesure Viso LabSpion |
| `Tests/Fixtures/IES/SOURCES.txt` | 45 | Provenance, laboratoires, dates, réserves |
| `Tests/Tools/photo_reference.py` | 208 | Parseur indépendant utilisé comme référence |

## 2. Écarts assumés

- **UI** : le projet n'a **aucune UI Slate** (même limite qu'aux étapes 06 et 15). Le panneau est
  livré comme structure d'état complète (`FScenoPhotometryPanel` : source sélectionnée, lux au point,
  moyenne, min/max, curseur MF, légende, hypothèses) et l'export CSV est une fonction pure. Aucun
  widget n'est créé.
- **Occlusion** : le module n'a pas de dépendance World. L'occlusion est un delegate
  (`FScenoPhotoOcclusionDelegate`) que l'appelant branche sur `UWorld::LineTraceSingleByChannel` ;
  non lié = aucune occlusion. Aucun raycast n'est inventé dans le calcul.
- **Validation physique** : aucun luxmètre n'est disponible. La validation compare le C++ à un
  **parseur indépendant** sur les données de laboratoire constructeur (voir §6). Ce n'est pas une
  mesure au luxmètre et ne prouve pas l'écart à une mesure réelle.
- **LDT comprimés** : l'expansion des symétries 1 à 4 est implémentée, mais la seule fixture LDT
  réelle disponible est en symétrie 0. Les chemins 1–4 ne sont donc pas couverts par un fichier réel.

## 3. Modèle et unités

`FScenoPhotoSource` : position (cm, repère Unreal), axe de visée, référence de roulis, dimming,
transmissions gobo/frost/iris, profil. `PrepareSource()` normalise l'orientation et valide le profil.

Pour un point P :

```text
d      = |P - S| / 100            (m)
cosθ   = dot(normalize(P - S), axe)
θ      = acos(cosθ)               (deg)
φ      = atan2(dot(dir, right), dot(dir, up))  (plan C, deg)
I(θ,φ) = interpolation bilinéaire de la matrice
E      = I(θ,φ) · cosθ / d² · dimming · gobo · frost · iris · MF
```

Refus explicites : point derrière le projecteur (`cosθ ≤ 0`), distance < 0,1 mm, source désactivée,
MF ≤ 0. La somme multi-sources est linéaire. Conversions : `1 fc = 10,7639104 lx`.

## 4. Parseurs

**IES (LM-63)** : en-tête `IESNA`, mots-clés `[TEST]`, `[TESTLAB]`, `[MANUFAC]`, `[LUMINAIRE]`,
`[LUMCAT]`, `[CCT]` ; `TILT=NONE` et `TILT=INCLUDE` (bloc de facteurs ignoré mais consommé) ;
`TILT=<fichier>` refusé (données hors fichier). Ligne de caractéristiques validée (1–3 type
photométrique, unités 1–2, multiplicateur > 0), ligne ballast consommée, angles croissants, matrice
complète, intensités négatives refusées. Le multiplicateur est appliqué. Un flux négatif (données
absolues) est remplacé par l'intégrale de la distribution. La symétrie est déduite de l'étendue des
plans C.

**LDT (EULUMDAT)** : 12 lignes d'identification lues **positionnellement** (une ligne vide compte),
9 lignes de géométrie, 4 lignes de facteurs, `n_sets` × 6 lignes (flux × lampes cumulé), 10 ratios,
angles C et G, matrice comprimée. `cd = valeur × flux_total / 1000` ; expansion des symétries 0–4
par repli d'azimut et plan stocké le plus proche.

## 5. Fixtures réelles et valeurs mesurées

| Projecteur | Angles (C × γ) | Pic (cd) | cd(0,0) | Faisceau | Champ | Flux |
|---|---:|---:|---:|---:|---:|---:|
| ETC Source Four 19° 750 W | 181 × 46 | 255 884,531 | 240 842,078 | 14,051° | 18,979° | 21 900 lm |
| ETC Source Four 36° 750 W | 181 × 46 | 103 167,383 | 100 443,773 | 23,643° | 33,570° | 21 900 lm |
| ETC Source Four PAR NSP 750 W | 181 × 46 | 346 871,250 | 346 871,250 | 10,434° | 18,950° | 21 900 lm |
| ETC Source Four Fresnel spot 750 W | 241 × 61 | 126 308,789 | 125 869,297 | 10,804° | 20,677° | 21 900 lm |
| ETC ColorSource PAR ML | 241 × 61 | 15 303,491 | 15 303,491 | 43,241° | 59,698° | 3 540,9 lm (intégré) |

Écart pic et cd(0,0) vs référence indépendante : **0,0000 %**.

LDT Prolicht E30-0019 / Ingemann (Viso LabSpion, 26/09/2019) : 20 × 37, flux **5 134 lm**,
cd(0,0) **1 386,807 cd**, pic **1 424,527 cd** à 89,67°. Le faisceau/champ calculé (89,673° / 148,853°)
n'a pas de sens physique pour ce luminaire orienté vers le haut : il est seulement tracé.

## 6. Validation ± 3 % sur 5 projecteurs

Protocole : MF = 1, aucune occlusion, aucune lumière ambiante, un point par cas ; distances et angles
choisis sur des **nœuds exacts** des tables. Référence : `Tests/Tools/photo_reference.py`, parseur
Python distinct (lecture des mêmes fichiers, calcul `I·cosθ/d²`) ; les points sont à
(0°, 0°), (γ, 0°), (γ, azimut) et (2γ, 0°).

| Projecteur | d | Point 0 mesuré / réf. | Point 1 mesuré / réf. | Point 2 mesuré / réf. | Point 3 mesuré / réf. |
|---|---:|---:|---:|---:|---:|
| Source Four 19° | 5 m | 9 633,685 / 9 633,683 | 6 043,797 / 6 043,781 | 7 008,750 / 7 008,735 | 186,771 / 186,771 |
| Source Four 36° | 5 m | 4 017,751 / 4 017,751 | 2 151,281 / 2 151,283 | 2 173,091 / 2 173,092 | 59,843 / 59,843 |
| Source Four PAR NSP | 4 m | 21 679,459 / 21 679,453 | 8 125,480 / 8 125,527 | 7 484,894 / 7 484,937 | 758,472 / 758,473 |
| Fresnel spot | 6 m | 3 496,370 / 3 496,369 | 312,910 / 312,909 | 318,226 / 318,226 | 0,000 / 0,000 |
| ColorSource PAR ML | 3 m | 1 700,388 / 1 700,388 | 1 566,115 / 1 566,115 | 906,604 / 906,604 | 856,367 / 856,367 |

**Écart maximal mesuré sur 20 points : 0,0006 %** (limite demandée 3 %). Les valeurs en lux sont
identiques à 3 décimales près ; l'écart vient de l'arrondi flottant, pas d'un ajustement.

## 7. Somme multi-sources

10 ColorSource PAR ML à 3 m, positions et dimming différents, toutes visant l'origine :
**4 605,435 lx** au total (moyenne 460,543 lx/source), égal à la somme des contributions
individuelles à 1e-4 relatif près. 10 copies identiques donnent exactement 10 × la contribution
simple : pas de saturation, pas d'écrêtage.

## 8. Cartographie, occlusion, performance

Grille 91 × 91 (pas 10 cm, 9 m de côté), Source Four 36° à 5 m, MF 0,8 :
min **0,000 lx**, moyenne **139,159 lx**, max **3 286,302 lx**, CSV **190 042 octets**.
Les fausses couleurs sont une rampe log entre 1 lx et `MaxLux` (bleu → vert → rouge), avec
6 bandes de légende.

Occlusion testée par delegate : moitié `x < 0` bloquée à 0, moitié éclairée identique à la
cartographie sans occlusion. Le delegate reçoit source, point, index de source et transmet un
facteur [0,1] ; un retour `false` ignore la source pour cet échantillon.

Performance CPU, une source, 100 000 échantillons (400 × 250, pas 5 cm) :
**24,78 ms** (4 034 910 échantillons/s), sous la limite de 200 ms. Mesure `FPlatformTime::Seconds`
autour de `FScenoLuxMapper::Map`, aucune occlusion liée.

## 9. Export CSV et cohérence avec l'affichage

CSV UTF-8 avec BOM, en-têtes `x_cm,y_cm,lux`, lignes `# source=…; maintenance_factor=…;
echantillons=…` et `# hypotheses=…`. Les valeurs sont formatées en `%.3f`. Test : 8 281 lignes de
données pour une grille 91 × 91, première valeur **identique caractère pour caractère** à
`Grid.SampleLux(0,0)` et `Panel.Stats.LuxAtPoint` = échantillon central. Le facteur de maintenance
est linéaire : `RescaleMaintenance(0,8 → 0,4)` divise les lux par 2 exactement.

## 10. IES invalides

Cinq cas rejetés avec message explicite (test `Sceno.Photo.Ies.Invalid`) :

- en-tête absent → `IES : en-tete IESNA absent (premiere ligne : 'NOTIES')` ;
- `TILT=ext.ies` → `IES : TILT externe 'ext.ies' non supporte (donnees hors fichier)` ;
- matrice tronquée → `IES : fichier tronque (angles et intensites : 1 valeurs manquantes)` ;
- multiplicateur nul → `IES : multiplicateur invalide (doit etre > 0)` ;
- angles non croissants → `IES : angles verticaux non croissants`.

## 11. Matériau `M_ScenoFalseColor`

Créé par `Sceno.CreateFalseColorMaterial` (`UMaterialFactoryNew` + `UMaterialEditingLibrary`),
domaine Surface, non éclairé, deux faces, sortie émissive. Paramètres scalaires `Lux` (défaut 100) et
`MaxLux` (défaut 1 000) ; code HLSL (extrait, couleurs en constantes dans le code) :

```hlsl
float denom = log10(max(MaxLux, 10.0));
float t = saturate(log10(max(Lux, 1.0)) / max(denom, 1.0));
float3 c = t <= 0.5 ? lerp(bleu, vert, t*2) : lerp(vert, rouge, (t-0.5)*2);
return c;
```

Asset sauvegardé : `Content/Materials/M_ScenoFalseColor.uasset` (7 002 octets). Le log
`Saved/Logs/ScenoFalseColor.log` ne contient ni `Failed to compile` ni erreur matériau. Le matériau
n'est encore appliqué à aucun acteur : c'est un asset prêt à l'emploi.

## 12. Build, tests, reproductibilité

- Build : `ScenoSuiteEditor Win64 Development`, **5,24 s**, 0 erreur.
- Campagne `Automation RunTests Sceno` : **90 tests, 90 succès, 0 échec** (81 existants + 9 nouveaux),
  log `Saved/Logs/ScenoTestsStep16.log`.
- Nouveaux tests : `Ies.RealFixtures`, `Ies.Invalid`, `Ldt.RealFixture`, `Calc.FiveFixtures`,
  `Calc.Units`, `Calc.MultiSource`, `Map.Grid`, `Map.Performance`, `Ui.FalseColor`.
- Référence : `python Tests/Tools/photo_reference.py`.
- Matériau : `UnrealEditor-Cmd.exe ScenoSuite.uproject -ExecCmds="Sceno.CreateFalseColorMaterial"
  -ScenoExitWhenDone -unattended -nosplash -log -abslog=Saved/Logs/ScenoFalseColor.log`.

## 13. Limites affichées par l'API

Pas d'éclairage indirect, pas de rebond, pas de diffusion atmosphérique, pas de couleur spectrale ;
occlusion uniquement fournie par l'appelant ; MF uniforme par cartographie ; intensités hors table
bornées aux extrêmes ; TILT externe refusé ; validation physique au luxmètre non réalisée.

## 14. Ce qui reste à brancher

**Base (ScenoData)** : aucune colonne photométrique dans `fixture_type` (le `gdtf_blob` et
`modes_json` existent mais ne sont pas lus pour l'IES/LDT) ; aucun stockage des fichiers IES/LDT ;
`fixture` ne persiste que `pos_*` et `rot_*`, sans axe de visée explicite ni état optique
(zoom/frost/iris/gobo), sans dimming ni MF ; aucun dépôt ne convertit une ligne `fixture` en
`FScenoPhotoSource` ; les résultats (grille, CSV) ne sont pas persistés. La structure de rigging
(`FScenoStructure`) n'a elle-même aucun binding base.

**Scène 3D** : aucun acteur/composant ne porte la photométrie ; `M_ScenoFalseColor` n'est utilisé par
aucun MID ; aucune surface d'échantillonnage (mesh/grille) n'est créée ; l'occlusion n'est pas liée à
`UWorld` ; aucun tick/AsyncTask ne pilote la mise à jour ; le panneau n'a pas de widget Slate ; le
CSV n'a pas de bouton. Le pont `UScenoBeamComponent` → source reste à écrire : position/forward via
le transform, `Optics.Candelas` n'est qu'une valeur scalaire (pas une distribution), `Frost` est
0 = clair alors que `FrostTransmission` attend 1 = clair, et `GoboSlot` n'a pas de transmission.
