# Prévisualisation 3D — T7

Étape **T7** de [`App2.md`](../App2.md). Elle ajoute une lecture 3D de la scène 2D existante :
volumes de fixtures, navigation et masquage des couches.

Depuis la vue 3D réelle, les arêtes de boîtes sont remplacées par de **vrais volumes de
matériel ombrés** (lyre, PAR, strobe, barre, découpe), générés en code puis, plus tard, par des
modèles importés. Les boîtes ne servent plus qu'au contour de sélection et aux fixtures les plus
lointaines.

---

## 1. Choix technique

Le viewport Sceno est un `FViewportClient` runtime qui dessine déjà sa grille et ses fixtures
via `FCanvas`. T7 prolonge ce chemin plutôt que d'introduire un `UWorld`, des acteurs ou des
meshes :

| Option | Décision |
|---|---|
| Acteurs `AStaticMeshActor` | écarté : dépend du monde et du chargement de meshes, difficile à tester sans fenêtre |
| Rendu moteur complet | écarté : hors périmètre « pas de rendu photoréaliste » |
| Boîtes filaires projetées avec `FCanvas` | retenu en T7, **remplacé** par des meshes ombrés (§2bis) |
| Meshes procéduraux + triangles `FCanvas` | retenu : vrais volumes, zéro asset, testable sans fenêtre |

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

## 2bis. Vrais modèles de matériel

Le rendu ne trace plus 12 arêtes : il remplit des triangles éclairés, construits par famille.

| Module | Rôle |
|---|---|
| `Scene/ScenoGearMesh.h` | famille (`kind`), mesh indexé (sommets + normales + indices), génération |
| `Scene/ScenoGearRender.h` | projection, retrait des faces arrière, ombrage plat, tri peintre |

### Familles

`ScenoGear::KindFromCategory` lit la catégorie de la fiche technique (et le nom du type) :
`Moving head`/`Lyre` → lyre, `PAR`/`Wash` → PAR, `Strobe` → strobe, `Bar`/`Batten` → barre,
`Profile`/`Spot`/`Fresnel`/`Découpe` → découpe, sinon boîte.

Chaque famille est assemblée dans le repère local de la fixture (origine au point d'ancrage,
+X vers l'optique, +Z vers le haut) aux dimensions du type (`width_cm`, `depth_cm`,
`height_cm`) : pied, étrier, tête et optique pour une lyre, fût et vasque pour un PAR, corps et
face lumineuse pour une strobe, fûts alignés pour une barre. Rien ne dépasse l'emprise déclarée
par la fiche : les tests le vérifient.

Coût par famille (40 × 35 × 60 cm, 12 segments) : boîte 12 triangles, lyre ~250, PAR et strobe
~100, barre ~150. Un niveau de détail réduit (6 segments, sans optiques) tombe sous 100.

### Rendu

`ScenoGearRender::Build` transforme le mesh (position + rotation de la fixture), projette les
trois sommets avec `FScenoScreenProjector`, retire les faces tournées vers l'arrière, rejette les
triangles derrière la caméra ou plus petits qu'un demi-pixel, applique un ombrage plat
(lumière directionnelle fixe + ambiance) puis empile le résultat. Le tri peintre est global :
toutes les fixtures sont fusionnées dans un seul lot de triangles, trié du plus loin au plus
près, donc une fixture proche recouvre bien une lointaine.

Les couleurs sont converties en linéaire avant l'envoi au canvas : sans cela, un gris acier
devenait un blanc délavé et l'ombrage ne se lisait plus.

### Niveaux de détail et cache

| Distance | Segments | Détails | Triangles |
|---|---|---|---|
| < 6 m | 12 | optiques, étriers | plein |
| < 15 m | 8 | non | réduit |
| < 45 m | 6 | non | réduit |
| au-delà | — | boîte | 12 |

Au-delà de 200 fixtures, un palier est retiré à toutes les distances pour tenir le budget d'une
image. Les meshes sont mis en cache par famille, dimensions au centimètre et palier : deux
fixtures du même type ne sont générées qu'une fois.

## 3. Affichage

| Élément | Rendu |
|---|---|
| Volumes | meshes ombrés par famille, teinte de la fixture, jaune pour la sélection |
| Sélection | contour jaune de la boîte englobante, en plus de la teinte |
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
| `Sceno.Gear.Mesh` | réussi : familles, emprise, normales unitaires, triangles non dégénérés, déterminisme, niveaux de détail |
| `Sceno.Gear.Render` | réussi : triangles produits, retrait des faces arrière, profondeurs devant la caméra, ombrage, tri peintre, accumulation, sélection |
| Capture `-ScenoProofGear` | `Saved/Screenshots/gear-3d.png` : six familles côte à côte, contrôle à l'œil |
| Suite `Sceno` | **191 tests**, 0 échec |

## 6. Limites

- **Tri peintre, pas de tampon de profondeur** : deux triangles qui s’interpénètrent peuvent
  se recouvrir dans le mauvais ordre.
- **Modèles procéduraux** : les volumes sont des approximations par famille, pas les appareils
  réels ; un fichier importé (glTF `.glb`, MVR) n’est pas encore lu.
- **Pas de picking 3D** : la sélection reste celle du plan 2D.
- **Pas d’édition 3D** : pas de gizmo, pas de déplacement par axe.
- **Pas de rendu photoréaliste ni de simulation lumière** : hors périmètre T7.
- **Dimensions déclaratives** : un type sans dimensions utilise le repli, donc le volume peut
  ne pas correspondre à l’appareil réel.
- **Pas de mesure de fps avec 300 volumes** : seule la géométrie est mesurée ici.
- **Pas d’occlusion ni d’ombres portées** : chaque fixture est éclairée isolément.

## 7. Import prévu

Le champ `ModelMeshPath` (fiche technique) désigne le modèle à charger à la place du volume
procédural.

1. **glTF 2.0 binaire (`.glb`)** en priorité : un seul fichier, géométrie et matériaux, lisible
   par un parseur maison (en-tête + blocs JSON/bin), sans pipeline d’assets UE.
2. **MVR** : archive zip contenant les glTF des fixtures et leur patch DMX — même parseur
   derrière, plus la lecture des positions.
3. **FBX** seulement en repli : format binaire complexe, import par l’éditeur impossible à
   tester hors fenêtre.

L’import produira les mêmes structures que `ScenoGearMesh` : le rendu, le cache et les tests
restent inchangés.
