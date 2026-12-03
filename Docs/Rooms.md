# Modèles de salle et lieux — T9

Étape **T9** de [`App2.md`](../App2.md). Une salle décrit l’enveloppe d’un lieu, ses obstacles
et ses zones techniques. Elle ne modélise pas l’architecture complète : c’est un plan de
travail pour placer et vérifier une implantation.

---

## 1. Format de salle

`FScenoRoom` est une salle rectangulaire centrée sur l’origine du monde, en centimètres :

| Champ | Contenu |
|---|---|
| `Id`, `Name` | identifiant stable et libellé |
| `WidthCm`, `DepthCm`, `HeightCm` | largeur X, profondeur Y, hauteur Z |
| `Obstacles` | murs, poteaux, scènes, praticables, zones techniques |

Chaque `FScenoRoomObstacle` porte un identifiant, un nom, un type, un centre 3D, une taille
3D, une rotation autour de Z et `bBlocksPlacement`. Un obstacle posé au sol a
`Center.Z = SizeCm.Z / 2`.

Types disponibles : `wall`, `column`, `stage`, `riser`, `technical_zone`, `other`.
Une zone technique est dessinée au sol et n’est pas bloquante.

Les limites sont `[-Width/2, Width/2] × [-Depth/2, Depth/2] × [0, Height]`.
`ContainsXY` et `ClampXY` travaillent dans l’emprise horizontale ; une marge positive permet de
retenir une bande de sécurité. La validation vérifie les dimensions, les tailles, les
identifiants dupliqués et les obstacles qui dépassent l’enveloppe.

Le format JSON est versionné (`format: "sceno.room"`, `version: 1`). Il est lisible par
`ScenoRoomJson::ToJson` / `FromJson` et sert de charge utile dans `sceno_state`.

## 2. Bibliothèque initiale

| Modèle | Dimensions (cm) | Contenu |
|---|---|---|
| Black box 12 x 8 x 6 | 1200 × 800 × 600 | scène, deux poteaux, zone technique |
| Club 15 x 10 x 6,5 | 1500 × 1000 × 650 | scène, bar, deux poteaux, zone technique |
| Théâtre 18 x 12 x 8 | 1800 × 1200 × 800 | scène, deux manteaux, régie |
| Arena 30 x 20 x 10 | 3000 × 2000 × 1000 | scène, deux tours de délai, zone technique |

Ces dimensions et ces obstacles sont des **modèles de démonstration**. Ils ne remplacent pas
un relevé de salle, un plan de sécurité ou une fiche de structure.

## 3. Sélection et affichage

L’onglet **Salle** de l’espace de travail propose :

- la liste des quatre modèles ;
- trois champs **Largeur / Profondeur / Hauteur** pour une salle personnalisée ;
- **Appliquer dimensions** ;
- **Afficher dans le viewport** ;
- **Effacer la salle** ;
- un récapitulatif des dimensions, du nombre d’obstacles, des zones techniques et des
  avertissements de limites.

La sélection est enregistrée sous `room:active` dans `sceno_state`, pour le projet courant.
À l’ouverture du viewport, la salle active est relue depuis la base. Si aucune salle n’est
enregistrée, le panneau propose la black box par défaut, sans l’écrire tant que l’utilisateur
n’a pas appliqué ou choisi un modèle.

Le viewport dessine :

- la boîte de la salle en bleu ;
- les murs en gris, les poteaux en rouge, les scènes en orange ;
- les praticables en jaune ;
- les zones techniques en cyan, à plat sur le sol.

Lorsqu’une salle est active, le placement, le déplacement et la duplication d’une fixture sont
refusés si la position sort de l’emprise horizontale. Le message d’action indique le refus.
La hauteur n’est pas utilisée pour bloquer un placement de gril ou de palan.

## 4. Vérifications

| Contrôle | Résultat |
|---|---|
| Build éditeur | exit 0 |
| Build Game | exit 0 |
| `Sceno.Room.Library` | quatre modèles, bornes, obstacles, JSON et validation |
| `Sceno.Room.Persistence` | sauvegarde, relecture, blob corrompu refusé, suppression |
| `Sceno.Viewport.Room` | salle poussée, dimensions et obstacles exposés, retrait, compteur remis à zéro |
| Suite `Sceno` | **191 tests**, 0 échec |

Le test de bibliothèque vérifie notamment la black box : 12 × 8 × 6 m, deux poteaux, une scène,
une zone technique, rejet d’un point à 700 cm en X et clamp à 600 cm.

## 5. Limites

- **Salle rectangulaire centrée** : pas de rotation de salle, pas de forme irrégulière, pas
  d’étage ni de gradin modélisé.
- **Pas d’édition graphique des obstacles** : la bibliothèque et les dimensions sont
  modifiables, pas le déplacement individuel d’un poteau dans le viewport.
- **Pas d’import CAO** : seules les dimensions personnalisées sont saisies.
- **Contrôle au centre de la fixture** : l’emprise complète de la fixture, des échelles et des
  charges n’est pas contrôlée par rapport aux murs.
- **Pas de validation de sécurité** : les modèles sont des exemples, pas des relevés
  certifiés.
- **Pas de test visuel** : le rendu des lignes et des couleurs n’a pas été contrôlé dans une
  fenêtre ; les tests couvrent le modèle, la persistance et l’état du client.
