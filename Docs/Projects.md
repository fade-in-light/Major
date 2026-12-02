# Projets — E05

Étape **E05** du plan [`App.md`](../App.md) : nouveau / ouvrir / enregistrer / récents.

Tout vit dans `Plugins/ScenoData/Source/ScenoData/Public/Project/` et **ne dépend ni de
Slate ni de l'éditeur** : la logique est utilisable en headless et testée sans fenêtre.
Les dialogues de fichiers et le titre de fenêtre sont branchés par `ScenoApp`.

---

## 1. Les trois types

| Type | Rôle |
|---|---|
| `FScenoProjectContext` | état d'un projet ouvert : base, métadonnées, trois chemins, drapeau « modifié » |
| `FScenoProjectManager` | cycle de vie : New / Open / Save / SaveAs / Close / recents |
| `FScenoRecentProjects` | liste persistée des huit derniers projets (`Saved/Config/ScenoAppProjects.txt`, une ligne par chemin) |

### Les trois chemins d'un projet

| Chemin | Contenu | Cycle de vie |
|---|---|---|
| `ArchivePath` | le `.sceno` enregistré | vide tant que le projet n'a jamais été sauvegardé |
| `WorkingDatabasePath` | la base SQLite de la session | temporaire, sous `Saved/ScenoData/Projects/` |
| `AssetsDirectory` | les assets extraits pour la session | sous `Saved/ScenoData/Assets/<projet>/` |

**Le `.sceno` est un instantané** : la session travaille sur sa propre copie de la base
et ne réécrit l'archive que sur un enregistrement explicite. C'est la réponse au risque
noté dans `App.md` (la base vit dans `Saved/`, le `.sceno` embarque une copie) : personne
n'écrit dans l'archive en cours de session.

## 2. Comportements garantis

| Situation | Comportement |
|---|---|
| `NewProject` | ouvre une base neuve, crée le projet et un calque **« Scene »**, marque le projet modifié |
| `NewProject` sur une base existante | refus explicite (`la base existe deja`) — pas d'écrasement silencieux |
| `SaveProject` sans archive | refus explicite, message qui renvoie vers `Enregistrer sous` |
| `SaveProjectAs` dans un dossier absent | refus explicite, **aucun fichier écrit**, projet toujours marqué modifié |
| `OpenProject` sur un fichier qui n'est pas une archive | refus explicite, aucun projet ouvert |
| `OpenProject` réussie | archive ajoutée aux récents, projet non modifié |
| `OpenRecent` sur un chemin disparu | erreur explicite **et** entrée retirée de la liste |
| Recents | 8 entrées max, plus récent en tête, dédoublonnage insensible à la casse |
| Titre de fenêtre | `ScenoSuite — <projet> *` quand modifié, `ScenoSuite` sans projet |
| `OpenProject` sur une archive déjà tenue | refus explicite (`archive verrouillee par une autre session`), rien n'est ouvert |
| `SaveProjectAs` sur l'archive d'une autre session | refus explicite, l'archive d'autrui n'est pas écrasée |
| Verrou orphelin (pid disparu ou plus vieux que 12 h) | repris automatiquement |
| `CloseProject` | relâche le verrou de l'archive |

Le titre est calculé par `FScenoProjectContext::GetWindowTitle()`, pas par la fenêtre :
il est donc testable sans Slate (et il l'est).

## 3. Utilisation

### Depuis la fenêtre

`Fichier > Nouveau`, `Fichier > Ouvrir…`, `Fichier > Enregistrer`, la liste des récents
et `Fermer le projet`. En éditeur, Ouvrir et Enregistrer sous passent par
`IDesktopPlatform` ; le titre de la fenêtre suit l'état du projet.

### Depuis la console

Les dialogues de fichiers viennent d'un module de développement (`DesktopPlatform`),
absent d'un build de jeu. Les commandes suivantes couvrent donc tous les cas :

```
Sceno.Project.New [nom]
Sceno.Project.Open <chemin absolu .sceno>
Sceno.Project.Save
Sceno.Project.SaveAs <chemin absolu .sceno>
Sceno.Project.Recents
Sceno.App.Open            (ouvre la fenêtre, partage le même gestionnaire)
```

La fenêtre et les commandes **partagent un seul** `FScenoProjectManager` : ouvrir en
console met à jour le titre de la fenêtre ouverte.

## 4. Vérifications mesurées (2 décembre 2026)

| Test | Ce qu'il prouve |
|---|---|
| `Sceno.Project.New` | base + projet + calque « Scene », état modifié, refus de doubler une base, refus d'enregistrer sans archive, titre neutre après fermeture |
| `Sceno.Project.RoundTrip50` | **50 fixtures**, `SaveAs` → `Close` → `Open`, **même empreinte CRC des 50 lignes** (identité, calque, type, mode, univers, adresse, position), nom conservé, récents alimentés |
| `Sceno.Project.WriteFailure` | dossier cible absent : échec signalé, rien écrit sur le disque, projet toujours modifié, aucune archive retenue |
| `Sceno.Project.Recents` | plafond 8, plus récent en tête, dédoublonnage insensible à la casse, persistance relue par une seconde instance, purge des chemins disparus |
| `Sceno.Project.OpenInvalid` | fichier non archive refusé, index de récent hors liste refusé |

Build éditeur : **exit 0**. Build cible **Game** (sans éditeur) : **exit 0**. Suite `Sceno` :
**118 tests, 118 Success** (113 avant E05 + 5).

## 5. Limites connues

- **Les assets ne sont pas encore embarqués** : `Save` passe une liste vide à
  `FScenoProjectFile::Save`. Les fichiers GDTF/textures seront référencés par le modèle
  à l'import (E28) ; la place est prévue dans l'archive (`assets/`).
- **Les dialogues natifs n'existent qu'en éditeur** ; hors éditeur, passer par les
  commandes console (voir §3).
- **Le verrou est consultatif** (`<archive>.lock` : pid, session, horodatage). Il empêche deux
  instances de ScenoSuite d'écrire la même archive, pas un outil tiers qui ignorerait le
  fichier. Un pid d'un autre processus n'étant pas vérifiable sans API système, un verrou
  d'autrui n'est repris qu'après 12 h — c'est le compromis retenu, documenté et testé.
- **La fenêtre n'a toujours pas été ouverte** : les actions `Fichier` sont compilées et
  leur logique est testée au niveau du gestionnaire, mais leur rendu n'est pas constaté.
- Pas de « Enregistrer tout » ni de confirmation à la fermeture sur projet modifié :
  cela appartient à la fermeture de fenêtre, pas encore branchée.
