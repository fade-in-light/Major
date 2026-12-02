# Accessoires — E15

Étape **E15** du plan [`App.md`](../App.md). Suite de [`Catalog.md`](Catalog.md) (types GDTF) et
de [`Scene.md`](Scene.md) (calques et groupes).

Un gobo, une gélatine ou un diffuseur changent le faisceau autant que la fixture : sans eux, le
calcul de lux et le rendu mentent. E15 livre le modèle, la bibliothèque, le chargement par
fixture, la photométrie chiffrée et les commandes annulables.

---

## 1. Deux niveaux, pas un

| Table (migration 008) | Rôle |
|---|---|
| `accessory` | fiche de bibliothèque du projet : nature, nom, référence, valeurs de rendu |
| `fixture_accessory` | ce qu'une fixture porte, par emplacement 1..4 (`fixture_id`, `slot`) |

Une fiche n'est pas une instance : deux projecteurs peuvent porter la même gélatine L202.
D'où la règle de suppression — une fiche encore portée est refusée (`CountFixtureUses`), sinon
des emplacements pointeraient dans le vide.

`FScenoAccessory` (`Repo/ScenoDataTypes.h`) : `Kind` (`Gobo`, `Gel`, `Diffuser`, `Iris`),
`Name`, `Reference`, **`Transmission`** (0..1), **`MiredShift`**, **`AngleDegrees`**, `Image`.

Les valeurs viennent de la ligne, jamais du nom : renommer « L202 » ne change pas la couleur.

## 2. Photométrie

`ScenoAccessories::Evaluate` (`Scene/ScenoAccessoryModel.h`) cumule les accessoires d'une
fixture et rend un `FScenoAccessoryEffect` : transmission, virage en mired, kelvins, angle de
faisceau, nombre de gobos, présence d'iris.

Trois règles, chacune vérifiée par un test :

| Règle | Pourquoi |
|---|---|
| Transmission **multipliée** | deux filtres se traversent l'un après l'autre |
| Température combinée en **mired** (`1e6/K`), pas en kelvins | une CTB et une CTO s'additionnent en mired ; additionner des kelvins donne un faux résultat |
| Un diffuseur **remplace** l'angle (le plus large gagne) | deux frosts empilés n'élargissent pas deux fois |

Exemples chiffrés (`Sceno.Accessory.Model`) :

| Accessoire | Effet mesuré |
|---|---|
| Gélatine 1/2 CTB (`Transmission 0.5`, `MiredShift -68`) | 6500 K → **11648,7 K**, 1000 lx → **500 lx** |
| Diffuseur 45° (`Transmission 0.9`) | faisceau 25° → **45°**, 1000 lx → 900 lx |
| Gobo breakup (`Transmission 0.7`) | 1000 lx → 700 lx, couleur inchangée, `GoboCount = 1` |
| Les trois empilés | transmission **0,315** → **315 lx**, angle 45° |
| Deux gélatines −34 mired | même résultat qu'une seule à −68 (additivité en mired) |

`Lux(BaseLux) = BaseLux × Transmission` : la distance et l'optique restent du ressort du
module photométrie ; l'accessoire n'ajoute qu'un facteur de perte.

## 3. Commandes

`FScenoAccessoryCommands` (`Scene/ScenoAccessoryCommands.h`) : même contrat que le reste —
valider, écrire, **un** change set, **une** entrée d'undo.

| Commande | Refus |
|---|---|
| `CreateAccessory` | projet manquant, nom vide, transmission hors 0..1, angle hors 0..180 |
| `RenameAccessory` | nom vide |
| `SetTransmission` / `SetMiredShift` / `SetAngle` | valeur hors bornes (jamais bornée en silence) |
| `DeleteAccessory` | fiche encore portée par au moins une fixture |
| `AssignToFixture` | emplacement hors 1..4, fixture ou fiche absente, **emplacement déjà occupé** |
| `ClearFixtureSlot` | emplacement hors 1..4 |

Un emplacement occupé ne se remplace pas : il faut le vider d'abord. Sans cette règle,
annuler une pose rendrait l'emplacement vide au lieu de rendre l'accessoire précédent.

Deux natures de change set : `Accessory` (table à identifiant) et `FixtureAccessory` (clé
`fixture|slot`, traitée à part dans `ScenoChangeApplier`, comme les appartenances de groupe).
Le redo d'un retrait repose le bon accessoire parce que `ClearFixtureSlot` conserve son
identifiant dans les valeurs du change set.

## 4. Vérifications

| Contrôle | Résultat |
|---|---|
| Build éditeur / Game | exit 0 / exit 0 |
| `Sceno.Accessory.Model` | réussi (valeurs du §2) |
| `Sceno.Accessory.Commands` | réussi : création, refus, emplacements, undo/redo, persistance |
| Suite `Sceno` | **143 tests** |

## 5. Limites

- **Aucun rendu** : ni texture de gobo dans le faisceau, ni verre coloré, ni MID dédié. Le
  gobo porte un nom d'image (`gobo.breakup`) que rien ne charge encore ; le rendu consommera
  ces valeurs quand le viewport existera (E17 et suivantes).
- ~~Pas de panneau « Accessoires »~~ : livré le 2 décembre 2026 (§6).
- **Iris sans perte de flux** : un iris fermé réduit le diamètre et devrait réduire le lux ;
  seule sa présence est modélisée (aucune courbe d'ouverture).
- **Pas de gélatines préréglées** : une L202 se crée à la main avec `MiredShift = -68`. Un
  catalogue de filtres (Lee, Rosco) reste à écrire, avec les vraies valeurs de mired.
- **Une fixture n'a pas de slot dans son GDTF** : les emplacements 1..4 sont une convention de
  l'app, pas une lecture du mode de la fixture.
- **Rien dans le MVR** : les accessoires ne sont ni lus ni exportés ; un `.mvr` réimporté les
  perd (le format les porte en `CustomCommands`/accessoires de fixture, non implémenté).

## 6. Panneau Accessoires (livré le 2 décembre 2026)

Fenêtre `ScenoSuite - Accessoires et import MVR (E15/E13)`, ouverte par la commande
`ScenoViewport.Panels` ou l'option `-ScenoPanelWindow` (plugin `ScenoViewport`, module runtime).

| Élément | Comportement |
|---|---|
| Bibliothèque | une ligne par fiche : nom, nature, référence, transmission, température à 6500 K, angle |
| Création | trois boutons : gobo breakup (R311, 70 %), gélatine 1/2 CTB (L201, 50 %, −68 mired), diffuseur 40° (D40, 85 %) |
| Détail | valeurs de la fiche, nombre de fixtures qui la portent, fixture et emplacement sélectionnés |
| Fixture | trois boutons (les fixtures du projet), avec leur patch et leurs emplacements occupés |
| Emplacement | 1 à 4, puis « Poser » (refusé si occupé) ou « Vider l'emplacement » |
| Suppression | refusée si la fiche est portée ; le message est affiché tel quel |
| Ligne d'état | dernier refus ou confirmation du modèle de commandes |

Toute la logique est dans `FScenoAccessoryWorkspace` (`ScenoData`), pas dans le widget : ouvrir la
base, semer une démonstration, créer, poser, vider, supprimer, recalculer l'instantané. C'est ce
qui rend le panneau testable sans fenêtre et déplaçable dans l'éditeur sans réécriture.

Preuve à l'écran : `Saved/Screenshots/auto-panels.png` (1180 × 762), obtenue par la preuve
automatisée `-ScenoProof` qui capture le widget lui-même — la bibliothèque montre
**3 fiches · 3 emplacements occupés · 3 fixtures · 2 en portent un**, la gélatine affichant
`50 % · 11649 K` et le diffuseur `85 % · 6500 K · 40°`.

`Sceno.Accessory.Workspace` couvre : semis, descriptions, 11 648,7 K pour −68 mired, pose sur un
emplacement libre, refus sur un emplacement pris, vidage, refus de suppression d'une fiche
portée, suppression d'une fiche libre, refus d'une transmission à 1,4.

### Limites du panneau

- **Base de démonstration** : `Saved/ScenoSuite/Panels/accessoires.db`, créée au premier
  lancement avec un projet « Démo accessoires ». Le panneau ne se branche pas encore sur le
  projet ouvert dans l'application.
- **Pas d'édition de valeurs** : on crée des fiches préréglées, on ne saisit pas encore
  transmission, mired ou angle à la main.
- **Pas de boutons undo/redo** : les commandes empilent bien leurs entrées, mais le panneau
  n'expose pas `Ctrl+Z`.
- **Pas d'aperçu de gobo** : les fiches sont du texte, aucune vignette.
