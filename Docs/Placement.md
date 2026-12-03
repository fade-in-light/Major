# UX du menu de placement — T13

Étape **T13** de [`App2.md`](../App2.md). Le menu de placement (touche **M**) listait toute la
bibliothèque dans l'ordre du fabricant : sur 40 modèles, trouver le bon demandait de lire la
liste entière. Il propose maintenant une recherche, deux filtres, des favoris et la fiche du
modèle sélectionné.

---

## 1. Modèle testable

Toute la logique d'affichage vit dans `ScenoData` (`Scene/ScenoPlacementMenu.h`), sans Slate ni
viewport :

| Fonction | Rôle |
|---|---|
| `Matches` | un type satisfait-il le filtre |
| `CollectMatches` | indices visibles, **favoris d'abord puis par nom** |
| `CollectManufacturers` / `CollectCategories` | valeurs distinctes, triées sans tenir compte de la casse |
| `CycleFacet` | « tous » → valeur → … → « tous » |
| `DescribeType` | fiche technique affichée sous la liste (et reprise par l'inspecteur) |
| `LoadFavorites` / `SaveFavorites` | favoris persistants |

L'ordre de `CollectMatches` est significatif : le client numérote ses lignes avec, donc un clic
et la sélection clavier retombent toujours sur le même modèle.

## 2. Recherche

La saisie va directement dans la requête, sans champ à cliquer : le menu étant ouvert, toute
lettre, chiffre, espace, tiret ou point tapé est ajouté à la recherche, **Retour arrière**
efface le dernier caractère.

La requête est découpée en mots et **chacun** doit apparaître dans le nom, le fabricant, la
classe ou les connecteurs :

| Saisie | Résultat |
|---|---|
| `par` | « PAR 64 LED », « ColorSource PAR » |
| `ETC PAR` | seulement « ColorSource PAR » |
| `powercon` | les modèles dont les connecteurs mentionnent PowerCON |
| `moving` | « Moving Head 300 » |

La casse est ignorée et les espaces autour des mots aussi.

## 3. Filtres

- **Tab** cycle le filtre fabricant ; un clic sur la ligne « Fabricant : … » fait la même chose.
- Un clic sur la ligne « Classe : … » cycle la classe.
- Chaque cycle se termine par « tous », qui ne filtre plus rien.
- Les deux filtres se cumulent avec la recherche : « ETC » + « PAR » + `led` ne laisse que ce
  qui satisfait les trois.

Le compteur sous les filtres annonce ce qui reste : « 2 / 6 modeles ».

## 4. Favoris

- Un clic sur l'étoile `*` en début de ligne bascule le favori du modèle sélectionné, sans fermer le menu. (Pas de raccourci clavier : tant que le menu est ouvert, chaque lettre va à la recherche.)
- Les favoris apparaissent **en tête de liste**, triés par nom, et gardent leur étoile.
- Ils sont écrits dans `Saved/ScenoPlacementFavorites.json` (`sceno.placement.favorites`,
  version 1), triés pour rester lisibles dans un diff. L'écriture passe par un fichier
  temporaire puis un renommage.
- Un fichier absent n'est pas une erreur : premier lancement, aucun favori. Un fichier corrompu
  ou d'un autre format est signalé dans le message d'action et laissé de côté ; aucun favori
  fantôme n'est chargé.

## 5. Affichage des modèles

Chaque ligne montre `* Fabricant - Nom [Classe]`, en jaune si sélectionnée, en ambre si favorite.
Sous la liste, la fiche du modèle sélectionné donne classe, fabricant, dimensions, poids,
puissance, canaux DMX et connecteurs. Les valeurs absentes sont écrites « ? » ou « non
renseigné » plutôt que 0, pour ne pas faire passer une inconnue pour une mesure.

## 6. Raccourcis

Affichés en bas du menu, ils n'ont pas à être devinés :

| Touche | Effet |
|---|---|
| **M** (menu fermé) | ouvrir le menu |
| Lettres, chiffres, espace, `-`, `.` | ajouter à la recherche |
| **Retour arrière** | effacer le dernier caractère |
| **↑ / ↓** | modèle précédent / suivant (circulaire) |
| **Entrée** | valider le modèle et fermer le menu |
| **Tab** | fabricant suivant |
| Clic sur `*` | basculer le favori sans fermer le menu |
| Clic sur une ligne | choisir ce modèle et fermer |
| Clic ailleurs | placer une fixture du modèle courant |
| **Échap** | fermer le menu |

Tant que le menu est ouvert, il capte le clavier : les raccourcis de scène (G, R, P…), les vues
prédéfinies du pavé numérique et **M** lui-même ne s'appliquent pas. Sans cela, taper « moving »
fermerait le menu dès le premier `m` et taper « 3000 » changerait la caméra. Le menu se ferme par
**Échap** ou **Entrée**, ou par un clic hors de sa zone.

## 7. Preuve à l'écran (`-ScenoProofMenu`)

Le menu est vérifié à l'image, pas seulement en nombres. L'option `-ScenoProofMenu` ouvre une base
de démonstration (six modèles, deux fabricants, trois classes, des valeurs manquantes), branche le
viewport dessus, puis rejoue le parcours en appelant les mêmes méthodes que Slate
(`OnKeyDown`, `OnMouseButtonDown`) et capture le viewport après chaque étape :

| Capture | État visé |
|---|---|
| `menu-01-ouvert.png` | six lignes, fiche du modèle, raccourcis |
| `menu-02-recherche.png` | requête `moving`, deux lignes |
| `menu-03-filtre.png` | fabricant `Clay Paky` après **Tab** |
| `menu-04-favori.png` | étoile cliquée, menu toujours ouvert |
| `menu-05-clic-classe.png` | classe `Moving head` après clic sur la puce |
| `menu-06-choix.png` | clic sur une ligne : modèle choisi, menu fermé |
| `menu-07` / `menu-08` | clic sur le sol : fixture placée ; même image une seconde plus tard |
| `menu-09-ferme.png` | **Échap** : le menu a disparu, la scène est intacte |

Lancer :

```
UnrealEditor.exe ScenoSuite.uproject -game -ScenoProofMenu -log -windowed -resx=1280 -resy=720
```

### Ce que la première exécution a révélé

Deux défauts qu'aucun test ne voyait :

1. **Taper « moving » fermait le menu** — la touche **M** était traitée comme raccourci avant la
   saisie. Corrigé : menu ouvert, les lettres (M compris) vont à la recherche, et les vues
   prédéfinies du pavé numérique (dont `7`) sont neutralisées pour que « 3000 » s'écrive.
2. **Les lignes de l'ancienne mise en page restaient affichées** sous la nouvelle : le viewport
   ne vidait pas son fond entre deux images, donc un panneau qui rétrécit laissait un fantôme.
   Corrigé par un aplat opaque en début de `Draw` (voir [`Viewport.md`](Viewport.md)).

## 8. Vérifications

| Contrôle | Résultat |
|---|---|
| Build éditeur | exit 0 |
| Build Game | exit 0 |
| `Sceno.Placement.Menu` | recherche mono/multi-mots et par connecteur, casse et espaces, filtres fabricant/classe cumulés, favoris en tête et triés, filtre « favoris seuls », facettes triées et cycliques, compteurs, fiche technique (valeurs absentes incluses), caractères de saisie acceptés/refusés, favoris relus, retirés, fichier absent, fichier corrompu, format inconnu |
| Suite `Sceno` | **185 tests**, 0 échec |
| Captures écran (`-ScenoProofMenu`) | 9 captures ; l'état journalisé (requête, filtres, modèle choisi, favoris, nombre de lignes) correspond à l'image à chaque étape ; le menu fermé ne laisse aucun reste |

## 9. Limites

- **Pas de test automatique du client** : la saisie et les clics passent par `OnKeyDown` et
  `OnMouseButtonDown`, exercés à la main par `-ScenoProofMenu` (captures + journal), pas par la
  suite `Sceno` ; une régression du rendu ne ferait échouer aucun test.
- **Pas de test multi-écrans** : les positions cliquables sont en pixels du viewport ; un
  facteur d'échelle DPI différent n'a pas été essayé.
- **Clavier AZERTY** : l'ouverture du menu accepte le caractère `m` et la position physique
  (`comma`) ; les autres raccourcis utilisent des noms de touches (`Tab`, flèches, `Entrée`),
  pas des caractères, donc ils ne dépendent pas de la disposition. Une fois le menu ouvert,
  `M` est une lettre de recherche, plus un raccourci.
- **Favoris et preuve** : `-ScenoProofMenu` écrit dans le vrai fichier de favoris ; après un
  passage, il peut rester un favori de démonstration (`type.mover`) à retirer à la main.
- **Favoris par poste** : le fichier est dans `Saved/`, pas dans la base du projet ; deux
  personnes sur deux machines ont leurs propres favoris.
- **Pas de tri choisi** : l'ordre est favoris puis nom ; aucune autre option de tri.
- **Pas d'édition de bibliothèque** : hors périmètre de T13, la création de types reste ailleurs.
