# Conventions — unités, repère, versionnage

Étape **E02** du plan [`App.md`](../App.md). Applique les décisions **D3** (unités et repère) et **D9** (versionnage).

Ce document décrit une règle unique, l'API qui la fait respecter, les endroits déjà
convertis, et la dette qui reste. Les valeurs marquées **vérifié** ont été constatées
dans le code par recherche (`grep`), pas de mémoire.

---

## 1. La règle

**Le métier raisonne en mètres (SI, `double`). Unreal raisonne en centimètres.**

- Tout ce qui calcule, persiste, s'échange sur le réseau, ou s'affiche dans un rapport
  est en **mètres**.
- Tout ce qui est donné au moteur (position d'acteur, rayon d'atténuation, échelle,
  paramètre Niagara, composant de scène) est en **centimètres Unreal**.
- Le passage de l'un à l'autre se fait **uniquement** à la frontière, via
  `ScenoUnits::`.

Conséquence directe : **aucun facteur 100 en dur** dans le code métier. Un `* 100`
ou `/ 100` hors de `ScenoUnits.h` est une erreur de convention, sauf pourcentage
(voir §6 pour les exceptions justifiées).

### Tableau des unités

| Grandeur | Unité métier | Unité Unreal | Conversion |
|---|---|---|---|
| Position `x, y, z` | m (`double`) | cm | ×100 / ÷100 |
| Distance, rayon, longueur | m | cm | ×100 / ÷100 |
| Dimension d'un plan, cotation | m (saisie en mm possible) | cm | via mm |
| Flèche de poutre, épaisseur de paroi | mm | — | ÷1000 |
| Focale optique (zoom projecteur) | mm | mm | **aucune** |
| Angles (pan, tilt, cône, rotation) | degré | degré | **aucune** |
| Intensité lumineuse | candela | candela (`SetIntensity`) | aucune |
| Éclairement / flux | lux / lumen | lux / lumen | aucune |
| Température de couleur | K | K | aucune |
| Masse (charges, ponts, contrepoids) | kg | — | aucune |
| Temps | s | s (ms pour les profils de rendu) | suffixe obligatoire |
| DMX | entier 0–255 | — | aucune |
| Fréquence | Hz | Hz | aucune |

### Nommage

- Une valeur dont l'unité n'est pas évidente porte son suffixe : `FocusDistanceM`,
  `PointSizeCm`, `SafeRadiusM`, `TimeMs`. Les suffixes admis sont `M` (mètres),
  `Cm`, `Mm`, `Kg`, `Deg`, `Ms`, `S`, `Hz`.
- Une valeur en mètres peut rester sans suffixe **si** son type ou son contexte la
  rendent non ambiguës (ex. `FScenoFixture::Location` est documentée en mètres, cf. §5).
- Pas de suffixe inventé : si l'unité est incertaine, c'est le signe qu'il faut la
  nommer.

---

## 2. Où se trouve la frontière

La conversion a lieu à ces endroits, et nulle part ailleurs :

1. **Acteurs et composants Unreal** : `SetActorLocation`, `SetAttenuationRadius`,
   `SetWorldScale3D`, `SetRelativeLocation`, paramètres de matériau et de Niagara.
2. **Construction de `FVector` destinés au moteur** (maillage, debug draw, géométrie
   de scène).
3. **Entrées/sorties vers le moteur** : `UScenoSceneSubsystem::SpawnEntity`,
   `AttachEntity`, `SyncSceneFromCache` (à faire lors de la scission runtime/éditeur).
4. **Persistance** : les colonnes `pos_x/pos_y/pos_z` — état actuel en cm, dette
   documentée au §5.

Ne sont **pas** des frontières : les calculs photométriques, la mécanique des ponts,
les cotations de plan, les protocoles réseau (PSN, sACN, Art-Net), les rapports.

---

## 3. L'API

Fichier : `Plugins/ScenoCore/Source/ScenoCore/Public/ScenoUnits.h`
(le plan disait `config/ScenoUnits.h` ; un module Unreal ne peut exposer un en-tête
public que depuis son dossier `Public/`, d'où cet emplacement — l'esprit du plan est
respecté).

Espace de noms `ScenoUnits` :

| Fonction / constante | Rôle |
|---|---|
| `CentiPerMeter` (= 100.0) | facteur unique m → cm |
| `MilliPerMeter` (= 1000.0) | facteur unique m → mm |
| `MilliPerCenti` (= 10.0) | mm → cm |
| `ToUe(double|float) -> double|float` | mètres métier → cm Unreal |
| `FromUe(double|float) -> double|float` | cm Unreal → mètres métier |
| `MilliToMeters`, `MetersToMilli`, `MilliToUe` | conversions millimétriques |
| `VectorToUe`, `VectorFromUe` | `FVector` position/dimension |
| `Vector2DToUe`, `Vector2DFromUe` | `FVector2D` (plans, feuilles) |
| `RotationToUe`, `RotationFromUe` | identité : angles déjà en degrés |

Toutes les fonctions sont `FORCEINLINE` : aucune dépendance de lien, aucun coût à
l'exécution, `ScenoUnits.h` peut être inclus par n'importe quel module qui dépend
déjà de `ScenoCore` (ScenoData, ScenoCAD, ScenoPhotometry, ScenoVolumetrics,
ScenoRender, ScenoUI, ScenoSuite).

---

## 4. Sites de conversion convertis en E02

Constatés par `grep`, remplacés par les helpers :

| Fichier | Avant | Après |
|---|---|---|
| `Plugins/ScenoCore/.../UScenoBeamComponent.cpp` | `FocusDistance * 100.f` | `ScenoUnits::ToUe(Optics.FocusDistance)` |
| `Plugins/ScenoCore/.../UScenoLaserComponent.cpp` | `PointSizeCm / 100.f` | `ScenoUnits::FromUe(PointSizeCm)` |
| `Plugins/ScenoCore/.../Tracking/ScenoTrackingSample.h` | `MapAxisToUnreal(...) * 100.0` | `ScenoUnits::VectorToUe(MapAxisToUnreal(...))` |
| `Plugins/ScenoPhotometry/.../ScenoPhotometry.cpp` | `DistanceCm / 100.f` | `ScenoUnits::FromUe(DistanceCm)` |
| `Plugins/ScenoPhotometry/.../ScenoLuxSurfaceActor.cpp` | `Max(WidthCm,1.f) / 100.f` (×2) | `ScenoUnits::FromUe(FMath::Max(...))` |
| `Plugins/ScenoVolumetrics/.../ScenoPyroSystemBuilder.cpp` | `SafetyRadiusM * 100.f` | `ScenoUnits::ToUe(Spec.SafetyRadiusM)` |

Aucune dépendance de module ajoutée : tous ces modules dépendaient déjà de
`ScenoCore` (vérifié dans les `*.Build.cs`).

### 4.1 Sites restants, volontairement non convertis

| Fichier | Occurrence | Raison |
|---|---|---|
| `Plugins/ScenoVector/.../ScenoProjection.cpp` (`OffsetCm / 100.0`) | affichage d'un décalage en mètres | `ScenoVector` ne dépend pas de `ScenoCore` ; ajouter cette dépendance à un module de calcul pur pour un seul affichage serait disproportionné. À traiter quand `ScenoUnits` sera déplacé dans un module de base, ou en passant le décalage déjà en mètres. |

Les autres occurrences de `* 100.` restantes sont toutes des pourcentages (taux CPU,
utilisation de pont, densité de plan, perte de paquets) : elles relèvent du §6.

---

## 5. Dette connue : la base stocke encore des centimètres

**Vérifié**, et important à savoir avant de lire ou d'écrire la base :

- `FScenoFixture::Location` est un `FVector` **en espace Unreal**, donc en cm.
- `ScenoFixtureRepo.cpp` lie `Fixture.Location.X/Y/Z` directement aux paramètres
  `:px/:py/:pz` (aucune conversion), et relit les colonnes dans `FVector(...)`.
- `ScenoFixtureCache.cpp` relit `pos_x` dans `Location.X` de la même façon.
- Le DDL (`001_init.sql`) déclare `pos_x/pos_y/pos_z REAL` sans unité : rien dans le
  schéma ne l'indique, seul ce document le fixe.

Donc aujourd'hui : **`pos_x/y/z` sont en centimètres**. Corollaire immédiat :

> Ne pas appliquer `FromUe` en lisant la base. Le faire diviserait toutes les
> positions par 100 et sortirait la scène du plateau.

Passer la persistance en mètres (cible de D3) demande une **migration de données**,
pas un simple changement de code :

1. migration `005_units_meters.sql` : `UPDATE fixture SET pos_x = pos_x / 100.0, ...` ;
2. conversion dans le repo (écriture `ToUe`, lecture `FromUe`) ;
3. test d'aller-retour base → `FScenoFixture` → base sur une fixture à 3,5 m.

Tant que ces trois points ne sont pas faits, la vérité terrain reste « cm en base »,
et ce document le dit plutôt que de laisser croire à une conversion déjà faite.

---

## 6. Exceptions justifiées

Un facteur **100** peut apparaître hors de `ScenoUnits.h` dans deux cas seulement :

- **Pourcentage** : `Utilization * 100.0` (rapports de rigging), `Density * 100.0`
  (plan), taux CPU. Ce n'est pas une longueur.
- **Taille d'une référence de maillage** : une constante qui décrit un asset
  (« la sphère de référence mesure 1 m »), pas l'unité du monde. À écrire sous forme
  de constante nommée, jamais en littéral au milieu d'un calcul.

Toute autre occurrence doit être convertie ou justifiée en commentaire.

---

## 7. Repère

Décision D3, à appliquer à partir de E01/E11 :

- **Z vers le haut**, main gauche, comme Unreal (aucun retournement d'axe).
- **Origine au centre de la scène** (au sol, `Z = 0` = plancher).
- **`+X` = face public** (la scène regarde le public vers `+X`).
- Mètres pour les coordonnées métier, donc une scène de 20 m de large va de
  `X = -10` à `X = +10` et non de `-1000` à `+1000`.

Les changements de repère des protocoles de tracking (PSN, Y-up, main droite) sont
traités séparément dans `ScenoTrackingSample.h` : ils restent des conversions
d'orientation, exprimées en mètres puis converties en cm à la sortie.

---

## 8. Vérification

Test d'automation, exécuté par la suite `Sceno` existante :

| Test | Ce qu'il prouve |
|---|---|
| `Sceno.Units.RoundTrip` | `FromUe(ToUe(3.5)) == 3.5` à 1e-6 ; aller-retour stable de 0 à 1e6 m ; facteurs figés |
| `Sceno.Units.Vectors` | `FVector` et `FVector2D` m ↔ cm, mm ↔ m ↔ cm, neutralité des angles |

Fichier : `Plugins/ScenoCore/Source/ScenoCore/Private/Tests/ScenoUnitsTests.cpp`

Commande (résultat à reporter dans `Tests/Perf/` ou dans le message de livraison) :

```
UnrealEditor-Cmd.exe "<projet>/ScenoSuite.uproject" \
  -ExecCmds="Automation RunTests Sceno.Units; Quit" -unattended -nopause -nosplash -log
```

Critère d'acceptation E02 : les deux tests passent, et
`grep -rn "\* *100\.\|/ *100\." Plugins Source` ne renvoie que les exceptions du §6.

**Résultat mesuré le 2 décembre 2026** (rapport `Saved/Automation/Units/index.json`) :

- `Sceno.Units.RoundTrip` : **Success**
- `Sceno.Units.Vectors` : **Success**
- suite `Sceno` complète : **103 tests, 103 Success, 0 échec** (101 avant E02 + 2)
- build `ScenoSuiteEditor Win64 Development` : **exit 0**, 36,6 s

`grep` sur `Plugins Source` ne laisse que : 5 pourcentages (perte de paquets, utilisation
de pont, écart de mesure, densité de plan) et 1 conversion d'affichage dans
`ScenoProjection.cpp` (§4.1). Plus aucun facteur de longueur en dur dans le code métier.

---

## 9. Versionnage

Le dépôt git est initialisé à la racine du projet (`ScenoSuite.uproject`).

**Versionné** : `Source/`, `Plugins/*/Source` et ressources texte des plugins,
`Config/`, `Content/` (`.uasset`/`.umap`, 2,4 Mo), `Tests/` (fixtures IES/LDT/MVR,
rapports de perf), `Docs/`, `SDK/` (sources et scripts), `Marketplace/` (sources),
`Tools/`, `App.md`, ce document, `.gitignore`.

**Ignoré** (produit par un build ou une session d'éditeur, plusieurs Go) :
`Binaries/`, `Intermediate/`, `Saved/`, `DerivedDataCache/` — y compris dans chaque
plugin —, `Packaged/`, `StagedBuilds/`, les `.pak/.utoc/.ucas`, les fichiers de
solution et d'IDE, les objets et symboles de compilation, les journaux.

Règles :

- Un commit = une étape du plan, message en français décrivant le *pourquoi*.
- Ne jamais committer un fichier de `Saved/` (journaux, captures, bases SQLite de
  travail) ni un secret (clé de signature, jeton).
- Les `.uasset` sont binaires : pas de fusion possible, d'où la règle « un seul
  poste modifie un asset à la fois » (D8, mono-poste pour la v1).
