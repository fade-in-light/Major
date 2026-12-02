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

### 4.1 Deux sites supplémentaires (ScenoVector)

`ScenoProjection.cpp` (décalage de coupe) et `ScenoDimension.cpp` (entraxe) affichaient
un texte en mètres à partir de valeurs en cm. Ils utilisent maintenant `FromUe`.
`ScenoVector` dépendait déjà de `ScenoData`, donc transitivement de `ScenoCore` ;
la dépendance `ScenoCore` a été rendue **explicite** dans son `Build.cs` plutôt que
de compter sur un héritage implicite d'en-têtes.

Il ne reste donc plus aucune conversion de longueur en dur hors de `ScenoUnits.h`.
Les occurrences de `* 100.` restantes sont toutes des pourcentages (taux CPU,
utilisation de pont, densité de plan, perte de paquets, écart photométrique) :
elles relèvent du §6.

---

## 5. La base stocke des mètres (fait en E02)

Trois étages, trois représentations, et une seule conversion par sens :

| Étage | Représentation | Conversion |
|---|---|---|
| Acteur Unreal, composant, scène | cm (`FVector` d'engine) | à la frontière Unreal (`ToUe`) |
| `FScenoFixture::Location`, cache, change set | cm (espace acteur) | — |
| Colonnes `pos_x/y/z` en base | **m** (`REAL`) | `FromUe` en écriture, `ToUe` en lecture |

Points vérifiés dans le code :

- `ScenoFixtureRepo.cpp` écrit `ScenoUnits::FromUe(Fixture.Location.X)` dans `:px`
  et relit `ScenoUnits::ToUe(...)` de `pos_x` : aller-retour à 1e-2 cm près.
- `ScenoChangeApplier.cpp` est **le seul autre écrivain** de la base : sa fonction
  `ToDatabaseValue` convertit `pos_x/pos_y/pos_z` et rien d'autre. Les valeurs du
  change set restent donc en cm, comme le cache et les acteurs.
- Migration `005_units_meters.sql` : `UPDATE fixture SET pos_x = pos_x / 100.0, ...`.
  Elle est atomique (une migration = un fichier, une transaction) et sans effet sur
  une base neuve, qui n'a aucune ligne.
- Les **angles** (`rot_pitch/yaw/roll`) restent en degrés, et `cable.length_m` était
  déjà en mètres : ni l'un ni l'autre ne bouge.

### Deux pièges

- **Ne jamais écrire une position en cm dans une base v4** : la migration 005 la
  diviserait une seconde fois par 100. Un test qui simule une ancienne base doit donc
  écrire ses lignes en SQL brut (`Sceno.Data.Migrate.PreservesData` le fait) ; le repo
  actuel écrit toujours le format courant.
- `FScenoFixture::Location` reste en **centimètres** : c'est l'espace des acteurs, pas
  l'espace de la base. Un lecteur ne doit pas appliquer `FromUe` sur cette structure.

### Vérification

| Test | Ce qu'il prouve |
|---|---|
| `Sceno.Data.Units.PositionRoundTrip` | 3,5 m écrit en base donnent `3.5` dans `pos_x` (lecture SQL brute), et la fixture relue est à 350 cm |
| `Sceno.Data.Units.MigrateCentimeters` | une base v4 contenant 350 / 25 / 400 devient 3,5 / 0,25 / 4,0 ; les angles et le nombre de fixtures ne changent pas |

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

**Résultat mesuré le 2 décembre 2026** (rapport `Saved/Automation/E02/index.json`) :

- `Sceno.Units.RoundTrip`, `Sceno.Units.Vectors` : **Success**
- `Sceno.FixtureNaming.Label`, `.EdgeCases`, `.WellFormed`, `.Legacy` : **Success**
- `Sceno.Data.Units.PositionRoundTrip`, `Sceno.Data.Units.MigrateCentimeters` : **Success**
- suite `Sceno` complète : **109 tests, 109 Success, 0 échec**
  (101 avant E02, +2 unités, +4 nommage, +2 persistance)
- **build à blanc** (`Binaries/` et `Intermediate/` supprimés, projet et 14 plugins) :
  **exit 0**, 27 compilations, 30 liens, 96,7 s, 1 DLL éditeur et 14 DLL plugins

`grep -rn "\* *100\.\|/ *100\."` sur `Plugins Source` ne laisse que des pourcentages
(taux CPU sACN/Art-Net, perte de paquets, utilisation et ratio de pont, écart de
mesure photométrique, densité de plan). Plus aucun facteur de longueur en dur.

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

### 9.1 Règle de nommage imposée par l'unity build

Unreal compile plusieurs `.cpp` d'un même module dans un seul fichier (unity
build). Les helpers placés dans un `namespace { ... }` anonyme sont donc **dans la
même portée** d'un fichier à l'autre : deux fichiers du même module ne peuvent pas
définir le même nom (`SetError`, `ReadBE16`, `Gravity`, `LogScenoUI`...), même si
c'est du C++ valide fichier par fichier.

Règle : **tout helper de portée fichier porte un nom unique dans son module**, de
préférence suffixé par son domaine (`ReadBE16_Sacn`, `SetLdtError`,
`LogScenoUIWorkspace`). Corollaire : un `DEFINE_LOG_CATEGORY_STATIC` ne peut
exister qu'une fois par module ; pour un second fichier, créer une catégorie
distincte.

Ce défaut était latent : le projet ne se compilait qu'en incrémental, et un build
complet (déclenché par un changement de `Build.cs`) révélait 20 collisions dans
ScenoCore, ScenoPhotometry, ScenoVolumetrics, ScenoRigging, ScenoLayout et ScenoUI.
Elles ont été corrigées en renommant le symbole dans le fichier fautif, sans
toucher aux signatures.

La même règle vaut pour les catégories de journalisation : **une seule définition par
catégorie dans tout le projet**, dans le module propriétaire. Voir [`Logs.md`](Logs.md).

### 9.2 Frontière runtime / éditeur

Décision D1 (`App.md` §3) : l'application livrée est la cible `ScenoSuite` (modules
`Runtime`) ; l'éditeur est l'atelier de production.

> Aucun module `Runtime` ne dépend de `UnrealEd`, `LevelEditor`, `ToolMenus`,
> `EditorStyle`, ne lit `GEditor` ni `GEditorLayoutIni`.

Ce qui a besoin de l'éditeur passe par un `#if WITH_EDITOR` local, ou vit dans un
module de type `Editor`. Trois API piègent parce qu'elles ont l'air ordinaires :

| API | Statut réel |
|---|---|
| `IConsoleManager`, `FActorSpawnParameters` | **runtime** (Core / Engine) — pas un problème |
| `AActor::GetActorLabel` / `SetActorLabel` | éditeur seulement → `ScenoActorLabel::Of(Actor)` pour les messages, `#if WITH_EDITOR` pour les labels posés |
| `GEditor`, `ULevelEditorSubsystem`, `UNiagaraScript::GetLastCompileStatus`, `FAppStyle` | éditeur seulement |

Le contrôle qui empêche la dette de revenir, à lancer avec le build éditeur :

```
Build.bat ScenoSuite Win64 Development -Project="<projet>/ScenoSuite.uproject"
```

Il doit rester à `exit 0`. Les erreurs qu'il révèle ne sont pas théoriques : le premier
passage a trouvé 5 fichiers (labels d'acteur, état de compilation Niagara), corrigés en
`#if WITH_EDITOR` ou via `ScenoActorLabel`.

Règles de versionnage :

- Un commit = une étape du plan, message en français décrivant le *pourquoi*.
- Ne jamais committer un fichier de `Saved/` (journaux, captures, bases SQLite de
  travail) ni un secret (clé de signature, jeton).
- Les `.uasset` sont binaires : pas de fusion possible, d'où la règle « un seul
  poste modifie un asset à la fois » (D8, mono-poste pour la v1).

---

## 10. Nommage des fixtures

Trois identifiants coexistent. Les confondre est la source des doublons d'acteurs :

| Identifiant | Rôle | Forme | Persisté |
|---|---|---|---|
| `FScenoFixture::Id` | identité métier (D4) | GUID `3f2a1b0c-9f1e-4a2b-8c3d-0123456789ab` | oui (colonne `id`) |
| `TypeId` | type de projecteur | jeton de palette : `moving-head`, `par-led`, `profile`, `strobe` | oui (colonne `type_id`) |
| label d'acteur | affichage dans l'éditeur | `Fixture_<type>_<id tronqué à 8>` | **non**, dérivé |

### Format du label

```
Fixture_<type>_<suffixe>
```

- `type` = `TypeId` normalisé : espaces, `/`, `\` et `_` deviennent `-` ; valeur vide →
  `fixture`.
- `suffixe` = caractères **alphanumériques** de l'identifiant, tronqués à **8** ;
  identifiant vide ou illisible → `unknown`.
- Pour un GUID au format `DigitsWithHyphens`, le suffixe est exactement `Id.Left(8)` :
  les labels déjà en scène ne changent pas (vérifié par test).

| Type | Identifiant | Label |
|---|---|---|
| `moving-head` | `3f2a1b0c-9f1e-4a2b-8c3d-0123456789ab` | `Fixture_moving-head_3f2a1b0c` |
| `profile` | `abc` | `Fixture_profile_abc` |
| *(vide)* | `abc123` | `Fixture_fixture_abc123` |
| `strobe` | *(vide)* | `Fixture_strobe_unknown` |

### Pourquoi dérivé et jamais saisi

Le label sert à **retrouver** un acteur déjà créé quand la fenêtre est rouverte
(`SyncSceneFromCache`). Un compteur (`Fixture_<type>_<00>`) ne survit pas à la
fermeture : au redémarrage, la même fixture recevait un second label et donc un
second acteur. Le label dérivé de l'identité persistée est stable, donc rejouable.

Avant E02, le dépôt utilisait un compteur et la relecture un suffixe d'identifiant :
les deux conventions sont maintenant remplacées par `ScenoFixtureNaming::MakeLabel`
aux deux endroits.

### Reprise des scènes enregistrées avant E02

Les acteurs créés avant la convention portent `Fixture_<type>_<compteur>` (deux
chiffres). Sans reprise, la première ouverture d'une ancienne scène créerait des
acteurs en double.

Dans `SyncSceneFromCache`, après l'échec de la recherche par label neuf :

1. parcours des acteurs du monde ;
2. un acteur est repris si `ScenoFixtureNaming::IsLegacyLabelFor(Label, TypeId,
   ActorLocation, FixtureLocation)` : ancien format, **même type**, position à 1 cm ;
3. il est **renommé** au format neuf puis relié au cache, au lieu d'être dupliqué.

La comparaison se fait en centimètres des deux côtés : le change set et l'acteur sont
en espace acteur, et la valeur du cache a déjà été convertie en cm par le repo.

Limites assumées :

- la reprise s'appuie sur la position : un ancien acteur déplacé de plus d'1 cm à la
  main dans l'éditeur ne sera pas repris (il ne peut pas l'être sans identifiant) ;
- un acteur résiduel dont la fixture n'existe plus en base peut être repris par une
  autre fixture du même type au même endroit ; l'identité métier reste la base.

### Limite assumée

Le suffixe fait 32 bits : deux fixtures dont les identifiants partagent leurs 8
premiers caractères alphanumériques auraient le même label. Cela n'affecte que
l'affichage et la recherche d'acteur ; l'identité métier reste le GUID complet, et
un doublon éventuel ne duplique aucune donnée en base.

Un identifiant de fixture **court et numérique sur 2 chiffres** serait confondu avec un
ancien compteur. Les identifiants de l'application sont des GUID : le cas ne se
présente pas, et la position doit de toute façon correspondre à 1 cm près.

### Vérification

| Test | Ce qu'il prouve |
|---|---|
| `Sceno.FixtureNaming.Label` | format exact, suffixe = `Id.Left(8)`, stabilité, deux identifiants → deux labels, normalisation du type |
| `Sceno.FixtureNaming.EdgeCases` | identifiant court, vide, illisible ; type vide ; tous les labels produits sont conformes |
| `Sceno.FixtureNaming.WellFormed` | la garde refuse les labels construits à la main hors convention |
| `Sceno.FixtureNaming.Legacy` | un ancien label est reconnu au type et à la position ; un label neuf, un autre type ou un autre emplacement ne le sont pas |

Code : `Plugins/ScenoData/Source/ScenoData/Public/Repo/ScenoFixtureNaming.h`
