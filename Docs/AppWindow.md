# Fenêtre principale — E04

Étape **E04** du plan [`App.md`](../App.md) : passer d'un onglet d'éditeur à une
fenêtre d'application avec menus, barre d'outils, panneaux dockables, barre de statut
et raccourcis.

Module : `Plugins/ScenoApp` (type **Runtime** depuis la décision D1 d'E01), widgets
dans `Source/ScenoApp/Public/Widgets`. Aucune dépendance éditeur : le style est le
nôtre, et la disposition est enregistrée dans `Saved/Config/ScenoAppLayout.ini` et non
dans le fichier de disposition de l'éditeur.

---

## 1. Ce qui est livré

| Élément | Fichier | Rôle |
|---|---|---|
| `SScenoMainWindow` | `Widgets/SScenoMainWindow.{h,cpp}` | `SCompoundWidget` racine : menus, barre d'outils, dock, barre de statut |
| `FScenoAppStyle` | `Style/ScenoAppStyle.{h,cpp}` | jeu de style `ScenoAppStyle` : 3 brosses, 3 couleurs, sans texture |
| `FScenoLayoutManager` | `Layout/ScenoLayoutManager.{h,cpp}` | les quatre panneaux, la disposition `FTabManager`, le format compact |
| `FScenoAppCommands` | `Commands/ScenoAppCommands.{h,cpp}` | 10 commandes : entrée de menu, raccourci et règle d'activation |
| `FScenoAppStatusModel` | `Widgets/ScenoAppStatusModel.{h,cpp}` | modèle de barre de statut, pur (testable sans Slate) |
| `FScenoAppModule` | `ScenoAppModule.cpp` | enregistre commandes + style, commande console `Sceno.App.Open` |

### Les quatre zones

| Zone | Panneau | Identifiant |
|---|---|---|
| gauche | explorateur de scène | `Sceno.Panel.SceneExplorer` |
| centre | viewport | `Sceno.Panel.Viewport` |
| droite | inspecteur | `Sceno.Panel.Inspector` |
| bas | timeline / console | `Sceno.Panel.Timeline` |

La disposition de référence est construite en fluide :
`FTabManager::NewLayout("ScenoApp_Main_v1")->AddArea(NewPrimaryArea()->Split(...))`,
explorateur 22 %, inspecteur 26 %, timeline 28 % sous le viewport.

### Les cinq menus et les raccourcis

| Menu | Commandes |
|---|---|
| Fichier | Nouveau (`Ctrl+N`), Ouvrir (`Ctrl+O`), Enregistrer (`Ctrl+S`) |
| Édition | Annuler (`Ctrl+Z`), Rétablir (`Ctrl+Y`), Supprimer (`Suppr`) |
| Scène | Ajouter une fixture, Grille (`G`) |
| Affichage | Grille, Réinitialiser la disposition |
| Aide | À propos |

Barre d'outils : Nouveau, Ouvrir, Enregistrer, Annuler, Rétablir, Ajouter une
fixture, Supprimer.

### Grisage

Chaque commande porte une règle d'activation :

| Commande | Active quand |
|---|---|
| Enregistrer, Ajouter une fixture | un projet est ouvert |
| Supprimer | une sélection existe |
| Annuler / Rétablir | l'historique correspondant existe |
| Nouveau, Ouvrir, Grille, Réinitialiser, À propos | toujours |

Les règles lisent `FScenoAppContext` (`ScenoAppContext::Get/Set/Reset`). Comme le
grisage et l'action passent par la même liste de commandes, un menu ne peut pas être
actif sans que l'action le soit.

### Persistance de la disposition

La géométrie du dock (tailles des zones, ordre des onglets) est chargée et sauvée par
le mécanisme standard de l'éditeur :

```
FLayoutSaveRestore::LoadFromConfig(GEditorLayoutIni, FScenoLayoutManager::BuildLayout())
TabManager->SetOnPersistLayout(... FLayoutSaveRestore::SaveToConfig(GEditorLayoutIni, ...))
```

Le format compact `Id@zone;…` de `FScenoLayoutManager` sert au journal de démarrage et
à la réinitialisation ; il est relu avec validation (panneau manquant, dupliqué, zone
inconnue → refus et conservation de la disposition courante).

## 2. Ouvrir la fenêtre

Dans une session éditeur normale :

```
Sceno.App.Open
```

Une seconde invocation ramène la fenêtre existante au premier plan. Le module
n'ouvre **rien** au démarrage : charger le plugin ne doit pas faire surgir une fenêtre.

## 3. Vérifications mesurées (2 décembre 2026)

| Contrôle | Résultat |
|---|---|
| Build `ScenoSuiteEditor Win64 Development` | **exit 0**, `UnrealEditor-ScenoApp.dll` produite |
| Build `ScenoSuite Win64 Development` (cible **Game**, sans éditeur) | **exit 0** depuis E01 |
| Suite `Sceno` | **113 tests, 113 Success, 0 échec**, éditeur exit 0 |
| dont `Sceno.App.Style` | clés de brosses présentes, accent chaud, texte plus clair que le texte atténué |
| dont `Sceno.App.Commands` | 10 commandes valides, raccourcis `Ctrl+Z` / `Ctrl+S` / `Suppr`, grisage correct dans les deux états |
| dont `Sceno.App.Layout` | 4 panneaux, 4 zones distinctes, aller-retour de sérialisation, 4 dispositions invalides refusées, `BuildLayout` construit |
| dont `Sceno.App.Status` | message, indicateur d'occupation, aucune notification inutile |

Les 109 tests antérieurs passent toujours : E04 n'a rien cassé.

## 4. Ce qui n'est **pas** vérifié

- **La fenêtre n'a jamais été ouverte.** Une tentative `UnrealEditor-Cmd -ExecCmds="Sceno.App.Open; Quit"`
  a bloqué l'éditeur (fenêtre Slate en mode non interactif) et a été interrompue ; aucun
  journal `[ScenoApp]` n'a été produit. Le code compile et ses modèles sont testés, mais
  l'ouverture réelle, le rendu des menus et la fermeture sans fuite restent à constater
  dans une session éditeur graphique.
- **L'ouverture en moins de 3 s** (critère d'acceptation) n'est pas mesurée.
- **La restauration de la disposition après redémarrage** n'est pas constatée : elle
  repose sur `FLayoutSaveRestore`, non exercé par les tests.
- **E01 est faite (2 décembre 2026)** : décision D1 écrite dans `App.md` (option C,
  livrable A), module `ScenoApp` passé en `Runtime` sans aucune dépendance éditeur,
  cible `ScenoSuite Win64 Development` verte. Il reste, avant un `.exe` utilisable :
  le contenu (E05–E09), le packaging, et la scission de `ScenoUI` en panneaux runtime
  + commandes éditeur.
- Les quatre panneaux affichent un contenu d'attente : les vrais widgets arrivent avec
  E05/E06.

## 5. Pièges rencontrés

- `FGlobalTabmanager::NewTabManager` exige un onglet propriétaire (`SDockTab` de rôle
  `MajorTab`), pas un widget quelconque.
- `FSlateStyleSet::GetColor` lit `ColorValues`, alimenté par `Set(FName, FLinearColor)` ;
  `Set(FName, FSlateColor)` remplit `SlateColorValues`, une autre table. Poser une
  couleur en `FSlateColor` la rend invisible à `GetColor` (symptôme : « Unable to find
  Color » au premier accès).
- `FTabManager::FLayout` se construit en chaîne fluide ; il n'y a pas d'`ESideLayout`
  à passer à `Split`.
