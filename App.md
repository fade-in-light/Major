# App.md — Ce qu'il manque pour faire de ScenoSuite une application de création et de gestion de scènes de concert

**Projet** : `ScenoSuite` (UE 5.5, `C:/Users/mateo/Downloads/Major-Project/Majar-freebuff`)
**Rédigé le** : 2026-12-01
**Portée** : inventaire vérifié de l'existant, décisions à trancher, et description étape par étape de tout ce qui reste à construire pour obtenir une application où l'on crée, édite, vérifie et exporte une scène de concert (références : Blender pour l'édition 3D, Fusion 360 pour la rigueur outillage/paramétrique).

Ce document est un **plan de travail**, pas une promesse : chaque étape se termine par des critères d'acceptation vérifiables et une preuve attendue (log, test, capture, fichier produit). Aucune étape n'est considérée faite sans sa preuve.

---

## 0. Résumé exécutif

Le projet contient aujourd'hui **14 modules compilés** (build `BUILD=0`, 101 tests d'automatisation au vert) qui couvrent le *moteur métier* : base SQLite versionnée, cache de fixtures, bus de changements, undo/redo, photométrie IES/LDT, solveur de structure, plans techniques 2D, lasers/pyro/haze, DMX réseau (Art-Net/sACN), tracking, parseurs GDTF/MVR, marketplace signée.

Il **manque la couche application** : c'est-à-dire tout ce qui permet à un utilisateur de *créer* une scène. Concrètement, aujourd'hui :

- on ne peut pas placer un projecteur dans une vue 3D de l'application (aucun viewport applicatif : 0 occurrence de `SEditorViewport` / `FEditorViewportClient` dans tout le code) ;
- un projecteur créé par la palette est un `AActor` nu (racine + `UScenoBeamComponent` + `UScenoPhotometryComponent`), sans mesh, sans mode DMX éditable, sans identité visible ;
- il n'y a aucune liste de scène, aucun inspecteur, aucune table de patch éditable, aucun undo/redo accessible, aucune sauvegarde/ouverture de projet depuis l'interface ;
- l'application n'est pas packagée : elle n'existe que comme onglet d'éditeur Unreal, lancée par `Sceno.OpenUI`.

Les 5 onglets actuels de `SScenoWorkspace` (`Photometrie`, `Layout`, `Rigging`, `Fixtures`, `Marketplace`) contiennent respectivement : un bouton de calcul, un bouton de démo, un bouton de démo, une palette + zone de dépôt (seul chemin de création réel), et une liste de plugins.

**Conclusion** : environ 20 % du produit est fait (le moteur), 0 % de l'expérience de création. Ce document décrit les 40 étapes qui restent.

---

## 1. Définition du « fini »

L'application est considérée comme réalisée quand un utilisateur peut, **sans passer par l'éditeur Unreal** :

1. Créer un projet, l'enregistrer, le rouvrir, le dupliquer, l'archiver.
2. Importer une scène existante (MVR/GDTF) ou partir d'une scène vide.
3. Placer, orienter, aligner, dupliquer des projecteurs dans une vue 3D, avec accrochage.
4. Éditer le patch DMX (univers, adresse, mode), détecter les conflits, exporter la table.
5. Voir le rendu des faisceaux, la photométrie (lux + fausses couleurs) et les zones de sécurité.
6. Structurer (truss, palans, charges) et lire le résultat du calcul avec alertes.
7. Produire un plan technique coté (PDF/DXF) + listing de patch + plan de câblage.
8. Programmer et rejouer une séquence (lasers, pyro, vidéo, lumières) sur une timeline.
9. Brancher une console réelle (Art-Net/sACN) et voir la scène réagir en direct.
10. Annuler/rétablir, sauvegarder automatiquement, et ne rien perdre en cas de plantage.

Le tout dans un exécutable installable, avec une documentation et un projet d'exemple.

---

## 2. Inventaire de l'existant (vérifié dans le code)

### 2.1 Modules et API réellement disponibles

| Module | Fichiers clés (public) | Ce qui marche | Ce qui manque |
|---|---|---|---|
| `ScenoCore` | `UScenoSceneSubsystem.h`, `FScenoEntityRegistry.h`, `FScenoOctree.h`, `UScenoFixtureComponent.h`, `UScenoBeamComponent.h`, `UScenoLaserComponent.h`, `Net/*`, `Protocol/*`, `Tracking/*`, `Safety/ScenoSafetyZone.h` | Registre d'entités (parent/enfant, transforms, invalidation), octree + `QuerySphere/QueryBox/QueryRay`, composants beam/laser, récepteurs Art-Net/sACN, buffer DMX, OSC/CITP, tracking PSN/RTTrPM/LiveLink | Aucune représentation visuelle des entités, aucun lien entre entité et acteur de scène, aucun outil d'édition |
| `ScenoData` | `Repo/*`, `Binding/*`, `Db/*`, `ScenoProjectFile.h` | SQLite + migrations 001→004, `FScenoFixtureRepo` (Insert/InsertBatch/Update/GetById/Delete/ListByProject/ListByLayer/Count*/UpsertType/GetType), câbles, inventaire, états, `FScenoChangeBus`, `FScenoFixtureCache`, `FScenoUndoStack` (500 transactions), `FScenoProjectFile::Save/Load` | Aucune vue n'utilise undo ni sauvegarde ; pas de projet multi-fichiers, pas d'autosave, pas de verrou |
| `ScenoCAD` | `GDTF/GdtfParser.h`, `MVR/MvrParser.h`, `MVR/MvrWriter.h`, `Model/ScenoFixtureTypes.h` | Parse GDTF (type, modes, footprint, pan/tilt, roues), parse/écrit MVR (couches + instances avec transform) | Pas d'import dans la base depuis l'UI, pas de résolution des meshes, pas de rapport utilisateur |
| `ScenoPhotometry` | `Photo/*` | IES/LDT, profil procédural, `UScenoPhotometryComponent` (Dimming, MaintenanceFactor, SetProfile, RefreshFromOptics), calcul de lux, surfaces | Pas de visualisation interactive (fausses couleurs dans le viewport), pas de tests du composant |
| `ScenoRigging` | `Calc/*` | Solveur de poutre (moments, flèche, contrainte, ratios), palans, alertes, persistance, overlay | Pas d'objets structure dans la scène, pas d'UI de saisie, pas de rapport PDF |
| `ScenoLayout` | `Layout/*` | Feuilles A3+, viewports, cartouches, validation, historique, export CSV patch/inventaire/câblage | Pas d'éditeur de feuille, pas de PDF/DXF, pas de symboles placés |
| `ScenoVector` | `Vector/*` | Projection, lignes cachées, cotes, symboles, export | Pas de rendu de plan dans l'app |
| `ScenoVolumetrics` | lasers/haze/pyro | Rendu laser (points + faisceaux), show ILDA, haze, 4 systèmes Niagara pyro, probes de perf | Pas d'édition de show, pas de pyro attachée à une fixture, pas de sécurité pyro |
| `ScenoUI` | `ScenoWorkspace.h/.cpp`, `ScenoUIModule.cpp` | Onglet éditeur, 5 panneaux, palette → dépôt (DB + acteur + cache), commandes `Sceno.OpenUI`, `Sceno.UI.DropFixture` | Tout le reste : pas de viewport, pas de sélection, pas d'inspecteur, pas de patch, pas d'undo, pas de sauvegarde |
| `ScenoMarket` | installateur signé | Vérification Ed25519, listing | Clé publique absente → installation impossible ; pas d'UI d'installation |
| `ScenoRender` | `FScenoShaderRegistry`, `IScenoShaderExtension` | Registre de shaders | Pas d'intégration au rendu de scène |

### 2.2 Ce qui est prouvé aujourd'hui (mesures réelles)

- **Build** : `BUILD=0` (`Saved/Logs/ScenoBuildUI5.log`).
- **Tests** : 101 réussis, 0 échec (`Saved/Logs/ScenoTestsUIWiring.log`).
- **Persistance UI sur 3 processus** : run1 `cache=0 base=0` → 2 fixtures (`ScenoUIDrop1.log`) ; run2 `fixtures_en_cache=2 acteurs=2 base=2` → 3e fixture (`ScenoUIDrop2.log`) ; run3 `cache=3 acteurs=3 base=3` → 4e fixture (`ScenoUIDrop3.log`).
- **Rendu laser + pyro en PIE** : `RESULTAT frames=35 lasers=4 mode=3 resolution=640x360 gpu=Radeon RX 580 ms_moyen=16.02 ms_p99=18.89 fps_moyen=62.40 fps_1pct=52.94 gpu_ms=12.12`, pyro `ready=1 spawn_script=3` sur les 4 (`Saved/Logs/ScenoPIE4.log`), captures `Saved/Screenshots/WindowsEditor/ScenoLaserTest.png` et `ScenoPyroCloseUp.png`.

### 2.3 Ce qui n'existe pas du tout (audit grep)

- `SEditorViewport`, `FEditorViewportClient`, `SEditorViewportClient` : **0 occurrence**.
- `IDetailCustomization` / `FPropertyEditorModule` : **0 occurrence** (aucun panneau Détails custom).
- Aucune classe `AScenoFixtureActor` ; seuls acteurs placables existants : `AScenoLuxSurfaceActor`, `AScenoHazeActor`.
- `UScenoFixtureComponent` ne contient qu'un `FScenoEntityId` (aucune donnée métier).
- Aucun appel à `FScenoUndoStack::Record/Undo/Redo` depuis `ScenoUI`.
- Aucun appel à `FScenoProjectFile::Save/Load` depuis l'UI.
- Aucun bouton/menu « Enregistrer », « Ouvrir », « Nouveau projet ».
- Aucune configuration de packaging réelle : `Config/DefaultGame.ini` existe mais ne contient que `ProjectID`, `ProjectName=ScenoSuite`, `ProjectVersion=0.1.0`, `CompanyName`, `Description` — pas de cartes à cuire, pas d'icône, pas de cible de livraison. Aucun script de `BuildCookRun` (seul `SDK/BuildSdk.ps1` existe), aucun `Saved/StagedBuilds` ni `Packaged/`.
- Projet **non versionné** (`git status` → « not a git repository ») : pas d'historique, pas de CI, pas de retour arrière.

---

## 3. Décisions à trancher avant d'écrire du code

Ces décisions conditionnent toutes les étapes suivantes. Elles doivent être prises explicitement (et écrites ici) avant E04.

**D1 — Contenant de l'application**
- *Option A (recommandée)* : application packagée (`ScenoSuite.exe`), UI Slate **runtime** dans un nouveau module `ScenoApp`, l'onglet d'éditeur restant un outil de développement. Avantage : c'est une vraie app distribuable. Coût : réécrire la fenêtre en widget runtime, sortir les dépendances éditeur (`UnrealEd`, `LevelEditor`, `ToolMenus`).
- *Option B* : rester dans l'éditeur Unreal (rapide, mais ce n'est pas « une application » ; interdit de redistribution commerciale en éditeur).
- *Option C* : hybride — module `ScenoUI` scindé en `ScenoUI` (runtime, panneaux) + `ScenoUIEditor` (onglet, commandes éditeur). C'est le chemin le moins coûteux pour arriver à A.

→ **Décision (2 décembre 2026) : option C, avec A comme livrable.** L'application visée est `ScenoSuite.exe` (cible `ScenoSuite`, modules `Runtime`) ; l'onglet d'éditeur reste l'atelier de production interne. La règle qui découle de ce choix :

> Aucun module `Runtime` ne dépend de `UnrealEd`, `LevelEditor`, `ToolMenus`, `EditorStyle`, ne lit `GEditor` ni `GEditorLayoutIni`. Ce qui a besoin de l'éditeur est derrière `#if WITH_EDITOR` ou vit dans un module `Editor`.

**Inventaire de la scission (mesuré le 2 décembre 2026)** — 12 fichiers sur ~196 touchaient une API éditeur ; après classement, 8 seulement en dépendent réellement (`IConsoleManager` est une API runtime, pas éditeur) :

| Fichier | API éditeur en cause | Module | Traitement |
|---|---|---|---|
| `ScenoApp/…/SScenoMainWindow.cpp` | `GEditorLayoutIni`, `Editor.h` | ScenoApp (Runtime) | ini propre `Saved/Config/ScenoAppLayout.ini` |
| `ScenoApp/…/ScenoAppCommands.cpp` | `FAppStyle` | ScenoApp (Runtime) | style propre `FScenoAppStyle` |
| `ScenoApp/…/ScenoAppModule.cpp` | `SlateApplication`, console | ScenoApp (Runtime) | aucune dépendance éditeur |
| `ScenoUI/…/ScenoWorkspace.cpp` | `FAppStyle`, `GEditor`, labels d'acteur | ScenoUI (Editor) | reste côté éditeur ; les panneaux runtime iront dans `ScenoUIEditor`/`ScenoUIRuntime` (E09) |
| `ScenoUI/…/ScenoUIModule.cpp` | `ToolMenus` | ScenoUI (Editor) | idem |
| `ScenoVolumetrics/…/ScenoLaserProbe.cpp` | `GEditor`, `GetActorLabel`, `GetLastCompileStatus` | ScenoVolumetrics (Runtime) | `#if WITH_EDITOR` + `ScenoActorLabel::Of` |
| `ScenoVolumetrics/…/ScenoVolumetricsEditor.cpp` | `GEditor`, `ULevelEditorSubsystem` | ScenoVolumetrics (Runtime) | déjà entièrement sous `#if WITH_EDITOR` |
| `ScenoCore/…/ScenoDmxProbe.cpp`, `…/ScenoTrackingMapBuilder.cpp` | `SetActorLabel` | ScenoCore (Runtime) | `#if WITH_EDITOR` |
| `ScenoMarket/…/MarketTests.cpp` | chaîne de chemin seulement | ScenoMarket (Runtime) | faux positif |
| `ScenoCore/…` 5 fichiers avec `IConsoleManager` | — | Runtime | faux positif : `IConsoleManager` est dans `Core` |

**Preuve que la frontière tient** : `Build.bat ScenoSuite Win64 Development` (cible Game, sans éditeur) passe à **exit 0** après correction de 5 fichiers ; la cible éditeur et les 113 tests restent verts. Ce build fait partie du contrôle de chaque étape à partir de maintenant.

**D2 — Source de vérité**
Aujourd'hui : la base SQLite (`Saved/ScenoData/sceno.db`) stocke les fixtures, mais le niveau Unreal stocke les acteurs. Deux sources = désynchronisation garantie (le niveau n'est pas sauvegardé par le dépôt de fixtures).
→ Décision à prendre : **la base est la source de vérité** ; le niveau Unreal est une *projection* reconstruite à l'ouverture (`SyncSceneFromCache`). Corollaire : les acteurs ne doivent jamais être édités directement dans le niveau sans repasser par la base.

**D3 — Unités et repère**
UE travaille en centimètres (`1 UU = 1 cm`), la structure et les cotes en mètres, la base stocke `pos_x/pos_y/pos_z` en `REAL` sans unité déclarée.
→ Décision : **mètres partout sauf frontière UE** (conversion ×100 dans `SpawnFixtureActor`/`SyncSceneFromCache`), Z vers le haut, origine au centre de la scène, `+X` = face public. À documenter et à tester (E02).

**D4 — Identité des objets**
`FScenoFixture::Id` est un `FString` (GUID hex ?) et `UScenoSceneSubsystem` utilise `FScenoEntityId` (int64 monotone). Deux identités concurrentes.
→ Décision : `FScenoFixture.Id` (GUID stable, persisté) est l'identité métier ; `FScenoEntityId` reste l'identité spatiale interne, mappée dans `UScenoFixtureComponent`.

**D5 — Formats d'échange**
MVR/GDTF = import/export ; `.sceno` = format projet natif (base + assets). PDF/DXF = sortie plan. À figer avant E13/E14/E28.

**D6 — Rendu**
Le rendu laser/pyro actuel est Niagara + matériaux custom. Pour la lumière « généraliste » par fixture, faut-il des `USpotLightComponent` (coûteux au-delà de ~30 sources), un rendu de faisceau volumétrique custom, ou un rendu différé (light function + carte d'éclairement) ?
→ Décision à prendre avec un budget mesuré : cible **60 fps à 1080p avec 32 projecteurs** (E37).

**D7 — Périmètre laser/pyro/vidéo**
Sont-ce des fonctions de l'app (programmation de show) ou des visualisations d'entrées réseau ? Les deux sont possibles, mais l'UI n'est pas la même. Recommandation : visualisation + timeline simple d'abord (E30–E33), programmation complète plus tard.

**D8 — Multi-utilisateur**
Le bus de changements et l'undo existent ; la synchro réseau n'existe pas. Décision : mono-poste pour la v1, architecture prête pour la synchro (aucune vue ne lit la base directement, tout passe par le cache + bus).

**D9 — Versionnage**
Créer le dépôt git **avant** toute nouvelle étape (sinon retour arrière impossible). Inclure `Source/`, `Plugins/`, `Config/`, `*.uproject`, exclure `Binaries/`, `Intermediate/`, `Saved/`, `DerivedDataCache/`.

---

## 4. Les étapes

Convention de lecture de chaque étape :
- **Objectif** — pourquoi elle existe.
- **Dépend de** — ce qui doit être fait avant.
- **Ce qu'elle demande** — prérequis techniques, décisions, code existant à réutiliser.
- **Travail** — fichiers/classes à créer ou modifier.
- **Ce que ça doit donner** — le résultat visible pour l'utilisateur.
- **Critères d'acceptation** — checklist binaire, vérifiable.
- **Preuve** — ce qui doit rester dans le dépôt/logs pour attester.
- **Risques** — ce qui peut faire déraper l'étape.

---

### Phase 0 — Cadrage (bloquant)

#### E01 — Trancher D1 : contenant de l'application
- **Objectif** : savoir ce qu'on construit (exécutable ou onglet d'éditeur) avant d'écrire une ligne d'UI.
- **Dépend de** : rien.
- **Ce qu'elle demande** : valider D1 (A, B ou C) ; lister les dépendances éditeur utilisées par `ScenoUI` aujourd'hui (`UnrealEd`, `LevelEditor`, `ToolMenus`, `EditorStyle`, `IConsoleManager`) ; mesurer le travail de scission.
- **Travail** : inventaire des includes éditeur par fichier de `ScenoUI` ; découpage cible `ScenoUIRuntime` / `ScenoUIEditor` ; écrire la décision dans ce document.
- **Ce que ça doit donner** : une décision écrite, un tableau « fichier → module cible », et un ordre de migration.
- **Critères d'acceptation** : décision écrite en §3 ; aucun fichier de `ScenoUI` non classé ; budget de temps estimé.
- **Preuve** : ce document mis à jour + tableau de scission.
- **Risques** : choisir B puis découvrir qu'il faut A pour livrer → refonte. C'est pourquoi cette étape est bloquante.

→ **Réalisée le 2 décembre 2026** : décision D1 écrite en §3 (option C, livrable A) avec le tableau fichier → module cible ; 5 fichiers corrigés pour sortir l'API éditeur des modules `Runtime` ; `Build.bat ScenoSuite Win64 Development` = **exit 0**, cible éditeur = **exit 0**, **113/113 tests**. Reste hors E01 : scinder `ScenoUI` en panneaux runtime + commandes éditeur, prévu avec E09.

#### E02 — Conventions : unités, repère, nommage, versionnage
- **Objectif** : éliminer les ambiguïtés d'unités (cm UE vs m métier) et poser un dépôt git.
- **Dépend de** : E01.
- **Ce qu'elle demande** : décider D3 ; créer `.gitignore` ; définir le mapping `FScenoFixture.Location (cm)` ↔ colonnes `pos_x/y/z` ; définir la convention de nommage des fixtures (`type-id`, label `Fixture_<type>_<id.Left(8)>` déjà utilisé dans `SyncSceneFromCache`).
- **Travail** : `Docs/Conventions.md` ; `config/ScenoUnits.h` (constantes `CentiPerMeter`, helpers `ToUe/FromUe`) ; `.gitignore` ; premier commit.
- **Ce que ça doit donner** : des valeurs identiques à l'écran, en base et dans les rapports ; plus aucune conversion « au hasard » dans le code.
- **Critères d'acceptation** : un test unitaire vérifie que `FromUe(ToUe(3.5 m)) == 3.5` à 1e-6 ; `git log` montre un premier commit ; aucun `*100` ni `/100` littéral hors helpers.
- **Preuve** : test + `git log --oneline`.
- **Risques** : oublier un endroit (les acteurs créés aujourd'hui stockent déjà des positions en cm dans une base censée être en mètres → migration de données nécessaire si D3 = mètres).

#### E03 — Structure de projet et catégories de logs
- **Objectif** : rendre le code navigable avant grossissement.
- **Dépend de** : E02.
- **Ce qu'elle demande** : catégories `LogScenoApp`, `LogScenoScene`, `LogScenoPatch`, `LogScenoRender`, `LogScenoImport` ; convention de logs (`[ScenoXxx] clé=valeur`) déjà utilisée par les probes.
- **Travail** : `DEFINE_LOG_CATEGORY_STATIC` par module ; règles de log dans `Docs/Conventions.md`.
- **Ce que ça doit donner** : des logs filtrables par sous-système, lisibles par un non-développeur.
- **Critères d'acceptation** : chaque nouveau module déclare sa catégorie ; aucun `UE_LOG(LogTemp, ...)` dans le code neuf.
- **Preuve** : `grep -r "LogTemp" Source Plugins` → 0 dans les modules neufs.

---

### Phase A — Socle applicatif

#### E04 — Fenêtre principale de l'application
- **Objectif** : passer d'un onglet d'éditeur à une vraie fenêtre d'application (menus, panneaux dockables, barre d'état, raccourcis).
- **Dépend de** : E01 (scission), E03.
- **Ce qu'elle demande** : `SCompoundWidget` racine ; `FSlateApplication` ; style (icônes, thème) ; système de docking (`FTabManager` + `FLayoutSaveRestore`) ; gestion des raccourcis (`FUICommandList` éditeur → `FInputChord` runtime).
- **Travail** : module `ScenoApp` avec `SScenoMainWindow`, `FScenoAppStyle`, `FScenoLayoutManager` ; menu Fichier / Édition / Scène / Affichage / Aide ; barre d'outils (sélection, déplacement, rotation, duplication, patch, rendu).
- **Ce que ça doit donner** : une fenêtre unique avec 4 zones : explorateur de scène (gauche), viewport (centre), inspecteur (droite), timeline/console (bas) ; disposition sauvegardée entre deux lancements.
- **Critères d'acceptation** : ouverture < 3 s ; disposition restaurée après redémarrage ; tous les menus présents et grisés quand non applicables ; fermeture sans fuite (aucun `ensure` dans le log).
- **Preuve** : capture de la fenêtre + log de démarrage + test d'ouverture/fermeture.
- **Risques** : Slate runtime est verbeux ; risque de réinventer UMG. Recommandation : Slate pour l'outillage dense (listes, tables), UMG pour les HUD.

#### E05 — Gestion de projet (nouveau / ouvrir / enregistrer / récents)
- **Objectif** : rendre le travail persistant et partageable.
- **Dépend de** : E04 ; `FScenoProjectFile` existant.
- **Ce qu'elle demande** : format `.sceno` (déjà : archive zip + base + assets + CRC) ; dialogue fichier (`IDesktopPlatform::OpenFileDialog`) ; projet courant (`FScenoProjectContext`) ; verrou de fichier ; liste des récents ; projet « non enregistré » (dirty flag).
- **Travail** : `FScenoProjectManager` (New/Open/Save/SaveAs/Close/Recent), `FScenoProjectContext` (chemin, base ouverte, cache, bus, undo), intégration aux menus, titre de fenêtre `ScenoSuite — <projet> *`.
- **Ce que ça doit donner** : `Fichier > Nouveau` crée un projet vierge avec un calque « Scene » ; `Enregistrer` produit un `.sceno` réouvrable à l'identique ; une scène de 50 fixtures se recharge en < 1 s.
- **Critères d'acceptation** : aller-retour Save→Close→Open sans perte (comparaison des 50 lignes de `fixture`) ; étoile de modification cohérente ; récents persistants ; échec d'écriture signalé (disque plein / lecture seule).
- **Preuve** : test d'intégration + deux fichiers `.sceno` comparés (hash des lignes).
- **Risques** : la base vit dans `Saved/` et le `.sceno` embarque une copie → définir qui gagne en cas de conflit (recommandation : le `.sceno` est un instantané, la session ouverte travaille sur une copie temporaire).

→ **Réalisée le 2 décembre 2026** : `FScenoProjectManager` (New/Open/Save/SaveAs/Close/recents), `FScenoProjectContext` (trois chemins, drapeau modifié, titre de fenêtre) et `FScenoRecentProjects`, sans dépendance Slate ni éditeur. Le `.sceno` est un instantané : la session travaille sur une copie (`Saved/ScenoData/Projects/`). Cinq tests couvrent le cycle de vie, l'aller-retour de 50 fixtures avec empreinte CRC identique, l'échec d'écriture, les récents et les archives invalides. Menus Fichier et commandes `Sceno.Project.*` branchés sur ce gestionnaire. Voir [`Docs/Projects.md`](Docs/Projects.md). Reste : verrou de fichier, assets dans l'archive (E28), confirmation à la fermeture sur projet modifié.

#### E06 — Undo / redo global
- **Objectif** : rendre l'édition sûre (Ctrl+Z partout, y compris entre panneaux).
- **Dépend de** : E05 ; `FScenoUndoStack` existant.
- **Ce qu'elle demande** : brancher `FScenoUndoStack::Record` sur chaque écriture (dépôt, déplacement, suppression, patch) ; publier le `FScenoChangeSet` correspondant pour que toutes les vues suivent ; exposer `CanUndo/CanRedo` dans les menus ; politique de granularité (une transaction par geste utilisateur, pas par écriture SQL).
- **Travail** : `FScenoEditSession` (wrapper : Begin/Commit/Abort, produit le change set) ; remplacement des appels directs à `FScenoFixtureRepo` par la session ; actions Slate `Undo`/`Redo` + historique affiché (dernières 20 opérations, libellés).
- **Ce que ça doit donner** : déplacer 3 fixtures puis Ctrl+Z trois fois → retour exact à l'état initial, en base **et** dans le viewport, y compris si l'action a été faite depuis un autre panneau.
- **Critères d'acceptation** : 20 opérations aléatoires puis 20 undo → état identique (hash de la base) ; redo symétrique ; undo après sauvegarde fonctionne ; pile limitée à 500 sans plantage ; aucun écho de bus (compteur `EchoSuppressed` stable).
- **Preuve** : test automatisé de séquence + log `[ScenoEdit] undo=N redo=M`.
- **Risques** : les acteurs du niveau ne sont pas dans la base → un undo de déplacement doit aussi bouger l'acteur (via le bus, canal `Fixture.<id>`).

→ **Réalisée le 2 décembre 2026** : `FScenoUndoService` tient bus + pile + commandes pour la base du projet courant (attaché à l ouverture, détaché à la fermeture). Menus Édition, grisage des commandes et commandes `Sceno.Edit.Undo/Redo/History` branchés. `Sceno.Undo.Service` vérifie undo/redo sur une position relue en base. Voir [`Docs/Undo.md`](Docs/Undo.md). Reste : commandes annulables pour calques/câbles/inventaire, regroupement par geste.

#### E07 — Sélection partagée et focus
- **Objectif** : que tous les panneaux parlent du même objet sélectionné.
- **Dépend de** : E04.
- **Ce qu'elle demande** : un modèle de sélection (`FScenoSelectionModel` : ensemble d'IDs, objet primaire, événements `OnSelectionChanged`) ; synchronisation avec le viewport ; règles multi-sélection (Ctrl+clic, Maj+clic plage, rectangle).
- **Travail** : `FScenoSelectionModel` dans `ScenoApp` ; abonnements dans l'explorateur, le viewport, l'inspecteur, la table de patch ; touche `F` = cadrer la sélection.
- **Ce que ça doit donner** : cliquer une ligne de l'explorateur sélectionne et encadre le projecteur dans le viewport ; cliquer dans le viewport surligne la ligne ; l'inspecteur affiche toujours l'objet primaire.
- **Critères d'acceptation** : sélection à 1000 objets sans ralentissement perceptible (< 50 ms) ; aucune désynchronisation après undo ; changement de panneau actif conservé.
- **Preuve** : test + vidéo courte ou capture avant/après.
- **Risques** : sélection trop bavarde (un événement par objet) → batcher.

→ **Réalisée le 2 décembre 2026** : `FScenoSelection` (modèle sans Slate, sélection ordonnée + focus = dernière entité) partagée par le module et la fenêtre, abonnement pour le grisage des commandes et la barre de statut, cycle de vie lié au projet, commandes `Sceno.Selection.Set/Add/Toggle/Clear/Show`. `Sceno.Selection.Model` vérifie focus, remplacement, report du focus et absence de notification sans changement réel. Voir [`Docs/Selection.md`](Docs/Selection.md). Reste : picking viewport (E09), `FScenoFixtureCommands::Delete`.

#### E08 — Préférences et chemins
- **Objectif** : rendre l'app configurable sans toucher aux fichiers à la main.
- **Dépend de** : E04.
- **Ce qu'elle demande** : `GConfig` ou JSON dans `%LOCALAPPDATA%/ScenoSuite/Settings.json` ; dossiers (projets, bibliothèque GDTF, captures, exports) ; langue FR/EN ; unités d'affichage ; qualité de rendu ; autosave.
- **Travail** : `FScenoSettings` + panneau Préférences ; validation des chemins ; bouton « Réinitialiser ».
- **Ce que ça doit donner** : un panneau Préférences complet, appliqué sans redémarrage (sauf rendu).
- **Critères d'acceptation** : réglages persistants ; chemin invalide refusé avec message clair ; réinitialisation fonctionnelle.
- **Preuve** : capture + test de persistance.

---

### Phase B — Modèle de scène et données

→ **Réalisée le 2 décembre 2026** : `FScenoSettings` (JSON dans `%LOCALAPPDATA%/ScenoSuite/Settings.json`, écriture par fichier temporaire puis renommage) : quatre dossiers, langue FR/EN, unités m/cm/ft, qualité de rendu, autosave et intervalle ; validation stricte des chemins et des bornes, fichier corrompu toléré sans crash. Les dialogues projet s ouvrent sur le dossier choisi, commandes `Sceno.Settings.Show/Set/Reset/Save`. `Sceno.Settings.Persist` et `Sceno.Settings.Validation` vérifient la relecture et les refus. Voir [`Docs/Settings.md`](Docs/Settings.md). Reste : panneau Slate (fenêtre jamais affichée), traduction des libellés, minuteur d autosave.

#### E09 — `AScenoFixtureActor` : le vrai projecteur
- **Objectif** : remplacer l'`AActor` nu par un objet de scène complet, sélectionnable, éditable, persistant.
- **Dépend de** : E02, E07.
- **Ce qu'elle demande** : `UCLASS` avec `RootComponent` (scene), `UStaticMeshComponent` (mesh du type ou proxy), `UScenoBeamComponent`, `UScenoPhotometryComponent`, `UScenoFixtureComponent` (EntityId) ; propriétés éditables : `FixtureId`, `TypeId`, `DmxMode`, `Universe`, `Address`, `AimTarget`, `bLocked` ; `PostEditChangeProperty` → écriture base via `FScenoEditSession` ; `OnConstruction`/`PostLoad` → applique l'état base ; icône billboard + couleur par type ; label automatique.
- **Travail** : `Plugins/ScenoCore/.../AScenoFixtureActor.h/.cpp` (ou module `ScenoScene` dédié) ; `FScenoFixtureDetails` (`IDetailCustomization`) avec boutons « Viser », « Dupliquer », « Supprimer », « Patch auto » ; remplacement de `SpawnFixtureActor` dans `ScenoWorkspace.cpp`.
- **Ce que ça doit donner** : dans le viewport, un projecteur avec un corps visible, une optique orientée, un cône de faisceau, une étiquette `MH-01` ; le panneau Détails expose type, mode, univers, adresse ; modifier un champ met à jour la base et le cache.
- **Critères d'acceptation** : créer 10 projecteurs de 3 types → 10 lignes en base, 10 acteurs, 10 entrées d'explorateur ; modifier une adresse dans Détails → base mise à jour en < 100 ms ; undo d'une modification restaure l'acteur **et** la base ; aucun acteur orphelin après suppression.
- **Preuve** : log `[ScenoScene] spawn id=… type=… patch=…/…` + test + capture.
- **Risques** : dépendance `UnrealEd` pour `IDetailCustomization` → doit vivre dans le module éditeur (cf. E01). Le mesh doit avoir un fallback si le type n'a pas de `ModelMeshPath`.

→ **Réalisée le 2 décembre 2026** : `AScenoFixtureActor` (ScenoCore, Runtime) avec racine, corps optionnel, faisceau, composant d entite et propriétés de patch éditables ; état porté par `FScenoFixtureActorState` (validation, `1/17`, étiquettes `MH-01`…`MH-100`) ; `PostEditChangeProperty` valide et diffuse `OnPatchEdited` sans écrire en base. `SScenoWorkspace::SpawnFixtureActor` instancie ce type. `Sceno.Scene.ActorState` et `Sceno.Scene.Actor` (monde transitoire réel) vérifient validation, application, refus sans modification et destruction. Voir [`Docs/SceneActor.md`](Docs/SceneActor.md). Reste : details customization avec boutons, abonnement `OnPatchEdited` aux commandes, mesh depuis GDTF.

#### E10 — Catalogue de types et import GDTF
- **Objectif** : que les projecteurs aient des caractéristiques réelles (footprint, canaux, pan/tilt, gobos).
- **Dépend de** : E09 ; `FGdtfParser` existant.
- **Ce qu'elle demande** : import d'un `.gdtf` (fichier ou dossier), extraction `FScenoFixtureTypeRow` (modes, `Footprint`, `FScenoPhysicalLimits`, `FScenoWheel`), stockage (`UpsertType`) + blob GDTF, résolution du mesh (chemin → asset), gestion des doublons (par fabricant+modèle), rapport d'import (`FScenoImportReport`).
- **Travail** : `FScenoTypeLibrary` (import, listing, suppression, recherche), panneau « Bibliothèque de types », drag d'un type vers la scène ; ajout d'un mode par défaut si le GDTF en a plusieurs.
- **Ce que ça doit donner** : glisser un `.gdtf` dans l'app → type ajouté, visible avec fabricant/modèle/footprint/modes ; choisir ce type pour créer un projecteur → son mode et son footprint sont corrects.
- **Critères d'acceptation** : 5 GDTF réels importés (dont un multi-mode) ; footprint identique à celui du fichier ; un GDTF corrompu produit un message clair sans crash ; ré-import du même fichier = mise à jour, pas de doublon.
- **Preuve** : `Saved/Logs/ScenoImportGdtf.log` + lignes `fixture_type` en base + capture.
- **Risques** : pas de fichiers GDTF de test dans le dépôt → en ajouter 3 (libres de droits) comme fixtures de test.

→ **Réalisée le 2 décembre 2026** : `FScenoTypeLibrary` importe un `.gdtf` (ZIP) ou un `description.xml` dans `fixture_type` : footprint du mode par défaut, `ModesJson` (tous les modes), blob borné à 4 Mio, fabricant vide remplacé par `Inconnu`. Identité dérivée fabricant+modèle (`sceno-test.mh-1`) et reprise d une ligne existante au même couple : le ré-import met à jour, il ne duplique pas. `ImportDirectory` continue après un fichier cassé. Cinq GDTF de test écrits dans `Plugins/ScenoCAD/TestData/GDTF/` (3 valides dont un multi-mode, 1 archive sans description.xml, 1 binaire). `Sceno.Catalog.Import/Dedupe/Failures/Listing` vérifient footprint, modes, blob, dédoublonnage, échecs sans écriture et suppression. Correction au passage : le préfixe d étiquette ne donne plus `TYPE` pour tous les types `type.*` (segments génériques ignorés, `type.moving_head` → `MH`). Voir [`Docs/Catalog.md`](Docs/Catalog.md). Reste : panneau Bibliothèque, commande console d import, résolution du mesh.

#### E11 — Table de patch DMX éditable
- **Objectif** : gérer l'adressage, les conflits et l'export — cœur du métier « console ».
- **Dépend de** : E09, E10.
- **Ce qu'elle demande** : vue table (tri/filtre/recherche), colonnes (n°, nom, type, mode, univers, adresse, footprint, calque), édition inline, coloration des conflits (`CountAtAddressInProject`), bouton « patch auto » (premier trou libre par univers 1..8 — étendre la limite actuelle), réaffectation multiple, verrouillage.
- **Travail** : `SScenoPatchTable` (Slate, virtualisée) ; `FScenoPatchAllocator` (algorithme déterministe et testable) ; commandes Annuler/Rétablir ; export via `ScenoLayoutExport::WriteCsvPatch`.
- **Ce que ça doit donner** : éditer 200 fixtures dans une table fluide ; un chevauchement devient rouge immédiatement ; un clic « auto » renumérote proprement ; l'export CSV s'ouvre dans Excel avec les bonnes colonnes.
- **Critères d'acceptation** : table de 500 lignes à 60 fps ; conflit détecté en < 50 ms ; auto-patch sans trou ni chevauchement sur 8 univers ; annulation d'un patch auto restaure les adresses précédentes ; CSV conforme (`univers,adresse,footprint,type,mode,nom`).
- **Preuve** : test de l'allocateur (cas limites : univers plein, footprint 0, conflit partiel) + capture de la table + fichier CSV.
- **Risques** : `CountAtAddressInProject` exclut par `Id` — vérifier la signature pour l'édition en place.

→ **Réalisée le 2 décembre 2026** : `FScenoPatchAllocator` (premier trou libre, univers 1..8 par défaut, footprint 0 = 1 canal, plage contrainte à un univers) et `FScenoFixtureCommands::AutoPatch` qui renumerote tout le projet en **une seule transaction annulable**, refuse un patch deja en conflit et trie les fixtures (univers, adresse, id) pour rester deterministe. `Sceno.Patch.Allocator` et `Sceno.Patch.AutoPatch` verifient les cas limites (univers plein, footprint 0, debordement en fin d univers, chevauchement partiel) et l undo en bloc. Correction au passage : `ImportDirectory` passait `bRecursive` a la place de `bClearFileNames` — le recursif ne faisait rien et l a-plat rendait des noms sans dossier ; `Sceno.Catalog.Recursion` distingue desormais les deux. Voir [`Docs/Patch.md`](Docs/Patch.md). Reste : `SScenoPatchTable` Slate (edition inline, coloration), bouton patch auto, transaction SQL englobante.

#### E12 — Calques, groupes et hiérarchie de scène
- **Objectif** : organiser une scène réelle (sol, ponts, latéraux, public) et masquer/verrouiller.
- **Dépend de** : E09 ; `FScenoLayerRepo` existant ; `UScenoSceneSubsystem` (parent/enfant).
- **Ce qu'elle demande** : CRUD calques (nom, couleur, visibilité, ordre), affectation d'une fixture à un calque, groupes (sélection nommée, ex. « Groupe A – latéral jardin »), hiérarchie spatiale (une fixture accrochée à un truss suit le truss).
- **Travail** : `SScenoSceneExplorer` (arbre calques → fixtures/groups), drag&drop entre calques, actions visibilité/verrou, résolution de la hiérarchie dans `UScenoSceneSubsystem` + propagation aux acteurs.
- **Ce que ça doit donner** : un arbre de scène clair, repliable ; masquer un calque masque ses projecteurs ; déplacer un truss déplace les fixtures accrochées.
- **Critères d'acceptation** : 10 calques / 300 fixtures dans l'arbre sans latence ; visibilité persistée ; hiérarchie correcte après rechargement.
- **Preuve** : test + capture de l'arbre.
- **Risques** : deux hiérarchies (calque = logique, entité = spatiale) → ne pas les confondre ; documenter la différence.

→ **Réalisée le 2 décembre 2026** : calques enrichis (couleur `#RRGGBB`, verrou, ordre, visibilite etendue : migrations 006/007), `FScenoSceneModel` (renommage, couleur validee, masquage sans desaffectation, verrou qui refuse affectation/renommage/suppression, suppression refusee sur calque non vide, `VisibleFixtures`) et `FScenoGroupRepo` (groupes nommes, adhesion idempotente, appartenance multiple, suppression qui efface les appartenances). Distinction documentee entre calque (unique), groupe (multiple) et hierarchie spatiale (`UScenoSceneSubsystem`). Correction : `AutoPatch` utilise le footprint du mode porte via `ScenoTypeModes::ResolveFootprint` (repli sur le type), ce qui evitait des chevauchements silencieux. `Sceno.Scene.Layers`, `Sceno.Scene.Groups` et `Sceno.Patch.ModeFootprint` verifient le tout. Voir [`Docs/Scene.md`](Docs/Scene.md). Reste : arbre Slate, verrou propage aux commandes de fixture, truss et enfants.
- **Suite du 2 décembre 2026** : les écritures de calques et de groupes passent par `FScenoSceneCommands` (change set + une entrée d'undo par action, suppression qui conserve ses valeurs pour être annulable). Au passage, l'appliqueur de change sets n'inversait pas créations et suppressions : un Ctrl+Z sur un import réinsérait les lignes. Corrigé et couvert par `Sceno.Scene.Commands`. Voir [`Docs/Scene.md`](Docs/Scene.md) §6.

#### E13 — Import MVR (scène existante)
- **Objectif** : ouvrir une scène préparée dans grandMA3 / Vectorworks / Blender plutôt que de tout ressaisir.
- **Dépend de** : E10, E12 ; `FMvrParser` existant.
- **Ce qu'elle demande** : lecture du `.mvr` (zip + XML), mapping des `FScenoFixtureInstance` (transform, univers, adresse, type GDTF) vers `FScenoFixture`, résolution des GDTF embarqués, gestion des types inconnus (placeholder + avertissement), rapport détaillé (importés / ignorés / en erreur), transaction unique (tout ou rien).
- **Travail** : `FScenoMvrImporter` (parse → validation → écriture via `FScenoEditSession` → publication d'un seul change set) ; dialogue d'import avec aperçu (nombre de fixtures, univers utilisés, types manquants) ; `Undo` d'un import complet en une action.
- **Ce que ça doit donner** : un `.mvr` de 120 fixtures s'importe en < 5 s, avec positions et patch corrects, et s'annule d'un Ctrl+Z.
- **Critères d'acceptation** : import d'au moins 2 MVR réels de tailles différentes ; zéro fixture perdue silencieusement ; types inconnus listés dans le rapport ; import annulable ; ré-import détecte les doublons.
- **Preuve** : log `[ScenoImport] mvr fixtures=120 ok=118 unknown=2 time=…` + capture de la scène importée.
- **Risques** : MVR utilise des unités et un repère précis → tester avec un fichier dont on connaît les coordonnées attendues.
→ **Réalisée le 2 décembre 2026** : `FScenoMvrImporter` (ScenoCAD) lit une archive MVR via `FMvrParser`, rapproche les types par `gdtfSpec` normalisé, pose `type.inconnu` (1 canal) pour les types absents et les liste, réutilise ou crée les calques par nom (`FScenoSceneCommands`), puis écrit les fixtures en un seul change set. Unités vérifiées : `1000, 2000, 3000` mm arrivent à `100, 200, 300` cm. Identifiants dérivés (`fixture.mvr.<md5>`) pour qu'un ré-import reconnaisse les fixtures au lieu de les dupliquer. L'import entier est **une** entrée d'undo (entrées composites dans `FScenoUndoStack`). `Sceno.Catalog.MvrImport` couvre `Small.mvr` (2 fixtures, 1 type inconnu, 8 ms) et `Wide.mvr` (2 calques, 4 fixtures), le ré-import et l'annulation. Voir [`Docs/Mvr.md`](Docs/Mvr.md). Reste : MVR réels, GDTF embarqués, Symdef, dialogue d'aperçu.
- **Suite du 2 décembre 2026** : import d'un **export réel** (grandMA3, « Basic Festival ») ajouté aux données de test : 146 fixtures, 25 calques, 8 specs. Il a révélé quatre écarts du lecteur (specs en éléments et non en attributs, adresses DMX absolues sous `<Addresses>`, `<Matrix>` millimétrique, univers jusqu'à 62) : corrigés, et la limite d'univers est passée de 32 à 512. Mesure : 146 fixtures importées en **103 ms**, coordonnées et patch vérifiés, ré-import sans doublon, undo en une action. Voir [`Docs/Mvr.md`](Docs/Mvr.md) §7.
→ **Suite du 2 décembre 2026 — panneau d'aperçu** : onglet « Import MVR » de la fenêtre `ScenoViewport.Panels`, adossé à `ScenoMvrPreview::Analyze` qui lit l'archive **sans écrire**. Sur `FestivalGrandMA3.mvr` : 146 fixtures, 25 calques, 22 univers, 8 specs absentes de la bibliothèque, 0 adresse en double, 14 ms. « Importer » enchaîne sur `FScenoMvrImporter` avec la pile d'annulation de l'espace de travail. `Sceno.Mvr.Preview` ajouté. Preuve : `Saved/Screenshots/auto-panels-mvr.png`. Voir [`Docs/Mvr.md`](Docs/Mvr.md) §10.

#### E14 — Export MVR
- **Objectif** : livrer la scène à une console ou à un autre outil.
- **Dépend de** : E13 (`FMvrWriter` existant).
- **Ce qu'elle demande** : écriture des calques, instances (transform en mètres), adresses, types (GDTF joints si disponibles), noms de fixtures ; rapport d'export ; validation avant export (conflits de patch, types sans GDTF).
- **Travail** : `FScenoMvrExporter` + entrée de menu `Fichier > Exporter > MVR…` + avertissements bloquants/non bloquants.
- **Ce que ça doit donner** : un `.mvr` réimportable dans l'app **et** ouvrable dans un outil tiers, avec la même scène.
- **Critères d'acceptation** : aller-retour Export→Import = même nombre de fixtures, mêmes univers/adresses, positions à 1 mm près ; fichier ouvert sans erreur dans un lecteur MVR tiers (ou XML validé).
- **Preuve** : deux fichiers comparés + test d'aller-retour.
- **Risques** : si les GDTF ne sont pas embarqués, l'export est incomplet pour un tiers → décider de la politique (embarquer ou référencer).
→ **Réalisée le 2 décembre 2026** : `FScenoMvrExporter` lit la base du projet (calques, fixtures, types) et `FMvrWriter` écrit une archive MVR 1.5 : matrices millimétriques, `GDTFSpec`/`GDTFMode` en éléments, adresse DMX absolue, `FixtureID`, `uuid`. Les problèmes non bloquants (type absent, chevauchement de patch calculé avec le footprint du mode, fixture sans calque) sont signalés sans empêcher l'écriture. `Sceno.Catalog.MvrExport` vérifie l'aller-retour complet : univers 1/42/62, adresses 1/190/512, lacets 0°/90°/-45°, positions à 0,1 cm, types retrouvés par nom de fiche. Voir [`Docs/Mvr.md`](Docs/Mvr.md) §8. Reste : GDTF embarqués, noms de fixtures, menu d'export, lecture des truss.
- **Correction du 2 décembre 2026** : l'export inversait Y (`-Y` en position et en matrice) ; il écrit désormais le repère du modèle tel quel, et `Sceno.Catalog.MvrFrame` le vérifie sur des valeurs fixes (`100,200,300` cm → `1000,2000,3000` mm, lacet 90° → axe local `(0,1,0)`) au lieu du seul aller-retour. `FScenoDmxBuffer::MaxUniverses` passe de 32 à 512, comme le patch.

#### E15 — Accessoires et bibliothèque (gobos, gélatines, diffuseurs)
- **Objectif** : que le rendu ressemble à la réalité (un gobo, une gélatine, un diffuseur changent tout).
- **Dépend de** : E09, E10.
- **Ce qu'elle demande** : modèle `FScenoAccessory` (type : gobo/gélatine/diffuseur/iris, référence, transmission, image) ; application à une fixture ; rendu (texture de gobo dans le faisceau, couleur filtrée, angle élargi) ; cohérence photométrie (transmission → pertes).
- **Travail** : `FScenoAccessoryRepo` (nouvelle table + migration 005), panneau « Accessoires », `UMaterialParameterCollection` ou MID dédiés, mise à jour du calcul lux.
- **Ce que ça doit donner** : appliquer un gobo « breakup » à un projecteur change visiblement son faisceau ; appliquer une gélatine 1/2 CTB refroidit la couleur et réduit le flux du facteur de transmission.
- **Critères d'acceptation** : 3 accessoires minimum rendus correctement ; perte photométrique chiffrée et vérifiée ; sauvegarde/rechargement conservent les accessoires.
- **Preuve** : captures avant/après + valeurs de lux comparées.
- **Risques** : besoin d'assets (textures de gobos) → utiliser des gobos procéduraux libres au départ.
→ **Réalisée le 2 décembre 2026** : migration 008 (`accessory`, `fixture_accessory`), `FScenoAccessory` (nature gobo/gélatine/diffuseur/iris, référence, transmission 0..1, virage en mired, angle) et `FScenoAccessoryRepo` (bibliothèque du projet, quatre emplacements par fixture). Photométrie chiffrée dans `ScenoAccessories::Evaluate` : transmissions multipliées, températures additionnées **en mired**, diffuseur qui remplace l'angle. Gélatine 1/2 CTB : 6500 K → 11648,7 K et 1000 lx → 500 lx ; trois accessoires empilés : 0,315 → 315 lx. `FScenoAccessoryCommands` écrit par change set (`Accessory`, `FixtureAccessory`) avec undo, refuse une transmission hors 0..1, un emplacement déjà occupé et la suppression d'une fiche encore portée. `Sceno.Accessory.Model` et `Sceno.Accessory.Commands` couvrent le tout, persistance comprise. Voir [`Docs/Accessories.md`](Docs/Accessories.md). Reste : rendu (gobo dans le faisceau, verre coloré), panneau Bibliothèque, iris avec perte de flux, catalogue Lee/Rosco, accessoires dans le MVR.
→ **Suite du 2 décembre 2026 — panneau Accessoires** : fenêtre `ScenoViewport.Panels`, bibliothèque (nom, nature, référence, transmission, température à 6500 K, angle, usages), création de trois fiches préréglées, choix de la fixture et de l'emplacement 1..4, pose refusée si l'emplacement est pris, vidage, suppression refusée si la fiche est portée. Toute la logique est dans `FScenoAccessoryWorkspace`, donc testable sans fenêtre : `Sceno.Accessory.Workspace` (semis, 11 648,7 K pour −68 mired, refus, suppression). Preuve : `Saved/Screenshots/auto-panels.png`. Voir [`Docs/Accessories.md`](Docs/Accessories.md) §6.

#### E16 — Câblage et énergie
- **Objectif** : produire un plan de câblage et vérifier la charge électrique (ce que fait un vrai plan de tournée).
- **Dépend de** : E11 ; `FScenoCableRepo` existant.
- **Ce qu'elle demande** : création de câbles (fixture→fixture ou fixture→splitter), longueur, connecteur ; chaînes DMX/sACN logiques (daisy-chain) ; circuits électriques (phase, ampérage, puissance par fixture) ; calcul de charge et alerte de surcharge ; affichage 3D des câbles.
- **Travail** : `SScenoCablingEditor`, `FScenoPowerModel` (P = U·I·cosφ, marge), rendu des splines de câbles, export via `WriteCsvCabling`.
- **Ce que ça doit donner** : tracer un câble entre deux projecteurs ; voir la charge d'un circuit et un avertissement rouge si dépassement ; exporter le plan de câblage.
- **Critères d'acceptation** : 50 câbles saisissables ; calcul de charge exact sur un cas connu (test unitaire) ; alerte au bon seuil ; CSV correct.
- **Preuve** : test + CSV + capture.
- **Risques** : données de puissance absentes des GDTF → champ manuel par défaut, à compléter par type.
→ **Réalisée le 2 décembre 2026** : migration 009 (`circuit`, `fixture.circuit_id`, `fixture_type.power_watts`), `FScenoPowerRepo` (circuits, puissance par type) et `ScenoPower::Evaluate` (`P = U·I·cosφ`) : 2185 W → 10,00 A, 6 × 575 W → 15,79 A donc avertissement, 7 × 575 W → 18,42 A donc surcharge, marge de tournée à 80 % (2796,8 W sur 16 A). Les fixtures sans puissance déclarée sont comptées et signalées, pas comptées pour zéro. `ScenoCabling::BuildDmxChains` suit l'ordre du signal, coupe à un changement d'univers, signale boucle et chaîne de plus de 32 appareils, et ignore les câbles secteur. `FScenoCableCommands` mesure la longueur sur les positions quand elle n'est pas fournie et refuse doublon et auto-liaison ; `FScenoPowerCommands` gère circuits et affectations avec undo, refuse la suppression d'un circuit chargé. `ScenoCablingCsv::Build` exporte circuits chargés, câbles et chaînes. `Sceno.Power.Model`, `Sceno.Power.Commands`, `Sceno.Cabling.Chains` et `Sceno.Cabling.Commands` couvrent le tout, dont **50 câbles saisis**. Voir [`Docs/Cabling.md`](Docs/Cabling.md). Reste : affichage 3D des câbles et `SScenoCablingEditor`, panneau, longueur réelle de chemin de câble, triphasé équilibré, chute de tension, puissance par mode DMX.

---

### Phase C — Édition 3D (le cœur « Blender »)

#### E17 — Viewport applicatif
- **Objectif** : disposer d'une vue 3D propre à l'app, manipulable comme dans Blender (orbite, zoom, panoramique), indépendante de l'éditeur.
- **Dépend de** : E04, E09.
- **Ce qu'elle demande** : `FSceneViewport` + `FEditorViewportClient` (ou `SEditorViewport`) **dans un module runtime** ; caméra orbitale (LMB orbite / MMB pan / molette zoom), caméra libre (WASD), caméra orthographique (dessus/face/côté), grille métrique adaptative (1 m / 10 cm / 1 cm), plan de coupe, mode filaire/ombré/rendu, post-process (bloom, exposure) pour juger la lumière.
- **Travail** : `SScenoViewport` + `FScenoViewportClient` (héritage `FEditorViewportClient` si module éditeur, sinon `FViewportClient` custom) ; `FScenoViewportNavigation` ; grille et repère (mètres) ; sauvegarde de la vue par projet.
- **Ce que ça doit donner** : une vue 3D fluide (60 fps sur 300 fixtures basiques) où l'on navigue au clavier/souris sans passer par l'éditeur Unreal ; vue de dessus métrique pour le plan.
- **Critères d'acceptation** : navigation sans à-coup à 60 fps ; grille lisible à toutes les échelles ; bascule ortho/persp instantanée ; la caméra survit au rechargement du projet.
- **Preuve** : capture + mesure fps (probe) + test de sauvegarde de caméra.
- **Risques** : `FEditorViewportClient` est éditeur-seulement → si D1 = A, il faut un `FViewportClient` maison (plus de travail) ; c'est le principal coût de l'application.
→ **Réalisée partiellement le 2 décembre 2026** — modèle de caméra livré, hôte de rendu non fait : migration 010 (`viewport_camera`, une par projet), `FScenoViewportCamera` (cible, lacet, élévation, distance, largeur ortho, mode filaire/ombré/rendu, bloom, exposition) et `ScenoViewport` — orbite avec élévation bornée à ±89,9°, molette à 10 % par cran, panoramique à l'échelle de la distance (0,8635 cm/px à 10 m sur 1080 px), vol libre au temps réel, presets dessus/face/côté orthographiques, grille adaptative 1 m / 10 cm / 1 cm, assainissement des valeurs aberrantes. La caméra est enregistrée par projet et **survit au rechargement** (`Sceno.Viewport.Camera`), sans change set ni undo : la déplacer n'est pas une édition. `Sceno.Viewport.Navigation` vérifie 30 valeurs chiffrées. Voir [`Docs/Viewport.md`](Docs/Viewport.md). **Reste le principal** : `SScenoViewport` + `FScenoViewportClient` runtime, entrées souris/clavier branchées, grille réellement dessinée, modes de rendu appliqués, post-process, mesure de fps et capture — donc les critères « 60 fps », « grille lisible » et « bascule instantanée » restent non mesurés.
→ **Hôte livré le 2 décembre 2026** : plugin `ScenoViewport` (module **Runtime**, sans `UnrealEd`), `FScenoViewportClient : FViewportClient` et `SScenoViewport` (`SViewport` + `FSceneViewport`), entrées souris/clavier branchées (orbite bouton gauche, pan bouton milieu, molette, W/S/A/D/E/C, pavé 1/3/7/5), grille métrique **dessinée** par `FCanvas`, projection et dimensionnement testables. Ouverture par la commande `ScenoViewport.Open` ou l'option `-ScenoViewportWindow`. **Vérifié à l'écran** : la fenêtre `ScenoSuite - Viewport (E17)` s'affiche et montre la grille en perspective (capture `Saved/Screenshots/viewport-window.png`) ; la fenêtre de l'éditeur s'affichait aussi (`editor-window.png`) — la limite « fenêtre jamais affichée » des étapes précédentes était donc fausse. `Sceno.Viewport.Projection`, `.Grid`, `.Input`, `.Client` ajoutés (153 tests). Reste : aucune géométrie de scène, pas de picking, pas de fps mesuré, entrées non exercées à la souris réelle.
→ **Mesure de cadence (2 décembre 2026)** : `FScenoFrameStats` compte les `Draw` du client et `-ScenoProof` capture et journalise sans clic. Défaut trouvé : une `FSceneViewport` ne se redessine que sur invalidation — la fenêtre n'affichait qu'une image jusqu'à l'ajout de `SceneViewport->InvalidateDisplay()`. Mesure : **32,0 fps** sur 722 images en jeu, **31,9 fps** pour la boucle moteur elle-même, identique avec `r.VSync 0` et `t.MaxFPS 120` ; 3,5–5,3 fps dans l'éditeur en arrière-plan. **Le critère « 60 fps sur 300 fixtures » n'est donc pas atteint** — et le plafond n'est pas la grille (37 segments) mais la machine ; rien n'a été mesuré avec des fixtures, que le viewport ne dessine pas encore. Voir [`Docs/Viewport.md`](Docs/Viewport.md) §6.
→ **Diagnostic du plafond (2 décembre 2026)** : instrumentation de `Draw()` avec temps par image (FrameStats, BuildGrid, Canvas, total) + CVar `ScenoViewport.DrawGrid`. Résultats : grille activée 30,3 fps (Draw 0,03 ms), grille désactivée 39,9 fps (Draw 0,002 ms), plan « Haute performance » +1,4 fps. **Verdict : le viewport ne peut pas atteindre 60 fps sur ce poste** — le moteur plafonne à ~40 fps même sans rien dessiner ; le goulot est le pipeline Slate/RHI, pas notre code (0,03 ms). Pistes : pilote GPU, batching des appels canvas, réduction de la complexité de la grille. Voir [`Docs/Viewport.md`](Docs/Viewport.md) §6 « Diagnostic du plafond ».

#### E18 — Sélection et picking 3D
- **Objectif** : cliquer sur un objet dans la 3D pour le sélectionner (base de toute édition).
- **Dépend de** : E17, E07.
- **Ce qu'elle demande** : picking par rayon (réutiliser `UScenoSceneSubsystem::QueryRay` ou le hit-test des composants), survol (outline), sélection multiple (Ctrl/Maj/rectangle), marquee, sélection par calque/type, « sélectionner tout », focus caméra `F`.
- **Travail** : `FScenoPicking` (rayon écran → monde, priorité, tolérance), `SScenoSelectionOverlay` (contours), intégration au viewport.
- **Ce que ça doit donner** : clic sur un projecteur = sélection immédiate, contour visible ; rectangle = sélection de zone ; double-clic = cadrage.
- **Critères d'acceptation** : picking fiable sur 300 objets superposés ; rectangle sans frame-drop ; sélection identique après undo.
- **Preuve** : test de picking (rayons connus) + capture.
- **Risques** : picking sur des acteurs sans collision → utiliser les bounds des composants.

#### E19 — Gizmos de transformation, visée et accrochage
- **Objectif** : placer et orienter précisément (le geste central d'un logiciel de scène).
- **Dépend de** : E18.
- **Ce qu'elle demande** : gizmos translation/rotation/échelle (axes + plans), mode local/monde, aimantation : grille (1 m, 10 cm), angles (5°/15°), truss (accroche au rail), surface (sol/plateau), alignement sur un autre objet ; outil « viser un point » (aim) et « viser le public » ; verrouillage d'axe ; saisie numérique (taper une valeur pendant le drag).
- **Travail** : `FScenoTransformGizmo` (ou réutilisation `FWidget` de UE si module éditeur), `FScenoSnapping` (candidats : grille, truss, fixtures), `FScenoAimSolver`, écriture base à la fin du geste (une transaction).
- **Ce que ça doit donner** : déplacer un projecteur avec accroche au centimètre, taper `2.5` Entrée pour une hauteur exacte, cliquer sur un objet pour le viser, tout ça annulable.
- **Critères d'acceptation** : précision au mm ; accroche visible (indicateur) ; une transaction par geste ; undo restaure position **et** rotation ; aucun « saut » lors du changement de mode.
- **Preuve** : test (positions attendues) + captures.
- **Risques** : gizmos Slate maison = beaucoup de travail → réutiliser les widgets UE si le module reste éditeur.

#### E20 — Placement et duplication
- **Objectif** : peupler une scène vite (ce qui prend des heures ailleurs).
- **Dépend de** : E19.
- **Ce qu'elle demande** : glisser un type depuis la palette → création au point sous la souris (avec sol/truss), duplication (Ctrl+D), miroir, réseau linéaire (n × espacement) et circulaire (rayon, angle), alignement (X/Y/Z), répartition régulière, copie de propriétés (patch, accessoires), numérotation automatique (`MH-01`, `MH-02`…).
- **Travail** : `FScenoPlacementTool`, `FScenoDuplicateTool` (array/mirror), règles de nommage, création en lot via `InsertBatch` + un seul change set + une seule transaction d'undo.
- **Ce que ça doit donner** : créer 12 moving heads en un réseau de 12 en 3 clics, avec patch auto et noms séquentiels.
- **Critères d'acceptation** : réseau de 50 en < 1 s ; une seule étape d'undo ; patch sans conflit ; noms uniques.
- **Preuve** : log `[ScenoScene] batch created=50` + test + capture.
- **Risques** : création en lot et undo doivent être transactionnels (ne pas laisser 25 objets si ça échoue au 26e).

#### E21 — Vues techniques et caméras
- **Objectif** : passer de la 3D au plan sans changer d'outil.
- **Dépend de** : E17.
- **Ce qu'elle demande** : vues orthographiques avec échelle (1:50, 1:100), coupes (plan de coupe Z), caméras nommées (« Vue public », « Caméra 1 »), marque-pages de caméra, vue « plan de scène » (dessus, avec symboles).
- **Travail** : `FScenoCameraBookmarks`, `SScenoViewBar`, projection ortho paramétrée.
- **Ce que ça doit donner** : basculer 3D ↔ plan de dessus coté en un clic, avec la même sélection.
- **Critères d'acceptation** : 6 vues enregistrées par projet ; coupe fonctionnelle ; échelle affichée correcte (vérifiée sur une cote connue).
- **Preuve** : capture comparée 3D/plan + test d'échelle.

#### E22 — Mesures, guides et zones de sécurité
- **Objectif** : éviter les erreurs de terrain (hauteur, distances, dégagements).
- **Dépend de** : E17 ; `Safety/ScenoSafetyZone.h` existant.
- **Ce qu'elle demande** : outil de mesure (distance, angle, hauteur), guides (lignes/plans), affichage des zones de sécurité (laser, pyro, public), distances réglementaires (ex. hauteur mini laser) avec alerte visuelle.
- **Travail** : `FScenoMeasureTool`, rendu des guides, `FScenoSafetyOverlay` (volumes colorés), rapport de conformité.
- **Ce que ça doit donner** : mesurer 12,40 m entre deux ponts ; voir un volume rouge si un laser balaie la zone public.
- **Critères d'acceptation** : mesures exactes au cm sur un cas test ; zones visibles et désactivables ; alerte listée dans un panneau.
- **Preuve** : test de calcul + capture.

---

### Phase D — Lumière et photométrie

#### E23 — Rendu des faisceaux par fixture
- **Objectif** : que la 3D ressemble à la scène réelle (faisceau, couleur, zoom, focus, gobo).
- **Dépend de** : E09, E17, E15.
- **Ce qu'elle demande** : matériau de faisceau volumétrique (déjà utilisé par les lasers) paramétré par fixture (angle, intensité, couleur, iris, gobo), halo au sol, source lumineuse (spot) avec atténuation, budget de performance (LOD : cône simplifié au-delà de X mètres), option « beau rendu » vs « édition fluide ».
- **Travail** : `UScenoBeamComponent` enrichi (zoom/focus/iris/gobo), `UMaterialInstanceDynamic` par fixture, pooling, `r.SceneColorFringeQuality` etc. si nécessaire ; mesure avant/après.
- **Ce que ça doit donner** : un projecteur à 30 m projette un cône crédible sur le sol, avec la couleur et le gobo choisis ; 32 faisceaux restent fluides.
- **Critères d'acceptation** : 32 faisceaux à ≥ 50 fps en 1080p sur la machine cible (RX 580) ; changement de couleur/zoom sans recompilation de shader ; consommation GPU mesurée et documentée.
- **Preuve** : `Sceno.MeasureLaser`-like probe pour la lumière (`Sceno.MeasureLight`) + captures + tableau fps.
- **Risques** : les faisceaux volumétriques coûtent cher → LOD obligatoire, sinon la scène devient inutilisable.

#### E24 — Photométrie interactive
- **Objectif** : répondre à « y a-t-il assez de lux sur cette zone ? » sans quitter l'app.
- **Dépend de** : E23 ; `ScenoPhotometry` existant.
- **Ce qu'elle demande** : IES du type appliqué automatiquement à chaque fixture (`SetProfile`), calcul de lux sur surfaces (`AScenoLuxSurfaceActor`), fausses couleurs dans le viewport (heatmap), seuils (ex. 800 lux jardin), mode « calculer seulement la sélection », cache et invalidation.
- **Travail** : `FScenoLuxOverlay` (texture de heatmap projetée), `SScenoPhotometryPanel` (seuil, unité, mode, export), calcul incrémental (ne recalculer que ce qui a bougé).
- **Ce que ça doit donner** : appuyer sur « Calculer » affiche une carte de chaleur sur le plateau avec les zones sous le seuil en rouge ; changer une hauteur recalcule en < 500 ms pour 20 sources.
- **Critères d'acceptation** : résultat identique (±2 %) au calcul de référence existant ; recalcul incrémental correct ; seuils persistés ; export CSV/PNG de la carte.
- **Preuve** : test de non-régression photométrie + capture heatmap + chrono.
- **Risques** : validation physique impossible (pas de luxmètre) → la référence reste le modèle IES, à documenter comme limite.

#### E25 — DMX live (entrée/sortie réseau)
- **Objectif** : brancher une vraie console et voir la scène bouger ; base du « live ».
- **Dépend de** : E11 ; `Net/ArtNetReceiver.h`, `SacnReceiver.h`, `UScenoDmxSubsystem`, `ScenoDmxBuffer` existants.
- **Ce qu'elle demande** : configuration des interfaces (IP, univers, multicast), mapping canal DMX → propriété de fixture (intensité, couleur, pan, tilt, zoom, gobo), valeurs par défaut/hold last look, monitoring (barres de niveau par canal), mode sortie (envoyer le patch vers un node), tests de perte de paquet.
- **Travail** : `FScenoDmxMapping` (table canal→attribut, dérivée du GDTF), `SScenoDmxMonitor`, `Sceno.Dmx.Start/Stop/Status` commandes, intégration au viewport (les faisceaux suivent le DMX).
- **Ce que ça doit donner** : lancer un outil type QLC+/grandMA onPC sur localhost, monter un fader → le faisceau correspondant change dans la 3D, à ~40 fps.
- **Critères d'acceptation** : 512 canaux sur 2 univers à 40 Hz sans perte mesurée ; latence < 50 ms ; décrochage réseau signalé et repris ; aucun crash sur paquet malformé.
- **Preuve** : test loopback Art-Net (émetteur interne) + log de compteurs + vidéo courte.
- **Risques** : pas de console physique disponible → valider avec un émetteur de test interne (à écrire, E34).

---

### Phase E — Structure et rigging

#### E26 — Objets structure dans la scène
- **Objectif** : que le calcul de structure porte sur la vraie géométrie, pas sur des nombres saisis à la main.
- **Dépend de** : E12, E19.
- **Ce qu'elle demande** : types d'objets (truss droit, tour, pied, élingue, palan, plaque), paramètres (section, longueur, charge admissible, poids au mètre), placement et accroche des fixtures sur le truss (héritage du transform), contraintes (un palan tient un truss).
- **Travail** : `AScenoTrussActor`, `AScenoHoistActor`, `FScenoStructureGraph` (nœuds/portées), conversion vers `FScenoStructuralModel` (existant), overlay de déformation.
- **Ce que ça doit donner** : poser un truss de 12 m sur deux palans, y accrocher 8 projecteurs, et voir le calcul se remplir automatiquement.
- **Critères d'acceptation** : les charges se cumulent correctement (vérifié sur un cas à la main) ; déplacer un palan recalcule ; 10 truss / 100 fixtures sans latence.
- **Preuve** : test de cumul de charges + capture + log.

#### E27 — Rigging : UI de calcul, alertes et rapport
- **Objectif** : exploiter `TrussSolver` (déjà écrit) de façon utilisable et vérifiable.
- **Dépend de** : E26.
- **Ce qu'elle demande** : panneau de résultats par portée (charge, réactions, moment max, flèche, contrainte, ratios, facteur de sécurité), code couleur, liste d'alertes (`FScenoRiggingAlert`), saisie des coefficients de sécurité, export du rapport (PDF/CSV), persistance (`FScenoRiggingPersistence`).
- **Travail** : `SScenoRiggingPanel` (table + alertes), `FScenoRiggingReportWriter`, bouton « Recalculer la scène », historique des calculs.
- **Ce que ça doit donner** : un rapport lisible avec « portée 12 m — 840 kg — flèche 18 mm (L/666) — utilisation 0,72 — OK » et une alerte rouge si dépassement.
- **Critères d'acceptation** : résultats conformes aux tests du solveur ; alertes cohérentes ; export PDF ouvert et lisible ; persistance relue au rechargement.
- **Preuve** : PDF produit + test + capture.
- **Risques** : les formules sont déjà là mais non validées par un bureau d'études → mentionner explicitement « outil d'aide, pas de note de calcul certifiée ».

---

### Phase F — Plan technique 2D

#### E28 — Éditeur de feuille (mise en page)
- **Objectif** : produire le livrable papier (le plan que l'on donne au plateau).
- **Dépend de** : E21 ; `ScenoLayout`, `ScenoVector` existants.
- **Ce qu'elle demande** : feuille A3/A1 avec cartouche, viewports (vue de dessus échelle 1:50, vue de face, détail), placement de symboles de fixtures, cotation (réutiliser `FScenoDimension`), légende automatique, grille d'accroche, zoom/pan, multi-feuilles.
- **Travail** : `SScenoSheetEditor` (canvas 2D), outils (sélection, cote, texte, symbole, viewport), rendu via `FScenoDrawing`/`FScenoProjection`, historique (`RecordRevision` existant).
- **Ce que ça doit donner** : une feuille A3 avec plan de dessus coté, symboles de projecteurs, cartouche rempli, prête à imprimer.
- **Critères d'acceptation** : cotes exactes (vérifiées contre la 3D) ; symboles conformes à la légende ; validation de feuille sans erreur ; impression à l'échelle exacte.
- **Preuve** : PDF/PNG de la feuille + test de cote.

#### E29 — Exports (PDF, DXF, CSV)
- **Objectif** : livrer des fichiers utilisables par les tiers.
- **Dépend de** : E28.
- **Ce qu'elle demande** : export PDF vectoriel, DXF (calques par type), CSV patch/inventaire/câblage (déjà), PNG haute résolution, nommage et dossier de sortie.
- **Travail** : `FScenoPdfWriter` (ou impression Windows → PDF), `FScenoDxfWriter`, entrées de menu `Fichier > Exporter > …`, tests de contenu.
- **Ce que ça doit donner** : trois fichiers par projet exportés en un clic, cohérents entre eux (même numérotation, même patch).
- **Critères d'acceptation** : PDF ouvert sans erreur, texte sélectionnable ; DXF ouvert dans un lecteur CAO ; CSV sans ligne vide ; cohérence croisée vérifiée par test.
- **Preuve** : les trois fichiers + test de cohérence.

---

### Phase G — Show (laser, pyro, vidéo, timeline)

#### E30 — Laser : fixtures et éditeur de show
- **Objectif** : passer de la démo `Sceno.MeasureLaser` à une vraie programmation.
- **Dépend de** : E23, E25 ; `UScenoLaserComponent`, `FScenoLaserShow` existants.
- **Ce qu'elle demande** : type « laser » dans la bibliothèque, attachement du composant, éditeur de show (images clés : positions, couleurs, motifs, blanking), prévisualisation temps réel, export ILDA, synchronisation BPM/temps.
- **Travail** : `AScenoLaserActor` (ou fixture de type laser), `SScenoLaserShowEditor`, `FScenoShowTransport`, cache de rendu (le probe a montré 4 lasers à 62 fps : c'est le budget de départ).
- **Ce que ça doit donner** : créer un show de 2 motifs sur 8 lasers, le lire dans la 3D, l'exporter en ILDA.
- **Critères d'acceptation** : lecture fluide (≥ 60 fps, 8 lasers, 640×360 déjà mesuré) ; édition sans à-coup ; export ILDA relu par un parseur existant ; undo sur les images clés.
- **Preuve** : mesure fps (probe existant) + fichier ILDA + capture.

#### E31 — Pyro : objets, zones, séquences
- **Objectif** : gérer des effets pyro dans la scène avec les garde-fous nécessaires.
- **Dépend de** : E22, E30 ; systèmes Niagara existants (4 validés).
- **Ce qu'elle demande** : type « pyro » (gerb, mine, flame), hauteur/durée/rayon, attachement à une position, zones de sécurité automatiques (rayon + hauteur), séquence (déclenchement à un timecode), avertissements (distance au public, plafond), mode « armé/désarmé ».
- **Travail** : `AScenoPyroActor`, `FScenoPyroSequence`, `FScenoPyroSafetyValidator`.
- **Ce que ça doit donner** : placer 6 gerbs, voir leurs volumes de sécurité, lancer une séquence et la voir dans la 3D.
- **Critères d'acceptation** : 6 effets simultanés sans chute de fps > 20 % ; validation sécurité bloque un tir hors zone ; séquence rejouable.
- **Preuve** : mesure fps + capture + rapport de sécurité.
- **Risques** : sécurité pyro = sujet réglementaire ; l'app doit rester un outil de prévisualisation, pas une autorisation de tir.

#### E32 — Vidéo et média serveur
- **Objectif** : visualiser les surfaces vidéo et les sources.
- **Dépend de** : E17 ; `Video/*` existants (`UScenoVideoSurfaceComponent`, `ScenoVideoSources`).
- **Ce qu'elle demande** : ajout d'une surface, choix d'une source (fichier, caméra, capture), mapping, luminosité, mode « écran » vs « LED » (pixel pitch), prévisualisation.
- **Travail** : `AScenoVideoSurfaceActor` (ou composant sur fixture), panneau source, gestion du décodage.
- **Ce que ça doit donner** : poser un écran 8×4 m, lui donner une vidéo, la voir dans la 3D.
- **Critères d'acceptation** : lecture 1080p fluide ; changement de source à chaud ; sauvegarde du mapping.
- **Preuve** : capture + mesure de décodage.

#### E33 — Timeline, cue list et playback
- **Objectif** : programmer une séquence complète (le « show »).
- **Dépend de** : E30, E31, E32.
- **Ce qu'elle demande** : timeline multi-pistes (par groupe/calque), keyframes (intensité, couleur, position, zoom), cue list (liste ordonnée avec timecode), transport (play/pause/stop/loop), scrubbing, enregistrement « live » des changements, export/import de la séquence.
- **Travail** : `FScenoTimeline` (données), `SScenoTimelineWidget`, `FScenoPlaybackEngine` (échantillonnage, interpolation), intégration au DMX buffer (le show pilote les fixtures comme le ferait une console).
- **Ce que ça doit donner** : une séquence de 2 minutes avec 4 cues, jouée dans la 3D et envoyée en DMX sortant.
- **Critères d'acceptation** : lecture stable à 60 fps avec 20 pistes ; scrubbing sans à-coup ; cue déclenchée à ±10 ms ; sauvegarde/chargement fidèles.
- **Preuve** : mesure de dérive + capture + test de relecture.

---

### Phase H — Live, entrées et intégrations

#### E34 — Entrées protocoles et monitoring
- **Objectif** : rendre l'app utilisable en régie (OSC, CITP, PSN/RTTrPM, LiveLink).
- **Dépend de** : E25.
- **Ce qu'elle demande** : écouteurs (`OscDriver`, `CitpDriver`, récepteurs PSN/RTTrPM déjà écrits), mapping vers le modèle (position d'acteur, cue, paramètre de fixture), moniteur de trafic (paquets/s, erreurs), émulateur intégré pour tester sans console.
- **Travail** : `FScenoProtocolHub`, `SScenoNetworkMonitor`, `FScenoTestSender` (Art-Net + OSC).
- **Ce que ça doit donner** : envoyer un OSC `/sceno/cue/2` depuis un téléphone → la cue part ; voir le compteur de paquets.
- **Critères d'acceptation** : 4 protocoles testés en boucle locale ; aucune fuite de socket ; latence mesurée.
- **Preuve** : logs + test loopback.

#### E35 — NDI / Spout (bloqué)
- **Objectif** : entrée/sortie vidéo professionnelle.
- **Dépend de** : décision d'installation du SDK.
- **État actuel** : `bSdkCompiled=false`, `C:/Program Files/NDI` absent, aucun `SpoutDX.dll`. **Rien n'est testable** sans SDK/runtime ; installation non autorisée à ce jour.
- **Ce qu'elle demande** : SDK NDI (licence) ou SpoutDX (open source), build conditionnel, interface d'abstraction, tests avec une source réelle.
- **Ce que ça doit donner** : recevoir un flux NDI comme source vidéo dans la scène.
- **Critères d'acceptation** : flux reçu et affiché ; chute de flux gérée ; build sans SDK toujours possible (feature off).
- **Preuve** : à produire après installation.
- **Risques** : dépendance externe, licence, machine sans GPU dédié.

---

### Phase I — Qualité, performance et livraison

#### E36 — Tests manquants
- **Objectif** : couvrir ce qui n'est pas testé aujourd'hui (le plus fragile).
- **Dépend de** : E09–E33 au fil de l'eau.
- **Ce qu'elle demande** : tests du composant `UScenoPhotometryComponent` (profil procédural vs IES, dimming, maintenance factor), tests `ScenoRiggingPersistence`, tests des nouveaux modules (allocateur de patch, import/export MVR, unités, picking, undo), tests d'UI headless (commande `Sceno.UI.*` déjà en place).
- **Travail** : fichiers de tests par module ; tableau de couverture ; intégration à la commande de CI.
- **Ce que ça doit donner** : 100 % des modules avec au moins un test de leur contrat public ; nombre de tests affiché et suivi.
- **Critères d'acceptation** : suite complète verte ; aucun test qui « passe » en avalant une erreur ; couverture documentée par module.
- **Preuve** : log `Automation Test Queue Empty N tests performed` + tableau.

#### E37 — Budget de performance et profilage
- **Objectif** : ne pas livrer une app qui rame.
- **Dépend de** : E23, E17.
- **Ce qu'elle demande** : scénarios de référence (scène 1 : 16 projecteurs / 3 truss ; scène 2 : 64 projecteurs / 8 lasers / 2 écrans), mesures CPU/GPU (ms moyen, p99), profils (`-trace=cpu,gpu,frame`), budget par frame et par système.
- **Travail** : `FScenoPerfProbe` étendu (déjà utilisé pour les lasers), budgets écrits, tests de non-régression de perf (seuil).
- **Ce que ça doit donner** : un tableau mesuré par scène de référence, sur la machine cible, avec le goulot identifié.
- **Critères d'acceptation** : 60 fps en 1080p sur la scène 1 ; 50 fps sur la scène 2 ; p99 < 25 ms ; aucune régression > 10 % entre deux builds.
- **Preuve** : logs `RESULTAT …` + captures de profil.

#### E38 — Packaging et installateur
- **Objectif** : livrer `ScenoSuite.exe` installable.
- **Dépend de** : E01 (A ou C), E05.
- **Ce qu'elle demande** : cible `ScenoSuite` (existe) + compléter `Config/DefaultGame.ini` (déjà : `ProjectName`, `ProjectVersion=0.1.0`, `CompanyName` ; à ajouter : cartes à cuire, icône, `[/Script/UnrealEd.ProjectPackagingSettings]`), `BuildCookRun` scripté, assets de démarrage, signature, installeur (Inno Setup ou MSIX), raccourci, désinstalleur, mise à jour.
- **Travail** : script `Build/Package.ps1`, `Config/DefaultGame.ini`, manifeste d'installation, tests sur machine vierge.
- **Ce que ça doit donner** : un installeur de ~x centaines de Mo, installé sur une machine sans UE, qui lance l'app et ouvre le projet d'exemple.
- **Critères d'acceptation** : installation sur machine vierge sans Visual Studio ni UE ; démarrage < 5 s ; désinstallation propre ; aucun fichier de développement (`Binaries` de debug, PDB) livré.
- **Preuve** : installeur + capture de la machine vierge + journal d'installation.

#### E39 — Documentation et projet d'exemple
- **Objectif** : que quelqu'un d'autre que nous puisse s'en servir.
- **Dépend de** : E38.
- **Ce qu'elle demande** : guide de démarrage (créer un projet, placer 8 projecteurs, patcher, calculer, exporter), référence des raccourcis, guide des formats (MVR/GDTF/`.sceno`), projet d'exemple livré (scène 12×8 m, 16 projecteurs, 2 truss, plan A3).
- **Travail** : `Docs/` (démarrage, raccourcis, formats, FAQ), projet `Examples/SceneDemo.sceno`.
- **Ce que ça doit donner** : un nouvel utilisateur crée et exporte sa première scène en suivant le guide, sans aide.
- **Critères d'acceptation** : guide testé par une personne extérieure ; projet d'exemple s'ouvre et se lit ; captures à jour.
- **Preuve** : guide + projet d'exemple + retour de test.

#### E40 — Marketplace et extensions intégrées
- **Objectif** : exploiter l'installateur de plugins déjà écrit.
- **Dépend de** : E38 ; `ScenoMarket` existant.
- **Ce qu'elle demande** : clé publique Ed25519 du portail (absente : `bSdkCompiled`/clé non fournie), UI d'installation (liste, versions, compatible, dépendances), désinstallation, vérification de signature, redémarrage contrôlé.
- **Travail** : `FScenoMarketClient`, `SScenoMarketPanel`, procédure de publication des plugins.
- **Ce que ça doit donner** : installer un plugin signé depuis l'app, le voir apparaître dans les extensions actives.
- **Critères d'acceptation** : plugin valide installé ; signature invalide refusée avec message ; rollback en cas d'échec.
- **Preuve** : log d'installation + captures.
- **Blocage** : sans clé publique, l'installation reste impossible — documenter comme bloqué.

---

## 5. Ordre d'exécution et dépendances

```
E01 E02 E03            (cadrage, bloquant)
  └─ E04 E05 E06 E07 E08        (socle applicatif)
       └─ E09 E10 E11 E12 E13 E14 E15 E16   (modèle de scène)
            └─ E17 E18 E19 E20 E21 E22      (édition 3D)
                 ├─ E23 E24 E25             (lumière)
                 ├─ E26 E27                 (structure)
                 ├─ E28 E29                 (plan 2D)
                 └─ E30 E31 E32 E33         (show)
                      └─ E34 (E35 bloqué)
                           └─ E36 E37 E38 E39 E40  (qualité, livraison)
```

Chemin le plus court vers une **v1 utilisable** (créer et gérer une scène) : **E01 → E05 → E07 → E09 → E10 → E11 → E17 → E18 → E19 → E20 → E06 → E38**. Soit 12 étapes ; le reste (lumière fine, structure, plan, show, live) est de la valeur ajoutée.

---

## 6. Blocages et dépendances externes

| Blocage | Impact | Ce qu'il faudrait | Statut |
|---|---|---|---|
| SDK NDI absent | Pas d'entrée/sortie vidéo pro (E35) | Installer le SDK NDI (licence) ou SpoutDX | Non autorisé, non testable |
| Pas de luxmètre | Photométrie non validée physiquement (E24) | Mesure terrain sur un projecteur connu | Impossible ici |
| Pas de console DMX physique | Validation Art-Net/sACN limitée (E25) | Console ou node, ou émulateur interne (E34) | Émulateur à écrire |
| Pas de fichiers GDTF/MVR de référence | Import non validé sur du réel (E10/E13) | 3 à 5 fichiers libres de droits dans `Tests/Data/` | À fournir |
| Clé publique Ed25519 absente | Marketplace inopérante (E40) | Clé du portail ScenoMarket | Bloqué |
| Projet non versionné | Aucun retour arrière, pas de CI | `git init` + `.gitignore` (E02) | À faire |
| Pas de build packagée | L'app n'existe pas en exécutable (E38) | `BuildCookRun` + installeur | À faire |
| Assets 3D (meshes de projecteurs) | Fixtures sans modèle crédible (E09) | Modèles libres ou procéduraux | À fournir |

---

## 7. Jalons

| Jalon | Contenu | Étapes | Résultat démontrable |
|---|---|---|---|
| **J1 — Socle** | Fenêtre app, projet, sauvegarde, sélection, undo | E01–E08 | On ouvre un projet, on le sauvegarde, on annule |
| **J2 — Scène** | Vrais projecteurs, types, patch, calques, MVR | E09–E16 | Une scène se crée et s'importe, patch éditable |
| **J3 — Édition 3D** | Viewport, sélection, gizmos, placement | E17–E22 | On place 50 projecteurs à la souris |
| **J4 — Lumière** | Faisceaux, photométrie, DMX | E23–E25 | La scène ressemble et réagit à une console |
| **J5 — Livrables** | Structure, plan, exports | E26–E29 | Un PDF coté et un CSV de patch sortent |
| **J6 — Show** | Timeline, laser, pyro, vidéo | E30–E33 | Une séquence se programme et se rejoue |
| **J7 — Produit** | Packaging, docs, tests, perf, market | E34–E40 | Un installeur, un guide, un projet d'exemple |

---

## 8. Conventions de code et de vérification

- **PIMPL** : comme déjà fait pour `SScenoWorkspace` — types incomplets derrière `TUniquePtr`, constructeur/destructeur définis dans le `.cpp` (sinon C4150 dans les autres unités).
- **Ne pas appeler** `FScenoDatabase::IsOpen()` depuis un module qui ne lie pas SQLiteCore (LNK2019 sur `FSQLiteDatabase::IsValid`) : garder un booléen d'état (`bDataSessionOpen`).
- **Écritures** : toujours via la session d'édition (transaction + change set + undo), jamais `FScenoFixtureRepo::Insert` directement depuis une vue.
- **Source de vérité** : base → cache → bus → vues. Aucune vue ne lit la base en boucle.
- **Tests** : un contrat public = un test. Pas de test qui avale une erreur.
- **Logs** : `[Sceno<Module>] clé=valeur` ; jamais de `LogTemp` dans le code neuf.
- **Mesures** : toute affirmation de performance vient d'un `RESULTAT …` dans un log, jamais d'une impression.

Commandes de vérification (déjà utilisées) :

```bash
# build
export MSYS2_ARG_CONV_EXCL='*'
"C:/Program Files/Epic Games/UE_5.5/Engine/Build/BatchFiles/Build.bat" ScenoSuiteEditor Win64 Development \
  -Project="C:/Users/mateo/Downloads/Major-Project/Majar-freebuff/ScenoSuite.uproject" -WaitMutex -NoHotReloadFromIDE

# tests
UnrealEditor-Cmd.exe "…/ScenoSuite.uproject" -ExecCmds="Automation RunTests Sceno; Quit" \
  -unattended -nopause -nosplash -log -abslog="Saved/Logs/ScenoTests.log"

# mesure rendu (PIE)
UnrealEditor-Cmd.exe "…/ScenoSuite.uproject" /Game/Maps/L_ScenoLaserTest -game \
  -RenderOffscreen -ResX=640 -ResY=360 -ExecCmds="Sceno.MeasureLaser 35 120 3" \
  -ScenoExitWhenDone -unattended -nopause -nosplash -log -abslog="Saved/Logs/ScenoPIE.log"
```

---

## 9. Annexe A — Schéma de base actuel

Migrations présentes : `001_init.sql`, `002_add_inventory_condition.sql`, `003_add_revision.sql`, `004_add_state.sql`.

```sql
CREATE TABLE fixture_type (
  id TEXT PRIMARY KEY, name TEXT, manufacturer TEXT,
  gdtf_blob BLOB, footprint INTEGER, modes_json TEXT
);

CREATE TABLE fixture (
  id TEXT PRIMARY KEY, project_id TEXT, layer_id TEXT,
  type_id TEXT REFERENCES fixture_type(id),
  dmx_mode TEXT, universe INTEGER, address INTEGER,
  pos_x REAL, pos_y REAL, pos_z REAL,
  rot_pitch REAL, rot_yaw REAL, rot_roll REAL,
  meta_json TEXT
  -- + revision (migration 003)
);
```

**Extensions nécessaires** (à créer dans les étapes indiquées) :

| Table | Contenu | Étape |
|---|---|---|
| `accessory` | gobos, gélatines, diffuseurs + transmission | E15 |
| `power_circuit` | circuits, phases, ampérage | E16 |
| `structure` | truss, palans, portées | E26 |
| `camera_bookmark` | caméras nommées | E21 |
| `timeline` / `cue` / `keyframe` | show | E33 |
| `scene_group` | groupes nommés | E12 |
| `undo_journal` (option) | historique lisible | E06 |

Contraintes déjà connues : `fixture.type_id` **référence** `fixture_type(id)` et `foreign_keys=ON` → insérer le type avant la fixture (déjà géré par `UpsertType`).

---

## 10. Annexe B — Ce qui existe et ne doit pas être réécrit

- `FScenoFixtureCache` (`Reload`, `ApplyChangeSet`, `BindActor`, `GetAll`) — consommé par la vue.
- `FScenoChangeBus` (canaux `All` et `Fixture.<id>`, anti-écho par `TransactionId`).
- `FScenoUndoStack` (500 transactions, republie en `Origin = UndoRedo`).
- `FScenoProjectFile` (archive + base + assets + CRC).
- `FMvrParser` / `FMvrWriter` / `FGdtfParser`.
- `FScenoFixtureRepo` (dont `CountAtAddressInProject` pour l'allocation).
- `UScenoSceneSubsystem` (entités, hiérarchie, octree, requêtes spatiales).
- `FScenoSpanResult` / `FScenoHoistResult` / `FScenoStructureResult` / `FScenoRiggingAlert`.
- `FScenoSheetDocument`, `ScenoSheetEditor::AddViewport`, `RecordRevision`, `FScenoLayoutExport::WriteCsv*`.
- `ScenoVector` (projection, lignes cachées, cotes, symboles).
- `ArtNetReceiver` / `SacnReceiver` / `ScenoDmxBuffer` / `DmxThread` ; `OscDriver` / `CitpDriver` ; `PsnParser` / `RttrpmParser` / `LiveLinkSource`.
- `UScenoLaserComponent` (`SetShow`, `ApplyTimecode`, `SetFrame`), `AScenoHazeActor`, systèmes pyro Niagara.
- `Sceno.UI.DropFixture`, `Sceno.OpenUI`, `Sceno.MeasureLaser`, `Sceno.MeasurePerf`, `Sceno.DiagNiagara`.

---

## 11. Annexe C — Journal des mises à jour

| Date | Changement |
|---|---|
| 2026-12-01 | Création : inventaire vérifié, 9 décisions, 40 étapes, jalons J1–J7, blocages. |
