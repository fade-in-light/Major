# Undo / redo global — E06

Étape **E06** du plan [`App.md`](../App.md).

Le mécanisme existait (`FScenoUndoStack`, testé isolément depuis la phase binding) mais
**aucune vue ne l'appelait**. E06 ajoute le câblage : un service unique par session,
branché sur la base du projet ouvert, consommé par les menus et les commandes console.

---

## 1. Le service

`FScenoUndoService` (`ScenoData/Public/Project/ScenoUndoService.h`) tient trois objets
pour une seule base :

| Membre | Rôle |
|---|---|
| `FScenoChangeBus` | diffusion des changes sets vers les vues |
| `FScenoUndoStack` | une transaction utilisateur = une entrée annulable |
| `FScenoFixtureCommands` | l'unique porte d'écriture des fixtures |

Cycle de vie :

| Événement | Effet |
|---|---|
| `Attach(Database)` | crée pile + commandes pour cette base, **historique remis à zéro** |
| `Detach()` | détruit les deux : aucun historique ne survit à un changement de projet |
| `GetFixtureCommands()->Move/SetAddress/Import` | valide, écrit, publie le change set **et** empile la transaction |
| `Undo()` / `Redo()` | applique les valeurs opposées en base et republie avec `Origin = UndoRedo` |

Conséquence importante : annuler ne rejoue pas une commande, il réapplique les anciennes
valeurs. Toutes les vues reçoivent le change set inverse et se mettent à jour, quelle que
soit celle qui a déclenché l'annulation (règle anti-boucle du bus par `TransactionId`).

## 2. Branchement

- **Menus** `Édition > Annuler / Rétablir` : appellent le service, puis mettent à jour le
  titre et le grisage. `Annuler` est actif seulement si la pile le permet, `Rétablir`
  seulement s'il y a quelque chose à rétablir — c'est `RefreshAppContext()` qui pose
  `bCanUndo` / `bCanRedo`.
- **Module** : le service est créé au démarrage, branché à chaque ouverture/création de
  projet, détaché à la fermeture.
- **Console** :
  ```
  Sceno.Edit.Undo
  Sceno.Edit.Redo
  Sceno.Edit.History
  ```

## 3. Vérifications mesurées (2 décembre 2026)

| Test | Ce qu'il prouve |
|---|---|
| `Sceno.Undo.Service` | service détaché : `CanUndo` faux, `Undo` refuse avec message ; `Attach` : historique vide ; `Move` : 1 transaction, `undo=1 redo=0`, position changée en base ; `Undo` : position initiale **relue depuis la base** ; `Redo` : position déplacée retrouvée ; une nouvelle action vide la pile de redo ; `Detach` : historique perdu, commandes retirées ; réattachement : `NumUndo = 0` |
| `Sceno.Binding.Undo` (existant) | 10 transactions, 10 undo, 10 redo, état initial et final exacts |

Build éditeur : **exit 0**. Build Game : voir le message de l'étape. Suite : **121 tests**
(120 avant E06).

## 4. Limites connues

- **Seules les commandes de fixtures passent par la pile** : `Move`, `SetAddress`,
  `Import`. Les calques, câbles, inventaire et types n'ont pas encore de commandes
  annulables — l'infrastructure les accepte (`FScenoUndoStack::Record` prend n'importe
  quel change set), il manque leurs commandes métier.
- **Pas de fusion de transactions** : deux `Move` successifs sur la même fixture sont deux
  entrées, donc deux annulations. Un regroupement par glissement (une transaction par
  geste) appartient au viewport (E07/E09).
- **La fenêtre n'a jamais été affichée** : le grisage des menus est testé au niveau du
  contexte de commandes (`Sceno.App.Commands`), pas constaté à l'écran.
- L'historique vit en mémoire de session : il n'est pas enregistré dans le `.sceno` (un
  projet rouvert repart avec un historique vide, ce qui est le comportement voulu).

## Entrées composites

Une entrée peut contenir plusieurs change sets : un import MVR crée un change set par calque
plus celui des fixtures, et doit s'annuler d'un seul Ctrl+Z. `BeginComposite()` /
`EndComposite()` accumulent les enregistrements dans l'entrée courante ; `Undo` applique les
change sets en ordre inverse. `NumSetsInLastUndo()` expose la taille de l'entrée.
