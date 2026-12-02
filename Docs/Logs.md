# Journalisation — catégories par sous-système

Étape **E03** du plan [`App.md`](../App.md). Objectif : filtrer un journal par
sous-système sans connaître l'arborescence du code, et n'avoir **qu'une seule
définition** par catégorie dans tout le projet.

Les chiffres de ce document sont mesurés (voir §5), pas estimés.

---

## 1. La taxonomie

Cinq catégories de sous-système, déclarées dans
`Plugins/ScenoCore/Source/ScenoCore/Public/ScenoLogs.h` et définies une seule fois
dans `ScenoCoreModule.cpp` :

| Catégorie | Sous-système | Ce qu'on y trouve |
|---|---|---|
| `LogScenoScene` | scène | création / retrait d'entités, attachements, requêtes spatiales |
| `LogScenoPatch` | patche DMX | sACN, Art-Net, CITP, OSC, sondes réseau, sous-système DMX |
| `LogScenoRender` | rendu | laser, pyro, haze, volumétrie, matériaux de rendu, sondes de performance |
| `LogScenoImport` | import | MVR, GDTF (et leurs rapports d'erreur) |
| `LogScenoApp` | application | fenêtre ScenoSuite, onglets, dépôt de fixtures, barre de statut |

Catégories plus fines conservées parce qu'elles portent un sous-domaine distinct :

| Catégorie | Module | Rôle |
|---|---|---|
| `LogScenoCore` | ScenoCore | noyau : extensions, registre de services, graphe de dépendances |
| `LogScenoData` | ScenoData | persistance : base, migrations, repos, cache |
| `LogScenoTracking` | ScenoCore | tracking temps réel (PSN, RTTrPM, Live Link) |
| `LogScenoVideo` | ScenoCore | buffers vidéo et sources |
| `LogScenoVector` | ScenoVector | plans, cotation, SVG |
| `LogScenoSuite` | ScenoSuite | module de jeu (déclarée, sans usage aujourd'hui) |
| `LogScenoHelloExtension` | ScenoHelloExtension | plugin d'exemple |
| `LogScenoShaderExample` | ScenoShaderExample | plugin d'exemple de shader |

## 2. La règle

- **Un fichier journalise dans une seule catégorie**, celle de son sous-système.
- **Une seule définition par catégorie** dans tout le projet : `DEFINE_LOG_CATEGORY`
  vit dans le module propriétaire, jamais dupliquée. C'est la même contrainte que
  l'unicité des symboles de portée fichier (§9.1 de `Conventions.md`) : deux
  `DEFINE_LOG_CATEGORY_STATIC` du même nom dans deux fichiers d'un même module
  cassent l'unity build.
- **Aucun `UE_LOG(LogTemp, ...)`** : une ligne non catégorisée est impossible à filtrer.
- Le préfixe du message nomme l'**émetteur**, la catégorie nomme le **sous-système**.
  Les deux coïncident souvent (`[ScenoData]`), pas toujours : une sonde de rendu
  écrit `[ScenoLaserPerf]` dans `LogScenoRender`. Le préfixe reste utile pour
  distinguer deux sondes d'un même sous-système.
- Format des messages : préfixe entre crochets, puis des paires `clé=valeur` quand
  c'est naturel.

```
[ScenoUI] Fixture deposee moving-head : id=3f2a1b0c… patch=1.1-16 cache=4 base=4 acteur=4
[ScenoScene] entite creee : id=42 parent=0
[ScenoImport] GDTF refuse : file=… error=…
```

## 3. Niveaux

| Niveau | Usage |
|---|---|
| `Display` | état durable : fichier importé, fixture déposée, base ouverte |
| `Warning` | opération refusée mais application debout : import rejeté, écriture refusée |
| `Error` | invariant cassé : rare, à réserver |
| `Verbose` | une ligne par entité ou par trame : **désactivé par défaut** |

Les logs `Verbose` de `LogScenoScene` sont volontairement à ce niveau : activer la
scène en `Verbose` sur une scène réelle produirait des milliers de lignes.

## 4. Filtrer un journal

```
log LogScenoPatch Verbose
log LogScenoRender Verbose
log LogScenoScene  Verbose
```

En ligne de commande :

```
UnrealEditor-Cmd.exe "<projet>/ScenoSuite.uproject" -game \
  -LogCmds="LogScenoPatch Verbose, LogScenoRender Verbose"
```

## 5. Vérification (mesurée le 2 décembre 2026)

```
grep -rho "DEFINE_LOG_CATEGORY[_A-Z]*(\([A-Za-z]*\)" --include=*.cpp Plugins Source \
  | sed 's/.*(//' | sort | uniq -c
```

→ **13 catégories, 1 définition chacune**, aucune en double.

```
grep -rn "UE_LOG(LogTemp" --include=*.cpp --include=*.h Plugins Source | wc -l
```

→ **0**.

Usages par catégorie (même date, `grep -rho "UE_LOG(\([A-Za-z]*\)"`) :

| Catégorie | Appels |
|---|---|
| `LogScenoRender` | 89 |
| `LogScenoPatch` | 62 |
| `LogScenoCore` | 42 |
| `LogScenoTracking` | 28 |
| `LogScenoData` | 24 |
| `LogScenoVideo` | 14 |
| `LogScenoApp` | 8 |
| `LogScenoHelloExtension` | 6 |
| `LogScenoImport` | 4 |
| `LogScenoShaderExample` | 4 |
| `LogScenoVector` | 2 |
| `LogScenoScene` | 2 |
| `LogScenoSuite` | 0 (déclarée, réservée au module de jeu) |

Build `ScenoSuiteEditor Win64 Development` : **exit 0**. Suite `Sceno` : **109 tests,
109 Success, 0 échec**.

## 6. Ce que E03 a changé

| Avant | Après |
|---|---|
| `LogScenoDmx` (32 appels) + `LogScenoProtocol` (30 appels), deux catégories pour le même sous-système | `LogScenoPatch` (62) |
| 8 catégories dans ScenoVolumetrics (`PyroBuild`, `HazeBuild`, `VolumetricsEd`, `Perf`, `LaserPerf`, `HazeActor`, `Haze`, `Volumetrics`) + `LogScenoRender` statique dans ScenoRender | `LogScenoRender` (89), une seule définition |
| `LogScenoUI` + `LogScenoUIWorkspace`, deux définitions statiques dans le même module | `LogScenoApp` (8), une définition |
| 2 `UE_LOG(LogTemp, ...)` dans le matériau de fausses couleurs | `LogScenoRender` |
| Aucune catégorie pour la scène ni pour l'import | `LogScenoScene` (2), `LogScenoImport` (4) |

## 7. Reste à faire (hors E03)

- Les parseurs IES et LDT ne journalisent pas encore : leurs erreurs remontent par
  `OutError` vers l'appelant. Ils rejoindront `LogScenoImport` quand l'étape import
  (E28) les branchera.
- Les préfixes de message n'ont pas été réécrits (`[ScenoUI]` reste dans `LogScenoApp`) :
  les aligner demanderait de toucher 285 messages sans gain fonctionnel.
- `LogScenoSuite` est déclarée mais aucun code ne l'utilise encore.
