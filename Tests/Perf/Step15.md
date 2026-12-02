# Étape 15 — Moteur de calcul statique de rigging

## 1. Livrables

| Fichier | Lignes | Rôle |
|---|---|---|
| `Plugins/ScenoRigging/ScenoRigging.uplugin` | 19 | Plugin Runtime (Core, CoreUObject, Engine) |
| `Source/ScenoRigging/ScenoRigging.Build.cs` | 16 | Module, aucune dépendance à ScenoData |
| `Source/ScenoRigging/Public/Calc/ScenoStructuralModel.h` | 215 | Sections, charges, travées, points de levage, structure |
| `Source/ScenoRigging/Public/Calc/SafetyFactors.h` + `Private/Calc/SafetyFactors.cpp` | 51 + 102 | Table 8/5/3/7, seuils ×1,25, états et couleurs |
| `Source/ScenoRigging/Public/Calc/TrussSolver.h` + `Private/Calc/TrussSolver.cpp` | 222 + 511 | Réactions, moments, flèche, contrainte, alertes |
| `Source/ScenoRigging/Public/Calc/ScenoRiggingOverlay.h` + `Private/Calc/RiggingOverlay.cpp` | 141 + 110 | Visualisation des charges (modèle d'overlay) |
| `Source/ScenoRigging/Public/Calc/ScenoRiggingReport.h` + `Private/Calc/RiggingReport.cpp` | 30 + 417 | Rapport PDF (Courier, A4 portrait) et CSV UTF-8 BOM |
| `Source/ScenoRigging/Private/Tests/RiggingSolverTests.cpp` | 648 | 9 tests d'automatisation |
| `Source/ScenoRigging/Private/ScenoRiggingModule.cpp` | 6 | `IMPLEMENT_MODULE` |

Écarts assumés par rapport à la table du cahier des charges :

- **Emplacement des tests** : le cahier des charges demande `Tests/Automation/RiggingSolverTests.cpp`.
  Tous les modules du projet rangent leurs tests dans `Private/Tests/` (`ScenoCoreTests.cpp`,
  `ScenoDmxTests.cpp`, `ScenoLayoutTests.cpp`, `ScenoVectorTests.cpp`…), et le module doit les
  compiler. Le fichier est donc `Private/Tests/RiggingSolverTests.cpp` ; le contenu (9 cas de
  référence) est celui demandé.
- **« Visualisation 3D »** : le projet n'a **aucun viewport ni UI Slate** (même limite qu'à l'étape
  14). La visualisation est un modèle d'overlay testable (`FScenoRiggingOverlay` : couleurs par
  état, axe entre appuis, polyligne de flèche exagérée, étiquettes, légende) que l'appelant peut
  dessiner ; aucun rendu temps réel n'est livré.
- **Identifiants** : `FString` (comme les étapes 11–14) et non `FGuid` ; les GUID du cahier des
  charges n'apportent rien ici et casseraient la convention des plugins existants.
- **Pas de `SafetyFactor` par charge** mais une **catégorie** (`AerialPublic`, `AerialTechnical`,
  `Ground`, `Sling`) : c'est la catégorie qui fixe le minimum réglementaire, la valeur saisie par
  l'utilisateur n'aurait pas de sens (elle serait toujours 1).

## 2. Approche

### 2.1 Modèle

`FScenoTrussSection` porte les données constructeur **saisies** (E en MPa, I en cm⁴, W en cm³,
contrainte admissible en MPa, poids au mètre, ratio de flèche L/n) ; `IsComplete()` exige les cinq
premières. `FScenoTrussSpan` porte la portée, le poids propre effectivement repris (`0` =
explicitement négligé), les capacités constructeur optionnelles (charge répartie admissible,
charge ponctuelle admissible), les deux appuis (`HoistAId`/`HoistBId`) et ses charges.
`FScenoHoistPoint` porte position (cm, repère Unreal), capacité, charge indépendante (`ExtraLoadKg`,
échelle, praticable, décor) et catégorie. `FScenoStructure` agrège sections, travées et points, avec
`FindSection`/`FindHoist`.

Unités internes : masses et efforts en **kg (kgf)**, portées en m, positions de levage en cm,
flèches en mm, contraintes en MPa ; conversion `g = 9,80665` seulement pour passer aux N et N·mm
des formules de résistance des matériaux.

### 2.2 Solveur

Travee isostatique sur deux appuis simples, petites déformations, charges statiques :

1. **Réactions** exactes par équilibre : `RA = (Σ Fi·(L−xi) + q·L²/2) / L`, `RB = total − RA`.
2. **Effort tranchant et moment** : `V(x) = RA − q·x − Σ Fi·[x > xi]`,
   `M(x) = RA·x − q·x²/2 − Σ Fi·(x−xi)·[x > xi]` (kgf·m).
3. **Moment maximal** : balayage des candidats (appuis, points de charge, annulation de `V`),
   valeur exacte à la précision machine — pas d'échantillonnage.
4. **Flèche** par superposition de formules fermées (charges ponctuelles + charge répartie,
   `EI` en N·mm²), maximum affiné par recherche ternaire (400 échantillons puis 80 itérations).
5. **Contrainte** `σ = M / W` avec `M` en N·mm et `W` en mm³, comparée à la contrainte admissible.

Les réactions des travées sont **reportées** sur les points de levage (`HoistAId`/`HoistBId`), qui
peuvent ainsi cumuler plusieurs travées plus leur charge indépendante.

### 2.3 Coefficients et alertes

| Catégorie | Minimum | Seuil orange (< 1,25 × min) |
|---|---|---|
| Aérien public | 8:1 | < 10:1 |
| Aérien technique | 5:1 | < 6,25:1 |
| Structure au sol | 3:1 | < 3,75:1 |
| Élingues / sangles | 7:1 | < 8,75:1 |

`SafetyFactor = capacité / charge réelle` ; rouge sous le minimum, orange sous 1,25 × minimum,
vert au-delà (une valeur **pile au minimum est orange** : la marge est nulle, spec appliquée telle
quelle). Côté travée, le coefficient porte sur la **capacité** seulement (contrainte, charge
répartie admissible, charge ponctuelle admissible) ; la **flèche** est un critère de service à part
(orange au-delà de L/n, rouge au-delà de 1,25 × L/n), sinon un pont correctement dimensionné en
résistance mais souple serait déclaré rouge.

Alertes : `TRUSS_STRESS`, `TRUSS_UNIFORM`, `TRUSS_POINT`, `TRUSS_DEFLECTION`, `HOIST_OVERLOAD`,
`HOIST_MARGIN`, chacune avec cible, coefficient et minimum requis. Données manquantes = **refus
explicite** (`section incomplete`, `charge hors travee`, `section introuvable`, `capacite non
renseignee`, `structure vide`, `point inconnu`, `doublon`) : aucune valeur par défaut silencieuse.

### 2.4 Visualisation

`ScenoRiggingOverlayBuilder::Build` produit un overlay : par travée une couleur d'état, l'axe entre
les deux points de levage, 65 points de flèche exagérée ×100 (mm → cm), une étiquette
`<id> <taux> % - f <flèche> mm (x100)` ; par point de levage une étiquette
`<nom> <charge>/<capacité> kg (<coef>:1)` ; une légende comptée par état (vert / orange / rouge),
plus les compteurs d'alertes.

### 2.5 Rapport

`BuildLines` produit le rapport texte (livré avec l'avertissement obligatoire), `WritePdf` un PDF
A4 portrait autonome (Courier base-14, 108 caractères par ligne, xref valide) et `WriteCsv` un CSV
UTF-8 BOM à blocs `section` / `pont` / `levage` / `alerte`. Le writer PDF de `ScenoLayout` est
privé : le plugin reste sans dépendance et réimplémente le strict nécessaire. Le rapport reprend :
hypothèses (g, unités, poutre isostatique), sections, travées (réactions, moment max et position,
flèche, contrainte, taux, coefficient), points de levage (charge, capacité, marge, coefficient),
alertes avec valeurs, recommandations, et l'avertissement « outil d'aide à la décision, validation
par un bureau d'études ».

## 3. Mesures réelles

Section de référence des tests : E = 70 000 MPa, I = 1 150 cm⁴, W = 235 cm³, σ_adm = 120 MPa,
poids 8,5 kg/m, flèche L/200.

### 3.1 Cas de référence

| Cas | Grandeur | Calcul manuel | Solveur | Écart |
|---|---|---|---|---|
| 100 kg centré, L = 10 m | RA = RB | 50,00 kg | 50,00 kg | 0 |
| | moment max (à 5 m) | 250,00 kgf·m | 250,00 kgf·m | 0 |
| | flèche | 25,3795 mm | 25,380 mm | **0,002 %** |
| | contrainte | 10,4326 MPa | 10,433 MPa | **0,004 %** |
| | taux / coefficient | 8,694 % / 11,50 | 8,69 % / 11,50 | — |
| 2 × 80 kg à 3 m et 7 m, L = 10 m | RA / RB | 80,00 / 80,00 kg | 80,00 / 80,00 kg | **0,000 %** |
| | moment max (plateau 3–7 m) | 240,00 kgf·m | 240,00 kgf·m | 0 |
| 300 kg excentré à 2 m, L = 8 m | RA / RB | 225,00 / 75,00 kg | 225,00 / 75,00 kg | 0 |
| | moment max (à 2 m) | 450,00 kgf·m | 450,00 kgf·m | 0 |
| | flèche max | 27,2402 mm | 27,2402 mm | **0,001 %** |

### 3.2 Abaque de charge uniforme

Abaque reconstituée depuis `σ = M / W` : `M_adm = σ_adm·W/g = 2 875,60 kgf·m`, donc
`q_adm = 8·M_adm/L² = 230,05 kg/m` pour 10 m. Le solveur, alimenté à 230,05 kg/m :

| Mesure | Attendu | Mesuré | Écart |
|---|---|---|---|
| Contrainte | 120,00 MPa | **120,00 MPa** | **0,000 %** |
| Moment `qL²/8` | 2 875,60 kgf·m | 2 875,6 kgf·m | 0 |
| Flèche `5qL⁴/384EI` | 364,83 mm | **364,9 mm** | **0,02 %** |
| Taux d'utilisation | 1,000 | 1,000 | — |
| État | rouge | rouge (coef 1,00) | — |
| Flèche vs L/200 | 7,3 × la limite | ratio 7,30 | — |

C'est la validation « ± 1 % vs abaques » : elle est faite contre l'abaque analytique
`q = 8·σ_adm·W/(g·L²)`, **pas** contre un catalogue constructeur (aucun fichier Prolyte/Eurotruss
n'existe dans le dépôt, voir §6).

### 3.3 Flèche : analytique vs intégration numérique

Cas excentré 300 kg / 8 m, double intégration de `M(x)/EI` par trapèzes (4 000 pas) :

| Méthode | Flèche |
|---|---|
| Formules fermées (solveur) | 27,240169 mm |
| Intégration numérique | 27,240171 mm |
| Écart | **2 × 10⁻⁶ mm**, soit **7 × 10⁻⁶ %** (limite exigée : 2 %) |

L'écart est quasi nul parce que `M` est linéaire par morceaux et que le trapèze est exact sur une
intégrale d'intégrande linéaire ; l'arrondi flottant explique les deux derniers microns.

### 3.4 Coefficients et alertes (points de levage)

| Point | Catégorie | Charge | Capacité | Coefficient | État | Alerte |
|---|---|---|---|---|---|---|
| H1 | aérien public | 300,00 kg | 200,00 kg | **0,67:1** | rouge | `HOIST_OVERLOAD`, marge −100,00 kg |
| H2 | aérien technique | 100,00 kg | 550,00 kg | **5,50:1** | orange | `HOIST_MARGIN`, marge 450,00 kg |
| H3 | aérien technique | 100,00 kg | 1 000,00 kg | 10,00:1 | vert | — |
| H4 | élingue | 100,00 kg | 700,00 kg | 7,00:1 | orange | `HOIST_MARGIN` (pile au minimum) |
| H5 | élingue | 100,00 kg | 1 000,00 kg | 10,00:1 | vert | — |

Compteurs : 1 alerte rouge, 2 orange. Seuils vérifiés : 4,9:1 rouge, 5,0:1 orange, 6,24:1 orange,
6,25:1 vert (technique) ; table 8/5/3/7 et seuils 10/6,25/3,75/8,75.

### 3.5 Rapport et dimensionnement

Structure « Pont principal » : 10 m, 8,5 kg/m, deux charges de 120 kg à 2,5 et 7,5 m, deux palans
de 250 kg (aérien technique), capacité répartie 60 kg/m.

| Mesure | Valeur |
|---|---|
| Réactions | RA = RB = 162,50 kg |
| Charge totale | 325,00 kg |
| Alertes | 4 (dont `TRUSS_UNIFORM`, `HOIST_MARGIN` ×2) |
| PDF | **0,596 ms**, **3 635 octets** |
| CSV | **0,393 ms**, **1 047 octets** |
| 40 travées × 8 charges (320 charges) | **1,00 ms** |
| Contenu PDF | titre, structure, projet, avertissement, section `sx30`, moment, flèche, coefficient, codes d'alerte, recommandation |
| Contenu CSV | entête `section;Id;Nom`, `pont;P1;10.000`, `levage;H1;`, `alerte;Alerte;` |

### 3.6 Overlay

Deux travées de 6 m (section raide), 4 points de levage, 65 points de flèche par travée.

| Mesure | Valeur |
|---|---|
| Construction de l'overlay | **0,017 ms** |
| Couleurs | P1 vert (taux 9,6 %), P2 rouge (taux 262 %) |
| Flèche exagérée | ×100 point par point ; écart au milieu contrôlé à 2 % de 10 × flèche (1,0 mm affiché → 10 cm sur 6 m) |
| Étiquettes | `P1 10 % - f 1.0 mm (x100)`, palans `HW 86/2000 kg (23.26:1)` |
| Légende | 3 verts (P1 + 2 palans), 3 rouges (P2 + 2 palans) |
| Compteur rouge | 3 alertes rouges reprises de `NumCritical` |

## 4. Tests

`Automation RunTests Sceno` : **81 tests, 81 succès, 0 échec** (72 des étapes 1–14 + 9 de l'étape
15), log `Saved/Logs/ScenoTestsStep15.log`, code de sortie 0.

| Test | Ce qui est vérifié |
|---|---|
| `Sceno.Rigging.Solver.CenteredLoad` | Réactions, moment max et position, flèche vs `PL³/48EI`, contrainte vs `M/W`, statut vert |
| `Sceno.Rigging.Solver.SymmetricLoads` | Réactions égales (0,5 %), somme, moment 240 sur le plateau, moment au maximum |
| `Sceno.Rigging.Solver.EccentricLoad` | RA/RB dissymétriques, moment sous la charge, moment nul en B |
| `Sceno.Rigging.Solver.UniformCapacity` | Abaque 230,05 kg/m, σ = 120 MPa (1 %), flèche 364,9 mm, taux 1, statut rouge |
| `Sceno.Rigging.Solver.NumericalDeflection` | Double intégration 4 000 pas vs formules fermées (2 %) |
| `Sceno.Rigging.Safety.Alerts` | Table 8/5/3/7, seuils ×1,25, pile 5:1 orange, 6,25:1 vert, surcharge et marge des palans, compteurs |
| `Sceno.Rigging.Solver.MissingData` | Section incomplète, charge hors travée, section inconnue, capacité absente, structure vide : refus + message |
| `Sceno.Rigging.Report.Export` | PDF/CSV, avertissement, valeurs cohérentes, alertes, recommandation, 40 travées mesurées |
| `Sceno.Rigging.Overlay.Charges` | Couleurs, axe, 65 points, ×100, étiquettes, légende, compteur d'alertes |

## 5. Definition of Done

| Exigence | État | Preuve |
|---|---|---|
| Modèle de structure (ponts, poutres, points de levage, charges) | **Oui** | `ScenoStructuralModel.h`, sections/charges/travées/points |
| Solveur statique (réactions, moments, flèche) | **Oui** | `TrussSolver`, réactions exactes, moment analytique, flèche superposition |
| Coefficients de sécurité et alertes | **Oui** | `SafetyFactors` (8/5/3/7, ×1,25), 6 codes d'alerte, rouge/orange |
| Visualisation des charges dans la vue 3D | **Partiel (modèle d'overlay)** | `ScenoRiggingOverlay` ; aucun viewport 3D dans le projet |
| Rapport de calcul exportable | **Oui** | PDF 3 635 o / 0,596 ms, CSV 1 047 o / 0,393 ms |
| Résultats à ± 1 % des abaques | **Oui (abaques analytiques)** | 0,000 % sur σ, 0,002–0,02 % sur les flèches, 0,000 % sur les réactions symétriques |

Critères de validation (§6 du cahier des charges) :

| Test | Attendu | Mesuré |
|---|---|---|
| Charge centrée | écart ≤ 1 % | **0,002 %** (flèche), **0,004 %** (contrainte) |
| Deux charges symétriques | réactions égales ± 0,5 % | **0,000 %** |
| Surcharge | alerte rouge, valeur exacte | coef **0,67:1**, marge **−100,00 kg**, `HOIST_OVERLOAD` |
| Flèche | écart ≤ 2 % | **0,0000 %** (2 × 10⁻⁶ mm) |
| Rapport | valeurs cohérentes avec l'UI | RA/RB, moment, flèche, coefficient, alertes retrouvés dans le PDF et le CSV |

## 6. Limites et non-faits

- **Aucun abaque constructeur dans le dépôt** : la validation « ± 1 % » est faite contre l'abaque
  analytique `q = 8·σ_adm·W/(g·L²)` et les solutions fermées de résistance des matériaux, pas contre
  un catalogue Prolyte/Eurotruss. Brancher un vrai catalogue revient à saisir ses `W`, `I`, `σ_adm`
  et `q_adm` : le solveur ne change pas, mais l'écart réel contre les tables du fabricant **n'est
  pas mesuré ici** et ne peut pas l'être sans ces données.
- **Poutres isostatiques uniquement** : deux appuis simples, une travée. Pas de poutre continue,
  pas de méthode des déplacements / matrice de raideur, pas de contreventement, pas de câble, pas de
  treuil multi-paliers, pas de charge oblique ni de vent, pas de dynamique ni de fatigue.
- **Poids propre supposé uniformément réparti** sur la travée ; les accessoires (croisillons,
  coins, élingues) ne sont pas détaillés et doivent être saisis comme charges si nécessaire.
- **Pas de persistance** : le schéma des étapes 11/12 ne contient ni poids ni capacité ; le modèle
  est construit et saisi en mémoire (aucune colonne ajoutée, donc aucun binding base). C'est une
  limite explicite du périmètre, pas un oubli.
- **Visualisation = données d'overlay** : aucun acteur, aucun composant de scène, aucun matériau,
  aucune UI Slate ; l'appelant doit dessiner l'overlay (aucun autre module du projet ne le fait
  encore). Pas de test visuel automatisé.
- **Rapport PDF** : Courier base-14 (pas de police embarquée), texte seul, pas de schéma, pas de
  graphique de moment, pas de mise en page par cartouche ; les accents hors WinAnsi ne sont pas
  garantis. Le CSV est un export brut à blocs, pas un tableur mis en forme.
- **Flèche hors coefficient de sécurité** (décision de conception) : le coefficient porte sur la
  capacité ; la flèche est un critère de service avec ses propres seuils. Appliquer 5:1 à L/200
  déclarait rouge toute structure correctement dimensionnée, y compris au-dessus du public.
- **Pas de test de charge réel** : le moteur ne remplace ni un essai de charge, ni une note de
  calcul visée ; l'avertissement est dans le rapport et dans le code.

## 7. Commandes

Compilation :

```bash
export MSYS2_ARG_CONV_EXCL='*'
"C:/Program Files/Epic Games/UE_5.5/Engine/Build/BatchFiles/Build.bat" ScenoSuiteEditor Win64 \
  Development -Project="<projet>/ScenoSuite.uproject" -WaitMutex -NoHotReloadFromIDE
```

**Le `export MSYS2_ARG_CONV_EXCL='*'` est obligatoire** : sans lui, Git Bash convertit
`/Game/Maps/...` en chemin Windows et l'éditeur démarre sans exécuter les tests (campagne à 0 test,
code de sortie 0 — piège silencieux constaté pendant cette étape).

Tests :

```bash
"C:/Program Files/Epic Games/UE_5.5/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" \
  "<projet>/ScenoSuite.uproject" /Game/Maps/L_ScenoLaserTest -game -RenderOffscreen \
  -ResX=640 -ResY=360 -ExecCmds="Automation RunTests Sceno" \
  -TestExit="Automation Test Queue Empty" -ScenoExitWhenDone -unattended -nopause -nosplash \
  -log -abslog="<projet>/Saved/Logs/ScenoTestsStep15.log"
```

## 8. Notes de mise au point

Causes réelles trouvées et corrigées pendant la campagne :

1. **Flèche sortie du coefficient de sécurité.** Le premier jet appliquait 5:1 à la flèche L/200 ;
   le pont de référence (100 kg / 10 m, 8,69 % de contrainte) sortait rouge à cause de sa flèche
   seule. Le résultat porte désormais deux ratios distincts (`Utilization` de capacité,
   `DeflectionRatio` de service) et le statut est le pire des deux.
2. **Signe de l'intégration numérique du test.** La première écriture calculait
   `∫₀ˣ(x−t)M/EI − (x/L)∫₀ᴸ` : la convention « flèche vers le bas positive » donne l'inverse,
   `(x/L)∫₀ᴸ − ∫₀ˣ`, sinon le test compare 27,240169 à −27,240171.
3. **Moment maximal sur un plateau.** Entre deux charges symétriques (3 m et 7 m), le moment vaut
   240 kgf·m partout ; le solveur retourne le premier candidat (3,0 m), pas le milieu. Le test
   vérifie donc que le maximum tombe dans [3 ; 7] et que `M` y vaut 240, au lieu d'exiger 5,0 m.
4. **Valeur pile au minimum = orange.** La spec dit « rouge si < mini, orange si < 1,25 × mini » :
   un palan à 5,00:1 en aérien technique est orange, pas vert. Les attentes des tests (et le
   message `H4`) ont été alignées sur la spec, pas l'inverse.
5. **`FString` en argument variadique.** `StatusLabel` passé directement à `FString::Printf`
   déclenche `C2338: Invalid argument(s) passed to Printf` ; la version livrée déréférence
   (`*StatusLabel(...)`).
6. **Build** : le premier build du plugin prend 13,52 s (UHT + 5 unités) ; les builds incrémentaux
   suivants 5,9–10,8 s. Compilation finale : 10,76 s.

## 9. Relecture et simplification (30/11)

Passage à froid sur le plugin avant l'étape 16 : seuls du code mort et des doublons ont été
retirés, **aucune formule ni aucun chiffre de référence n'a bougé** (campagne relancée : 81/81,
25,380 mm, 10,433 MPa, 230,05 kg/m, 364,9 mm, 27,240169/27,240171 mm, 3 635 o de PDF).

| Retiré | Pourquoi |
|---|---|
| Paramètre `ReactionAKg` de `DeflectionAtMm` | Jamais lu (une travée isostatique ne dépend que de ses charges) ; un `(void)` masquait le mensonge |
| `FScenoSpanResult::MaxShearKg` | Écrit, jamais lu (ni rapport, ni overlay, ni test) |
| `ScenoSafetyFactors::MaximumUtilizationFor` | Aucun appelant |
| `ScenoRiggingOverlayBuilder::LegendLabel` | Simple doublon de `StatusLabel`, aucun appelant |
| `FScenoRiggingOverlay::bDeflectionExaggerated` | Recopié de `Exaggeration > 1`, jamais lu |
| `TSet KnownHoists` + double boucle de levage | Un seul `TMap` et un seul passage : valider le point puis lui reporter la réaction |
| Quatre compteurs + deux `switch` dans l'overlay | Un tableau `int32[4]` indexé par l'énumération, une boucle de légende |

`TrussSolver.cpp` passe de 523 à 511 lignes, `RiggingOverlay.cpp` de 153 à 110, `SafetyFactors.cpp`
de 108 à 102.
