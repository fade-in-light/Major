# Le projecteur de scène — E09

Étape **E09** du plan [`App.md`](../App.md).

L'`AActor` nu de l'atelier est remplacé par un vrai objet de scène : racine, corps, faisceau,
composant d'entité, propriétés de patch éditables. Le câblage du viewport vers la base reste
hors de l'acteur, qui est un module **Runtime**.

---

## 1. `AScenoFixtureActor`

`ScenoCore/Public/Scene/AScenoFixtureActor.h` — `UCLASS` sans dépendance à `UnrealEd`.

| Composant | Rôle |
|---|---|
| `SceneRoot` | racine de scène |
| `BodyMesh` | `UStaticMeshComponent` — **optionnel** : un type sans `ModelMeshPath` laisse le mesh vide, le projecteur reste sélectionnable et patchable |
| `Beam` | `UScenoBeamComponent` existant (faisceau paramétrique) |
| `FixtureComponent` | `UScenoFixtureComponent` (entité de scène, E12) |

Propriétés éditables : `FixtureId` (lecture seule), `TypeId`, `DmxMode`, `Universe`
(1..32), `Address` (1..512), `bLocked`, `AimTarget`.

Point structurant : **le footprint n'est pas deviné**. Un mode s'appelle `Basic`, pas `16` ;
la taille réelle vient du type GDTF (E10). `FootprintFromMode()` renvoie 0 et le dit.

## 2. La partie testable : `FScenoFixtureActorState`

Un struct pur (sans `UObject`, sans monde) porte ce qui doit être vérifié sans viewport :

- `IsValidPatch` — type renseigné, univers 1..32, adresse 1..512, avec un message précis ;
- `PatchString` — `1/17` ;
- `FormatLabel` — `("MH", 0)` → `MH-01`, `("MH", 99)` → `MH-100` (**jamais tronqué**),
  préfixe vide → `FX`, minuscules normalisées, préfixe tronqué à 4 caractères, index négatif borné.

L'acteur ne fait que porter cet état dans des `UPROPERTY` et déléguer : `GetState`,
`ApplyState` (valide, refuse sans rien changer), `ApplyStateUnchecked` (lecture de base de
confiance).

## 3. Frontière runtime, respectée

- Aucun `GEditor`, `UnrealEd`, `ToolMenus` dans l'acteur ni dans l'état.
- `SetFixtureLabel` et `PostEditChangeProperty` sont sous `#if WITH_EDITOR`.
- **L'acteur n'écrit pas en base.** `PostEditChangeProperty` valide (une valeur hors bornes
  est ramenée dans les limites et signalée dans `LogScenoScene`), puis diffuse
  `OnPatchEdited`. La couche application décide : validation métier, commande, transaction
  undo (E06). Un acteur ne doit jamais être le point d'écriture d'une base.

## 4. Ce qui a changé dans l'atelier

`SScenoWorkspace::SpawnFixtureActor` ne fabrique plus une racine et un faisceau à la main :
il instancie `AScenoFixtureActor`, renseigne `FixtureId` / `TypeId`, puis attache le
composant de photométrie (module `ScenoPhotometry`, séparé) à la racine de l'acteur. Le
label reste posé par l'appelant (`SetFixtureLabel`).

## 5. Vérifications mesurées (2 décembre 2026)

| Test | Ce qu'il prouve |
|---|---|
| `Sceno.Scene.ActorState` | patch `1/17` ; univers 0 et 33 refusés (32 accepté), adresse 0 et 513 refusées (512 acceptée), type vide refusé — chaque refus nomme le champ ; étiquettes `MH-01`, `MH-10`, `MH-100`, `FX-03`, `MH-02`, `MOVI-01`, index négatif |
| `Sceno.Scene.Actor` | **monde transitoire réel** : acteur créé, racine/corps/faisceau/composant présents, corps et faisceau attachés à la racine, position monde exacte ; `ApplyState` applique identifiant, univers 7, adresse 129, mode et verrou ; `GetState` relu cohérent ; un état invalide est refusé **sans modifier** univers ni adresse ; destruction propre (contexte puis monde) |

| Contrôle | Résultat |
|---|---|
| Build éditeur | **exit 0** |
| Build Game | voir le message de l'étape |
| Suite `Sceno` | **126 tests** (124 avant E09) |

## 6. Limites connues

- **Pas de `FScenoFixtureDetails`** (boutons « Viser », « Dupliquer », « Supprimer »,
  « Patch auto ») : ce sont des `IDetailCustomization`, donc du code éditeur, et le panneau
  Détails n'a jamais pu être ouvert sur ce poste. Les propriétés sont exposées et éditables
  dans Details par défaut ; les boutons viendront avec la suppression (`Delete`) et le
  viewport.
- **Aucun lien automatique acteur ↔ base** : `OnPatchEdited` est diffusé mais personne ne
  s'y abonne encore ; l'écriture passera par `FScenoFixtureCommands` (E06) côté application.
- **Mesh réel absent** : `BodyMesh` reste vide tant qu'E10 ne fournit pas `ModelMeshPath` et
  la résolution d'asset ; pas de fallback visuel (proxy) pour l'instant.
- **`FixtureComponent->EntityId` reste à 0** : l'identité de scène (E12) n'attribue pas
  encore d'identifiant numérique ; `FixtureId` (chaîne) est la référence de base.
- **`PostEditChangeProperty` non exercé** : il n'est couvert par aucun test, faute de
  pouvoir déclencher une édition Details sans éditeur ouvert.
