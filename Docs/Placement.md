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

- **F** ou un clic sur l'étoile `*` en début de ligne bascule le favori du modèle sélectionné.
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
| **M** | ouvrir / fermer le menu |
| Lettres, chiffres, espace, `-`, `.` | ajouter à la recherche |
| **Retour arrière** | effacer le dernier caractère |
| **↑ / ↓** | modèle précédent / suivant (circulaire) |
| **Entrée** | valider le modèle et fermer le menu |
| **Tab** | fabricant suivant |
| **F** | basculer le favori |
| Clic sur `*` | basculer le favori sans fermer le menu |
| Clic sur une ligne | choisir ce modèle et fermer |
| Clic ailleurs | placer une fixture du modèle courant |
| **Échap** | fermer le menu |

Tant que le menu est ouvert, il capte le clavier : les raccourcis de scène (G, R, P…) ne
s'appliquent pas, ce qui évite de dupliquer une fixture en tapant une recherche.

## 7. Vérifications

| Contrôle | Résultat |
|---|---|
| Build éditeur | exit 0 |
| Build Game | exit 0 |
| `Sceno.Placement.Menu` | recherche mono/multi-mots et par connecteur, casse et espaces, filtres fabricant/classe cumulés, favoris en tête et triés, filtre « favoris seuls », facettes triées et cycliques, compteurs, fiche technique (valeurs absentes incluses), caractères de saisie acceptés/refusés, favoris relus, retirés, fichier absent, fichier corrompu, format inconnu |
| Suite `Sceno` | **179 tests**, 0 échec |

## 8. Limites

- **Pas de test visuel** : le menu n'a pas été ouvert à l'écran ; la logique est testée, le
  rendu (positions des lignes, zones cliquables) ne l'est pas.
- **Pas de test du client** : la saisie et les clics sont branchés sur `OnKeyDown` et sur les
  zones calculées au dessin ; aucun test n'automatise ce chemin, faute de harnais de fenêtre.
- **Clavier AZERTY** : la lettre M reste accessible par la touche physique (`comma`) comme
  avant ; les autres raccourcis du menu utilisent des noms de touches (`Tab`, flèches,
  `Entrée`), pas des caractères, donc ils ne dépendent pas de la disposition.
- **Favoris par poste** : le fichier est dans `Saved/`, pas dans la base du projet ; deux
  personnes sur deux machines ont leurs propres favoris.
- **Pas de tri choisi** : l'ordre est favoris puis nom ; aucune autre option de tri.
- **Pas d'édition de bibliothèque** : hors périmètre de T13, la création de types reste ailleurs.
