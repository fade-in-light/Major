# Prévisualisation 3D — T7

Étape **T7** de [`App2.md`](../App2.md). Elle ajoute une lecture 3D minimale de la scène 2D
existante : volumes de fixtures, navigation et masquage des couches.

---

## 1. Choix technique

Le viewport Sceno est un `FViewportClient` runtime qui dessine déjà sa grille et ses fixtures
via `FCanvas`. T7 prolonge ce chemin plutôt que d'introduire un `UWorld`, des acteurs ou des
meshes :

| Option | Décision |
|---|---|
| Acteurs `AStaticMeshActor` | écarté : dépend du monde et du chargement de meshes, difficile à tester sans fenêtre |
| Rendu moteur complet | écarté : hors périmètre « pas de rendu photoréaliste » |
| Boîtes filaires projetées avec `FCanvas` | retenu : même caméra, même profondeur, zéro asset |

Le modèle géométrique vit dans `ScenoData` (`Scene/ScenoPreview3D.h`) et ne dépend d'aucun rendu.
Le client de viewport ne fait que projeter et tracer.

## 2. Modèle de volume

`ScenoPreview::MakeBox` construit une boîte orientée à partir de :

- la position et la rotation de la fixture ;
- `width_cm`, `depth_cm`, `height_cm` du type de fixture ;
- à défaut, `SizeCm` (métadonnée ou 15 cm) comme largeur/profondeur, et 1,25 × cette taille en
  hauteur.

Le volume est **posé sur le point d'ancrage** : `Center.Z = Position.Z + Height/2`. Une fixture
au sol repose donc sur `Z = 0` ; une fixture accrochée montre son volume au-dessus du point
d'accroche.

La boîte expose 8 coins et 12 arêtes. La projection réutilise `ScenoViewport::ProjectToScreen` :
les arêtes dont un coin passe derrière la caméra sont ignorées, et les volumes sont triés du
plus lointain au plus proche avant tracé.

## 3. Affichage

| Élément | Rendu |
|---|---|
| Volumes | 12 arêtes par fixture, couleur dérivée de la fixture, jaune pour la sélection |
| Étiquettes | nom du type (ou 8 premiers caractères de l'identifiant) au centre du volume |
| Marqueurs 2D | carrés historiques, pour le placement et le picking |
| Câbles | lignes entre fixtures, masquables |
| Grille | inchangée, sur le sol |

Le panneau **Vue 3D**, en haut à droite du viewport, expose les cases **Volumes**,
**Marqueurs**, **Câbles** et **Étiquettes**, plus **Cadrer** (fixture sélectionnée) et
**Recentrer** (caméra par défaut).

### Raccourcis ajoutés

| Touche | Effet |
|---|---|
| `P` | affiche/masque les volumes |
| `L` | affiche/masque les étiquettes |
| `F` | cadre la fixture sélectionnée |

La navigation existante ne change pas : clic gauche = orbite, clic milieu = pan, molette = zoom,
W/S/A/D + E/C = vol libre, pavé numérique 1/3/7/5 = vues.

## 4. Mesures

Le coût CPU du modèle est mesuré par `Sceno.Preview3D` : **400 volumes construits et projetés**
(3 200 projections de coins) en **0,576 ms** sur ce poste lors de la suite finale, soit environ
**1,4 µs par volume**.
Le test échoue au-delà de 250 ms, seuil volontairement large pour ne pas dépendre de la charge
de la machine.

Cette mesure couvre la géométrie et la projection, pas les appels `FCanvas::DrawItem` : le
temps du rendu réel est journalisé par `ScenoViewport` (`Volumes x ms`) et par `-ScenoProof`
(`%d vol ... %.3f ms 3D`). Aucune nouvelle mesure de cadence avec 300 volumes n’a été faite
dans cette étape ; la mesure E17 sans volumes donnait 37,2 fps, limitée par le pipeline
Slate/RHI et non par `Draw`.

## 5. Vérifications

| Contrôle | Résultat |
|---|---|
| Build éditeur | exit 0 |
| Build Game | exit 0 |
| `Sceno.Preview3D` | réussi : dimensions, rotation, repli, 8 coins/12 arêtes, projection, refus derrière caméra, cadrage, coût CPU |
| `Sceno.Viewport.Preview3D` | réussi : options par défaut, touches P/L/F, masquage, cadrage sur sélection |
| Suite `Sceno` | **168 tests**, 0 échec |

## 6. Limites

- **Volumes filaires** : pas de faces opaques ni d’occlusion entre fixtures ; l’ordre de
  profondeur ne s’applique qu’au tracé des arêtes.
- **Pas de picking 3D** : la sélection reste celle du plan 2D.
- **Pas d’édition 3D** : pas de gizmo, pas de déplacement par axe.
- **Pas de rendu photoréaliste ni de simulation lumière** : hors périmètre T7.
- **Dimensions déclaratives** : un type sans dimensions utilise le repli, donc le volume peut
  ne pas correspondre à l’appareil réel.
- **Pas de mesure de fps avec 300 volumes** : seule la géométrie est mesurée ici.
