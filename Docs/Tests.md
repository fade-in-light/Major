# Tests automatisés — inventaire et conventions (T14)

Étape **T14** de [`App2.md`](../App2.md). La suite `Sceno` couvre l'éditeur sans fenêtre : elle
s'exécute en ligne de commande, sans RHI, et sert de garde-fou à chaque tâche livrée.

**191 tests, 0 échec** sur l'état actuel.

---

## 1. Lancer la suite

```bat
UnrealEditor-Cmd.exe ScenoSuite.uproject ^
  -ExecCmds="Automation RunTests Sceno; Quit" -unattended -nopause -nullrhi -log
```

Puis compter les résultats dans `Saved/Logs/ScenoSuite.log` :

```bash
grep -c 'Result={Success}' Saved/Logs/ScenoSuite.log
grep -c 'Result={Fail}'    Saved/Logs/ScenoSuite.log
```

Un seul `Automation RunTests` prend effet par `-ExecCmds` : pour tout couvrir, lancer la suite
entière. Un sous-ensemble s'écrit avec `+` :

```bat
-ExecCmds="Automation RunTests Sceno.Viewport.ClickSelection+Sceno.Placement; Quit"
```

## 2. Conventions

- **Aucune fenêtre** : les tests instancient le client de viewport directement ; ils n'ont ni
  `FViewport` ni `FCanvas`. Tout ce qui touche au dessin est vérifié par la preuve à l'écran
  (`-ScenoProofMenu`, voir [`Placement.md`](Placement.md)).
- **Entrées par les mêmes méthodes que Slate** : `OnMouseButtonDown`, `OnMouseMove`,
  `OnKeyDown` reçoivent exactement ce que le widget transmet (position locale, nom de touche).
- **Base jetable par test** : un répertoire sous `Saved/Automation/<Test>-<Guid>/`, supprimé en
  fin de test, même en cas d'échec.
- **Pas d'effet de bord sur les fichiers de l'utilisateur** : le test qui clique l'étoile de
  favori sauvegarde `Saved/ScenoPlacementFavorites.json` et le restaure ensuite.
- **Un test = un comportement nommé** : le message d'assertion dit ce qui est attendu
  (« fleche gauche tourne de -5 »), pas seulement « valeur égale ».

## 3. Couverture par domaine

Les noms sont les chemins d'automation réels (`Sceno.…`).

| Domaine | Tests |
|---|---|
| Interface | `App.Style`, `App.Commands`, `App.Layout`, `App.Status`, `Accessory.Model`, `Accessory.Commands`, `Accessory.Workspace`, `Settings.Persist`, `Settings.Validation` |
| Données et projet | `Data.Repo.Crud`, `Data.Schema.Versioning`, `Data.Migrate.PreservesData`, `Data.Units.*`, `Data.Transaction.Rollback`, `Data.Corrupt.Rejected`, `Data.ChangeSet.UndoImport`, `Data.ProjectFile.RoundTrip`, `Project.New`, `Project.Lock`, `Project.LockIntegration`, `Project.Recents`, `Project.RoundTrip50`, `Project.WriteFailure`, `Project.OpenInvalid` |
| Scène, calques, sélection | `Scene.Actor`, `Scene.ActorState`, `Scene.Commands`, `Scene.Groups`, `Scene.Layers`, `Scene.Octree.Query`, `Scene.EntityRegistry.Lifecycle`, `Selection.Model`, `Undo.Service`, `Units.RoundTrip`, `Units.Vectors` |
| Viewport | `Viewport.Client`, `Viewport.Camera`, `Viewport.Navigation`, `Viewport.Projection`, `Viewport.Grid`, `Viewport.Snap`, `Viewport.Scene`, `Viewport.Color`, `Viewport.Metadata`, `Viewport.Preview3D`, `Preview3D`, `Viewport.FrameStats`, `Viewport.Input`, `Perf.ViewportVolumes` |
| Matériel et vue 3D | `Gear.Mesh`, `Gear.Render` |
| Interactions d'édition (T1, T2, T14) | `Viewport.UndoRedo`, `Viewport.MoveShortcut`, `Viewport.Shortcuts`, `Viewport.ClickSelection`, `Viewport.Cabling`, `Viewport.Room`, `Viewport.RoomLimits` |
| Menu de placement (T13, T14) | `Placement.Menu`, `Placement.Layout`, `Placement.Clicks` |
| Câbles, DMX, alimentation | `Cabling.Chains`, `Cabling.Commands`, `Cabling.Labels`, `Patch.Allocator`, `Patch.AutoPatch`, `Patch.ModeFootprint`, `Power.Model`, `Power.Commands` |
| Validation et exports | `Validation.Rules`, `Validation.Loader`, `Export.Json`, `Layout.Pdf.*`, `Layout.Csv.Exports`, `Layout.Paper.Formats`, `Layout.Editor.Grid`, `Layout.Legend.Automatic`, `Layout.Labels.Sheet`, `Layout.Revision.*`, `Layout.TitleBlock.Database`, `Workspace.Export`, `Checklist.Model`, `Checklist.Persistence`, `Checklist.Pdf` |
| Snapshots et collaboration | `Snapshot.Versions`, `Snapshot.RestoreRollback`, `Collab.PresenceLocks`, `Collab.Changes`, `Binding.Undo.Redo`, `Binding.Conflict.Revision`, `Binding.Commands.Validation`, `Binding.Debounce.*`, `Binding.CrossEdit.100`, `Binding.ChangeSet.Echo`, `Binding.Import.SingleChangeSet` |
| Rigging, salles, rig | `Rigging.Solver.*`, `Rigging.Scene.Loads`, `Rigging.Overlay.Charges`, `Rigging.Report.Export`, `Rigging.Safety.Alerts`, `Room.Library`, `Room.Persistence` |
| Import / interopérabilité | `CAD.GDTF.Parse`, `CAD.GDTF.ImportFile`, `CAD.MVR.RoundTrip`, `CAD.MVR.ImportFile`, `CAD.Import.Corrupt`, `Mvr.Preview`, `Catalog.Import`, `Catalog.Dedupe`, `Catalog.Failures`, `Catalog.Listing`, `Catalog.Recursion`, `Catalog.MvrImport`, `Catalog.MvrExport`, `Catalog.MvrFrame`, `Catalog.MvrReal` |
| Plan vectoriel, photo, photométrie | `Vector.Projection.Plan`, `Vector.Section.Cut`, `Vector.HLR.HiddenEdges`, `Vector.Symbols.Insertion`, `Vector.Scale.OneToFifty`, `Vector.Perf.Plan500`, `Photo.Calc.*`, `Photo.Ies.*`, `Photo.Ldt.RealFixture`, `Photo.Map.Grid`, `Photo.Map.Performance`, `Photo.Ui.FalseColor`, `Photometry.Persistence.RoundTrip` |
| Réseau et protocoles | `Dmx.Sacn.*`, `Dmx.ArtNet.Parse`, `Dmx.Buffer.*`, `Protocol.Osc.*`, `Protocol.Citp.*`, `Protocol.Registry.*`, `Protocol.Plugin.Factory`, `Tracking.Psn.*`, `Tracking.Rttrpm.*`, `Tracking.Repers.Conversion`, `Video.Buffer.TripleBuffer`, `Video.SurfaceQuad.Inverse`, `Laser.CsvParse`, `Laser.Player.Seek`, `Safety.Interlock`, `Optics.GdtfMapping`, `Volumetrics.*` |
| Extensions et marché | `Core.DependencyGraph.*`, `Core.ServiceRegistry.Lifecycle`, `Core.Extension.HotLoadUnload`, `Market.Manifest.*`, `Market.Crypto.Ed25519`, `Market.Install.*`, `Market.Catalog.Parse`, `Render.ShaderRegistry.*`, `FixtureNaming.*` |

## 4. Ce que T14 a ajouté

Trois angles n'étaient couverts par aucun test, alors qu'ils portent les gestes les plus
fréquents de l'éditeur :

| Test ajouté | Ce qu'il vérifie |
|---|---|
| `Sceno.Viewport.ClickSelection` | un clic à moins de 20 px d'une fixture la sélectionne ; un clic à l'écart retire la sélection ; au-delà du seuil, rien n'est sélectionné |
| `Sceno.Viewport.Shortcuts` | `R` tourne de 15°, `←`/`→` de ±5°, `L` bascule les libellés, `G` duplique, `Suppr` supprime, `K` ouvre le mode câble, `Échap` l'annule et retire la sélection |
| `Sceno.Viewport.Shortcuts` (suite) | menu de placement ouvert, `M`, `7`, les lettres et `Retour arrière` vont à la recherche sans changer la caméra ; `Tab` filtre ; `Échap` ferme |
| `Sceno.Placement.Clicks` | clic sur une puce fabricant/classe, clic sur une ligne (choisit et ferme), clic sur l'étoile (favori, menu ouvert), clic dans le vide (place une fixture), liste vide (aucun choix) |
| `Sceno.Placement.Layout` | géométrie du panneau, pas des lignes, position des étoiles, bornes des zones cliquables, liste vide |

`Sceno.Placement.Layout` et `Sceno.Placement.Clicks` reposent sur
`ScenoPlacementMenu::BuildLayout` : le dessin et le test de clic lisent la même structure, donc
une ligne cliquable ne peut pas dériver de la ligne affichée sans faire échouer un test.

## 5. Ce qui n'est pas couvert

- **Rendu** : aucun test ne lit de pixels. Les captures de `-ScenoProofMenu` et `-ScenoProof`
  sont des preuves manuelles, pas des assertions ; une régression visuelle ne fait échouer
  aucun test.
- **Entrées système réelles** : les tests appellent les méthodes du client, pas la souris ou le
  clavier de l'OS ; les problèmes de focus Slate ne sont pas détectés.
- **DPI et multi-écrans** : les positions sont en pixels du viewport, à l'échelle 1.
- **Interactions hors client** : glisser-déposer, menus de l'éditeur, fenêtres secondaires.
- **Tests de performance** : `Sceno.Perf.ViewportVolumes` vérifie un ordre de grandeur (lot au
  moins 25 % plus rapide, sous 2 ms), pas une cadence ; le critère 60 fps reste non vérifié sur
  ce poste ([`Performance.md`](Performance.md)).

## 6. Vérifications de cette étape

| Contrôle | Résultat |
|---|---|
| Build éditeur | exit 0 |
| Build Game | exit 0 |
| Suite `Sceno` | **191 tests**, 0 échec |
| Nouveaux tests | `Sceno.Placement.Layout`, `Sceno.Placement.Clicks`, `Sceno.Viewport.ClickSelection`, `Sceno.Viewport.Shortcuts` : Success |
| Migration 011 | ajoutée aux `RuntimeDependencies` de `ScenoData.Build.cs` (elle manquait entre 010 et 012) |
