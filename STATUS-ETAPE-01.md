# Étape 01 — Architecture modulaire & Plugin Manager

Statut : **terminée et vérifiée** (UE 5.5.1, Visual Studio 2022 Build Tools 17.14, MSVC 14.44).

## Livrables

```
Majar-freebuff/
├── ScenoSuite.uproject
├── Config/                       DefaultEngine.ini, DefaultGame.ini
├── Source/
│   ├── ScenoSuite.Target.cs      Development/Shipping
│   ├── ScenoSuiteEditor.Target.cs
│   └── ScenoSuite/               module du jeu (GameMode de base)
├── Plugins/
│   ├── ScenoCore/                noyau : contrat, registre, graphe, manager
│   │   └── Source/ScenoCore/{Public,Private,Tests}
│   └── ScenoHelloExtension/      plugin de démonstration (ExplicitlyLoaded)
└── Docs/API/Core.md              API publique documentée
```

## Definition of Done

| Critère | État | Preuve |
|---|---|---|
| `ScenoCore` compile en Development | ✅ | `Build.bat ScenoSuiteEditor Win64 Development` → exit 0, `UnrealEditor-ScenoCore.dll` |
| `ScenoCore` compile en Shipping | ✅ | `Build.bat ScenoSuite Win64 Shipping` → exit 0, `ScenoSuite-Win64-Shipping.exe` |
| `ScenoHelloExtension` s'active / se désactive à chaud | ✅ | test `Sceno.Core.Extension.HotLoadUnload` : `Module decharge` puis `Module charge`, service retiré puis re-publié |
| Dépendances résolues par tri topologique | ✅ | test `Sceno.Core.DependencyGraph.TopologicalSort` (B avant A, C avant B, ordre déterministe) |
| Cycle de dépendances détecté et rejeté avec message clair | ✅ | test `...CycleDetected` : `Cycle detecte : ScenoTest.A -> ScenoTest.B -> ScenoTest.A`, aucun ordre produit |
| API publique documentée dans `Docs/API/Core.md` | ✅ | 10 sections : contrat, fabriques, registre, graphe, manager, subsystem, BP library, procédure d'ajout |

Tests d'automation : **5/5 en succès**

```
Sceno.Core.DependencyGraph.CycleDetected            Success
Sceno.Core.DependencyGraph.MissingDependency        Success
Sceno.Core.DependencyGraph.TopologicalSort          Success
Sceno.Core.Extension.HotLoadUnload                  Success
Sceno.Core.ServiceRegistry.Lifecycle                Success
Automation Test Queue Empty 5 tests performed.
```

## Reproduire

```bat
:: 1. Compilation éditeur (Development)
"C:/Program Files/Epic Games/UE_5.5/Engine/Build/BatchFiles/Build.bat" ^
  ScenoSuiteEditor Win64 Development -Project="<chemin>/ScenoSuite.uproject" -WaitMutex

:: 2. Compilation Shipping
"C:/Program Files/Epic Games/UE_5.5/Engine/Build/BatchFiles/Build.bat" ^
  ScenoSuite Win64 Shipping -Project="<chemin>/ScenoSuite.uproject" -WaitMutex

:: 3. Tests d'automation (headless)
"C:/Program Files/Epic Games/UE_5.5/Engine/Binaries/Win64/UnrealEditor-Cmd.exe" ^
  "<chemin>/ScenoSuite.uproject" ^
  -ExecCmds="Automation RunTests Sceno.Core" ^
  -TestExit="Automation Test Queue Empty" ^
  -unattended -nopause -nosplash -nullrhi -log
```

En éditeur : *Tools → Test Automation*, filtre `Sceno.Core`. Le résultat est aussi exporté
dans `Saved/Automation/index.html`.

## Points d'architecture retenus

1. **Chargement à chaud réel** : `"ExplicitlyLoaded": true` dans le `.uplugin` +
   `IPluginManager::MountExplicitlyLoadedPlugin` / `UnmountExplicitlyLoadedPlugin`.
   Le module n'est pas monté au démarrage même si `Enabled: true` ; le noyau décide.
2. **Instanciation par fabrique exportée** (`FScenoExtensionFactories`) : évite tout cast
   `IModuleInterface → interface`, interdit sans RTTI (désactivé dans UE).
3. **Noyau au niveau module**, initialisé sur `FCoreDelegates::OnPostEngineInit` :
   disponible dans l'éditeur hors PIE, donc utilisable pour recharger un plugin sans
   redémarrer l'éditeur.
4. **Tri de Kahn déterministe** (nœuds prêts consommés par ordre alphabétique) : l'ordre
   d'activation ne dépend jamais de l'ordre de découverte des plugins.
5. **Sûreté de type sans RTTI** : étiquette de type mémorisée à l'enregistrement
   (`ScenoServiceTypeName<T>()`), résolution croisée refusée et journalisée.
6. **Déchargement ordonné** : instance détruite → services retirés → code démonté, et refus
   explicite si une extension active dépend de celle qu'on décharge.

## Limites connues

- Un module dont le code est référencé par un objet `UObject` encore vivant ne peut pas être
  démonté : le noyau le signale (Warning) et laisse l'extension logiquement désactivée
  plutôt que de risquer un crash. Aucune extension actuelle n'est concernée.
- `ScenoHelloExtension` sert uniquement de banc d'essai ; il sera remplacé par les vrais
  plugins (`ScenoGraph`, `ScenoLight`, …) aux étapes suivantes.
- Le plugin est marqué `"ExplicitlyLoaded": true` : il n'apparaît donc pas dans le jeu
  packagé sans que le noyau le monte (comportement voulu).
