# Calques, groupes et hiérarchie — E12

Étape **E12** du plan [`App.md`](../App.md).

Organiser une scène réelle demande deux choses différentes, et les confondre est l'erreur
classique du domaine :

| | Calque | Groupe |
|---|---|---|
| Appartenance | **unique** (une fixture est rangée quelque part) | **multiple** (une fixture peut être dans plusieurs groupes) |
| Rôle | organisation logique : sol, pont 2, latéraux, public | sélection nommée : « Groupe A – latéral jardin » |
| Effet | visibilité, verrou, ordre d'arbre | sélection en un clic |
| Stockage | `layer` (+ `fixture.layer_id`) | `fixture_group` + `fixture_group_member` |

Et une troisième chose, qui n'est **ni** l'un **ni** l'autre : la **hiérarchie spatiale**
(`UScenoSceneSubsystem`, `AttachEntity` / `GetWorldTransform`). Une fixture accrochée à un
truss suit le truss ; un calque ne déplace jamais rien.

---

## 1. Schéma (migrations 006 et 007)

```sql
ALTER TABLE layer ADD COLUMN color TEXT DEFAULT '#808080';
ALTER TABLE layer ADD COLUMN locked INTEGER NOT NULL DEFAULT 0;
```

```sql
CREATE TABLE fixture_group (id, project_id, name, sort_order, revision);
CREATE TABLE fixture_group_member (group_id, fixture_id, PRIMARY KEY (group_id, fixture_id));
CREATE INDEX idx_group_project ON fixture_group(project_id);
CREATE INDEX idx_group_member_fixture ON fixture_group_member(fixture_id);
```

La clé primaire composite rend l'adhésion **idempotente** : rejoindre deux fois un groupe ne
crée pas de doublon.

## 2. `FScenoSceneModel`

| Opération | Règle |
|---|---|
| `CreateLayer` | couleur invalide → `#808080` (jamais d'échec pour une couleur) |
| `RenameLayer`, `SetLayerColor`, `AssignFixtures`, `DeleteLayer` | **refusés sur un calque verrouillé**, avec message |
| `SetLayerVisible`, `SetLayerLocked`, `SetLayerOrder` | toujours permis — verrouiller protège le contenu, pas la vue |
| `DeleteLayer` | refusé tant que le calque contient des fixtures : elles deviendraient invisibles sans appartenance |
| `VisibleFixtures` | fixtures dont le calque est visible ; une fixture **sans calque** ou dont le calque a disparu reste visible (cacher le problème serait pire) |
| `IsValidColor` | `#RRGGBB` strict |

`FScenoGroupRepo` : CRUD, `AddMember` idempotent, `ListMembers` trié, `CountMembers`,
`RemoveMembershipsForFixture` (suppression d'une fixture), et `Delete` qui **efface les
appartenances** — sinon un futur groupe réutilisant l'identifiant hériterait de fantômes.

## 3. Vérifications mesurées (2 décembre 2026)

| Test | Ce qu'il prouve |
|---|---|
| `Sceno.Scene.Layers` | 3 calques créés dans le désordre → tri par `sort_order` ; couleur conservée ; couleur `bleu` refusée avec message `#RRGGBB` ; masquer un calque retire ses fixtures de `VisibleFixtures` **sans** changer leur `layer_id` ; visibilité relue par une instance neuve ; calque verrouillé → affectation, renommage et suppression refusés, masquage encore permis ; suppression d'un calque non vide refusée, acceptée après déplacement des fixtures |
| `Sceno.Scene.Groups` | nom vide refusé ; adhésion idempotente (2 membres, pas 3) ; une même fixture dans deux groupes ; liste triée ; retrait ; tri des groupes ; `RemoveMembershipsForFixture` retire de tous les groupes ; suppression du groupe efface ses appartenances |
| `Sceno.Patch.ModeFootprint` | `Basic` → 16, `Extended` → 24, casse ignorée, mode absent → `INDEX_NONE` ; repli sur le footprint du type, type inconnu → 0 ; bout en bout : trois fixtures `Basic`/`Extended`/`Ghost` → adresses **1, 17, 41** (16, 24 puis 16 canaux) |

| Contrôle | Résultat |
|---|---|
| Build éditeur | **exit 0** |
| Build Game | voir le message de l'étape |
| Suite `Sceno` | **136 tests** (133 avant E12) |

## 4. Correction : footprint du mode réel

`AutoPatch` utilisait le footprint du type (mode par défaut) pour toutes les fixtures. Une
fixture en mode `Extended` (24 canaux) occupait donc 16 canaux dans le calcul et pouvait
**écraser** la fixture suivante.

`ScenoTypeModes::ResolveFootprint` lit `ModesJson` (scan texte, sans dépendance JSON dans
ScenoData) : footprint du mode que porte la fixture, repli sur le footprint du type si le
mode est inconnu, puis 0 (→ 1 canal) si le type est inconnu.

## 5. Limites connues

- **Pas de `SScenoSceneExplorer`** : ni arbre, ni glisser-déposer, ni actions de visibilité
  dans une UI — la fenêtre principale n'a jamais pu être affichée ici. Le modèle et les
  repositories sont testés ; l'arbre viendra avec le viewport.
- **Pas de couleur par défaut dérivée** : `#808080` est un gris neutre ; aucune palette.
- **Verrou non hérité** : verrouiller un calque ne verrouille pas ses fixtures au niveau
  commande (`Move`/`SetAddress` ignorent le calque). La règle est appliquée dans
  `FScenoSceneModel` uniquement.
- **Hiérarchie spatiale non reliée aux calques** : `UScenoSceneSubsystem` fait parent/enfant
  depuis l'origine ; E12 ne branche pas encore « déplacer un truss déplace ses fixtures »
  faute de truss et d'acteurs enfants.
- **Groupes sans contenu de sélection** : un groupe stocke des identifiants ; il ne porte ni
  ordre d'affichage spécifique ni filtre.
- **Migrations 006/007 sur une base ancienne** : couvertes indirectement — `Sceno.Data.Migrate.PreservesData`
  (v1 → version logiciel) et `Sceno.Data.Units.MigrateCentimeters` (v4 → version logiciel)
  écrivent leur calque en SQL d'époque puis migrent. Un vrai fichier de production antérieur
  n'a pas été testé.
