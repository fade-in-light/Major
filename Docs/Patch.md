# Table de patch DMX — E11

Étape **E11** du plan [`App.md`](../App.md).

Le patch, c'est le cœur métier : quelle fixture occupe quels canaux, et où sont les
chevauchements. Cette étape livre l'algorithme et la commande qui le rend annulable. La vue
table, elle, reste à faire (voir limites).

---

## 1. `FScenoPatchAllocator`

`ScenoData/Public/Patch/ScenoPatchAllocator.h` — sans base, sans Slate, donc testable seul.

| Règle | Comportement |
|---|---|
| footprint | 0 ou négatif → **1 canal** (un type inconnu occupe quand même une place) |
| bornes | une fixture tient entièrement dans un univers : `adresse + footprint - 1 ≤ 512` |
| recherche | premier trou libre, univers croissants puis adresses croissantes, sans optimisation |
| ordre | les demandes sont traitées dans l'ordre reçu et s'occupent au passage : deux demandes ne peuvent pas obtenir la même place |
| étendue | 1..8 par défaut (limite demandée), paramétrable jusqu'à 32 |

`Conflicts(fixtures)` renvoie les identifiants qui se chevauchent, **triés et sans doublon**,
y compris pour un chevauchement partiel (footprint 16 en 1 et 16 en 8 se recouvrent sans
partager la même adresse). `Overlaps` expose la même règle pour une paire.

## 2. `FScenoFixtureCommands::AutoPatch`

```
AutoPatch(ProjectId, FirstUniverse, LastUniverse, Origin, OutError)
```

1. charge les fixtures du projet et **trie** (univers, adresse, identifiant) : sans ce tri,
   l'ordre rendu par la base déciderait des adresses et deux exécutions donneraient des
   résultats différents ;
2. refuse un patch **déjà en conflit** — renuméroter masquerait le doublon au lieu de le
   montrer ;
3. attribue une place à chacune (footprint du type, mode par défaut) ;
4. écrit les changements et produit **un seul change set**, donc **une seule transaction
   annulable** : un Ctrl+Z rend toutes les adresses précédentes d'un coup ;
5. si rien ne bouge, renvoie `Applied` sans rien empiler ni publier.

## 3. Vérifications mesurées (2 décembre 2026)

| Test | Ce qu'il prouve |
|---|---|
| `Sceno.Patch.Allocator` | étendue 1..8 par défaut ; 16+16 → 1/1 puis 1/17 ; trou de 4 réutilisé en 1/5 ; footprint 0 = 1 canal ; 499 canaux occupés → plus de place en univers 1 mais l'univers 2 prend le relais ; étendue pleine → échec explicite ; `AutoPatch` conserve l'ordre ; conflits partiels détectés et triés ; adresses disjointes non signalées |
| `Sceno.Patch.AutoPatch` | 3 fixtures en 1/1, 1/100, 1/200 → renumérotées **1, 17, 33** sur l'univers 1 ; **une seule** transaction empilée ; `Undo` rend 1, 100, 200 |

| Contrôle | Résultat |
|---|---|
| Build éditeur | **exit 0** |
| Build Game | voir le message de l'étape |
| Suite `Sceno` | **133 tests** (130 avant E11) |

## 4. Correction de l'import GDTF (E10)

`ImportDirectory` passait `bRecursive` à la place de `bClearFileNames` dans
`FindFilesRecursive`, dont la signature est
`(FileNames, StartDirectory, Filename, Files, Directories, bClearFileNames)`. Le paramètre
« récursif » ne faisait donc rien et l'appel accumulait les noms au lieu de les remplacer.
Corrigé : `FindFilesRecursive(..., true, false, true)` pour le récursif, `FindFiles(...)`
pour l'à-plat. `Sceno.Catalog.Recursion` le vérifie avec un fichier à la racine et un autre
dans `subset/nested/` : à plat → 1 fichier vu, récursif → 2.

## 5. Limites connues

- **Pas de `SScenoPatchTable`** : la vue Slate virtualisée, l'édition inline, le tri/filtre et
  la coloration des conflits ne sont pas livrés. La fenêtre principale n'a jamais pu être
  affichée sur ce poste ; le modèle et les commandes, eux, sont testés.
- **Pas de bouton « patch auto »** : la commande existe, son déclencheur Slate non.
- **Écriture ligne par ligne** : si une écriture échoue au milieu d'un auto-patch, les
  précédentes sont déjà en base et le code renvoie `Error` avec le nom de la fixture. Une
  transaction SQL englobante viendra avec les opérations de masse.
- **Footprint unique par type** : le mode choisi dans l'inspecteur ne change pas le footprint
  utilisé (la ligne de base n'en stocke qu'un).
- **Conflits limités au projet** : le calcul se fait sur les fixtures du projet, pas sur une
  session multi-projets.
- L'export CSV (`ScenoLayoutExport::WriteCsvPatch`) existait déjà et reste couvert par son
  propre test ; cette étape ne le modifie pas.
