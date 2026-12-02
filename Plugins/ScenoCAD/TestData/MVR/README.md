# Données de test MVR

| Fichier | Origine | Contenu |
|---|---|---|
| `Small.mvr`, `Wide.mvr` | écrits pour les tests E13 | XML minimal, attributs (`gdtfSpec`, `universe`, `address`), 2 et 4 fixtures |
| `FestivalGrandMA3.mvr` | **export réel** | `Basic Festival` de Johannes Lutra, diffusé par gdtf.eu |

## `FestivalGrandMA3.mvr`

- Source de l'export : `https://www.gdtf.eu/mvr_files/Basic_Festival.mvr`, référencé sur
  <https://www.gdtf.eu/mvr/examples> et distribué par son auteur (Johannes Lutra) pour
  l'expérimentation MVR.
- `GeneralSceneDescription.xml` est **repris tel quel**, octet pour octet : c'est le format réel
  d'un export de console (grandMA3 2.3), pas une reformulation.
- Les **payloads GDTF embarqués ont été retirés** de l'archive : 10 070 574 octets → 15 351
  octets. Le fichier reste un MVR valide (les `GDTFSpec` sont des références), et cela évite de
  versionner 10 Mo de modèles 3D pour un test de lecture de scène.

Caractéristiques utiles au test :

| Propriété | Valeur dans le fichier |
|---|---|
| Version MVR | `verMajor=1 verMinor=5` |
| Fixtures | **146** |
| Calques | **25** |
| Specs GDTF distinctes | 8 (`Manufacturer@Model.gdtf`) |
| Adresses | `<Addresses><Address break="0">20993</Address></Addresses>`, absolues de 5 121 à 31 275 |
| Transform | `<Matrix>{...}{...}{...}{tx,ty,tz}</Matrix>` en millimètres, pour les 146 fixtures |
| Cas limites | 1 fixture sans `<GDTFMode>`, 1 `GDTFSpec` sans extension (`Cluster S2`) |
