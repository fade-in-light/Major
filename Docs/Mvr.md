# Import MVR — E13

Étape **E13** du plan [`App.md`](../App.md). Suite de [`Scene.md`](Scene.md) (calques) et
[`Catalog.md`](Catalog.md) (types GDTF).

Une scène préparée dans grandMA3, Vectorworks ou Blender arrive en `.mvr` : une archive ZIP
contenant `GeneralSceneDescription.xml` et des modèles GDTF. E13 la lit, la range en calques
et la rend annulable en un geste.

---

## 1. Chemin

`FScenoMvrImporter` (`ScenoCAD/Public/MVR/ScenoMvrImporter.h`) :

| Étape | Détail |
|---|---|
| Lecture | `FMvrParser::ImportFromFile` (ZIP ou XML nu) → `FScenoMvrScene` |
| Type | `gdtfSpec` comparé à la bibliothèque : correspondance explicite, puis nom normalisé, puis identifiant normalisé |
| Type inconnu | création à la demande de `type.inconnu` (« Type inconnu (MVR) », 1 canal), spec listée |
| Calques | réutilisation par nom normalisé, sinon `FScenoSceneCommands::CreateLayer` |
| Fixtures | `FScenoFixtureCommands::Import` : une transaction, un change set agrégé |
| Undo | entrée composite : calques **et** fixtures reviennent ensemble |

Normalisation : casse, espaces, tirets et soulignés ignorés (`Sceno Test MH1.gdtf`,
`sceno-test-mh1` et `Sceno Test MH1` se rejoignent).

## 2. Unités et repère

Le parseur divise les millimètres du MVR par 1000 ; le modèle mémoire travaille en
centimètres, l'import multiplie donc par 100. Une `Location` de `1000, 2000, 3000` mm arrive à
`100, 200, 300` cm, soit `1, 2, 3` m une fois converti par `ScenoChangeApplier`.

## 3. Identifiants et ré-import

Le MVR ne porte pas d'identifiant stable lisible (le parseur en fabrique un à chaque lecture).
L'import dérive le sien de ce qui ne bouge pas — calque, `gdtfSpec`, univers, adresse et rang
dans le calque — et l'écrit `fixture.mvr.<md5>`. Un ré-import reconnaît ses fixtures
(`Skipped`) au lieu de les dupliquer ; rien n'est écrasé.

## 4. Rapport

`FScenoMvrImportResult` : `FixturesFound`, `Imported`, `Skipped`, `UnknownTypes`,
`UnknownTypeSpecs`, `CreatedLayers`, `ReusedLayers`, `DurationMs`, `Summary()`.

Journal : `LogScenoImport`, `[ScenoImport] mvr fixtures=<n> ok=<n> unknown=<n> skipped=<n> time=<ms>ms`.

## 5. Vérifications

| Contrôle | Résultat |
|---|---|
| Build éditeur / Game | exit 0 / exit 0 |
| `Sceno.Catalog.MvrImport` | réussi |
| `Small.mvr` (2 fixtures, 1 type inconnu) | 2 lues, 2 écrites, 1 inconnue, 8 ms |
| `Wide.mvr` (2 calques, 4 fixtures) | 4 lues, 4 écrites, 2 calques créés |
| Ré-import de `Small.mvr` | 0 écrite, 2 reconnues, calques réutilisés |
| Undo d'un import | une seule entrée ; 0 fixture et 0 calque après annulation, tout revient au redo |
| Suite `Sceno` | **138 tests** |

## 6. Limites

- **Fichiers de test synthétiques** : `Plugins/ScenoCAD/TestData/MVR/Small.mvr` et `Wide.mvr`
  sont écrits ici (ZIP + XML minimal). Aucun export réel de grandMA3, Vectorworks ou Blender
  n'a été importé : les 120 fixtures en moins de 5 s du plan ne sont **pas** mesurées,
  seulement 6 fixtures en 8 ms.
- **GDTF non embarqués** : l'import lit le XML de scène, pas les `.gdtf` de l'archive ; les
  types sont rapprochés par nom. Sans GDTF en bibliothèque, la fixture tombe sur `type.inconnu`.
- **Pas de `Symdef` ni de géométries** : ni truss, ni objets MVR, seules les fixtures sont lues.
- **Matrices non lues** : rotations en degrés (`Rotation`), pas de `Matrix` MVR.
- **Pas de dialogue d'aperçu** : le rapport existe, aucune UI ne le présente.
- **Conflits de patch non arbitrés** : si deux fixtures se chevauchent, l'écriture en lot refuse,
  sans proposer de re-patch.
