# Sélection partagée et focus — E07

Étape **E07** du plan [`App.md`](../App.md).

Une seule sélection pour toute la session : le viewport, la liste de fixtures, le plan et
l'inspecteur liront le même objet et recevront le même delta. C'est ce qui rend
« Sélectionner dans le viewport → l'inspecteur suit » possible sans que les vues se parlent.

---

## 1. Le modèle

`FScenoSelection` (`ScenoData/Public/Binding/ScenoSelection.h`) — sans Slate, sans base,
donc testable sans monde ni fenêtre.

| Opération | Effet |
|---|---|
| `Select(id)` | remplace la sélection par cette seule entité |
| `Add(id)` | ajoute en fin de liste (le focus suit) |
| `Remove(id)` | retire ; **le focus retombe sur la dernière restante** |
| `Toggle(id)` | retire si présente, ajoute sinon |
| `Set({ids})` | remplace, en filtrant doublons et chaînes vides, ordre conservé |
| `Clear()` | vide la sélection et le focus |

Requêtes : `IsSelected`, `Num`, `IsEmpty`, `GetSelected` (ordonné), `GetFocused`,
`HasFocus`, `GetChangeCount`, `Describe()`.

### Le focus

C'est **la dernière entité sélectionnée**, pas un index indépendant. Conséquence : il ne
peut pas pointer sur une entité absente de la sélection, et retirer le focus le reporte
naturellement. C'est ce que montrera l'inspecteur (une seule entité à la fois).

### Pas de bruit

Le modèle ne notifie que sur un **changement réel** : re-sélectionner l'unique entité
courante, ajouter un doublon, `Set` avec la même liste ou `Clear` sur une sélection vide ne
déclenchent rien. Sans cette règle, un clic dans une vue déjà focalisée provoquerait une
rafale de rafraîchissements et des boucles de synchronisation entre vues.

## 2. Branchement

- Le module possède la sélection et la passe à la fenêtre (`SLATE_ARGUMENT SelectionModel`).
- La fenêtre s'abonne à `OnChanged`, met à jour son contexte de commandes et affiche le
  résumé dans la barre de statut.
- **`Supprimer` est maintenant grisé selon `bHasSelection`** — `DeleteSelection` reste une
  action sans commande métier (voir limites).
- **Cycle de vie** : la sélection ne survit pas à la fermeture d'un projet ni à un
  changement de projet — les identifiants d'une base n'ont aucun sens dans une autre.
- **Console** :
  ```
  Sceno.Selection.Set <id>
  Sceno.Selection.Add <id>
  Sceno.Selection.Toggle <id>
  Sceno.Selection.Clear
  Sceno.Selection.Show
  ```

## 3. Vérifications mesurées (2 décembre 2026)

`Sceno.Selection.Model` couvre, dans l'ordre : sélection vide au départ, focus vide ;
`Select` → 1 entité, focus dessus, **une** notification ; re-`Select` identique →
**aucune** notification ; `Add` → focus déplacé, 2 notifications ; doublon ignoré ;
`Select` d'une autre entité → remplacement complet ; `Toggle` → retrait, focus reporté ;
`Remove` du focus → focus reporté sur la restante ; `Set` → doublons et vides filtrés,
ordre conservé ; `Set` identique → pas de notification ; `Clear` → vide, pas de focus ;
second `Clear` → pas de notification.

| Contrôle | Résultat |
|---|---|
| Build éditeur | **exit 0** |
| Build Game | voir le message de l'étape |
| Suite `Sceno` | **122 tests** (121 avant E07) |

## 4. Limites connues

- **Aucune vue ne clique encore** : il n'existe ni viewport ni liste de fixtures, donc la
  sélection n'est pilotée que par la console. Le modèle est prêt à recevoir les hits de
  picking (E09) sans modification.
- **`Supprimer` ne supprime rien** : la commande métier de suppression de fixture n'existe
  pas encore (seules `Move`, `SetAddress`, `Import` existent). L'action affiche l'état de la
  sélection et le grisage est correct — la destruction appartient à l'étape qui ajoutera
  `FScenoFixtureCommands::Delete`.
- **La fenêtre n'a jamais été affichée** : l'abonnement, le grisage et la barre de statut
  sont compilés et couverts par le modèle, pas constatés à l'écran.
- Un seul type d'entité (`EScenoEntityKind::Fixture`) : la sélection ne mélange pas les
  types, ce qui suffit tant que câbles et calques n'ont pas d'objets sélectionnables.
