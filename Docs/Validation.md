# Validation automatique de scène — T5

Étape **T5** de [`App2.md`](../App2.md). Le moteur transforme les données de scène en alertes
lisibles : collisions 2D, DMX, charge électrique et circuits manquants. Les alertes sont
**non bloquantes** : elles n'empêchent ni le placement, ni le patch, ni l'enregistrement.

---

## 1. Principe

`ScenoValidation::LoadScene` construit un instantané immuable depuis SQLite :

| Donnée | Source |
|---|---|
| fixtures (position, rotation, type, patch, circuit) | `fixture` |
| dimensions et puissance | `fixture_type.width_cm/depth_cm/power_watts` |
| footprint effectif | `ScenoTypeModes::ResolveFootprint` sur le mode DMX de la fixture |
| circuits (phase, tension, disjoncteur, cos φ) | `circuit` |

`FScenoValidationEngine::Run` exécute ensuite les règles activées sur cet instantané. Aucune
règle n'écrit en base, n'incrémente de révision et ne modifie la scène : la validation peut
être relancée autant de fois que nécessaire, y compris sur une scène valide.

Les alertes sont triées par gravité décroissante (`erreur`, `avertissement`, `info`), puis par
règle et par sujet. Chaque alerte porte la règle, l'objet visé et un message compréhensible.

## 2. Règles livrées

| Identifiant | Gravité | Condition |
|---|---|---|
| `layout.collision` | avertissement | deux emprises 2D se chevauchent, rotation Y comprise |
| `dmx.range` | erreur | univers < 1, adresse hors 1..512, ou bloc dépassant 512 |
| `dmx.overlap` | erreur | deux fixtures occupent un canal commun du même univers |
| `power.budget` | erreur / avertissement / info | circuit au-delà de 100 %, au-delà de 80 %, ou puissance inconnue |
| `power.circuit-missing` | avertissement | une fixture référence un circuit absent |

### Collision 2D

Chaque fixture est représentée par un rectangle orienté : centre `(X, Y)`, largeur/profondeur
du type, rotation lacet. Le test utilise les axes des deux rectangles (SAT). Une dimension
inconnue (0) est remplacée par **40 cm**, valeur de repli volontairement grossière.

Deux appareils qui se touchent bord à bord sont signalés. Un empilement volontaire (deux
appareils au même endroit sur une perche) produit donc une alerte : c'est un avertissement,
pas un refus.

### DMX

Le bloc est `[adresse, adresse + footprint - 1]`, footprint effectif borné à 1..512. Un bloc
adjacent (`1..16` puis `17..32`) n'est pas un conflit. Le rule de plage ignore les blocs
invalides, qui sont déjà signalés par `dmx.range`, pour éviter les doublons.

### Énergie

Le calcul réutilise `ScenoPower::Evaluate` (E16) : `I = P / (U·cosφ)`, marge de tournée à
**80 %** du disjoncteur, surcharge au-delà de **100 %**. Une fixture dont le type ne déclare
aucune puissance est comptée dans le circuit mais produit une alerte `info` : la charge
affichée est un minorant. Un circuit vide n'est pas signalé.

## 3. Activation des règles

`FScenoValidationEngine::Run(Scene, Rules, DisabledRuleIds)` ignore les règles dont
l'identifiant est dans `DisabledRuleIds`. `DescribeRules` fournit les métadonnées du panneau.
Le panneau conserve la sélection pour la session ; elle n'est pas encore persistée dans le
projet.

## 4. Panneau

L'onglet **Validation** de l'espace de travail propose :

- **Valider la scène** : recharge l'instantané et relance les règles actives ;
- une case à cocher par règle, avec sa gravité et sa description ;
- **Tout activer** ;
- un résumé `erreurs / avertissements / infos / fixtures / circuits` ;
- la liste des alertes, colorées par gravité.

La validation est aussi relancée automatiquement à l'ouverture de l'onglet.

## 5. Vérifications

| Contrôle | Résultat |
|---|---|
| Build éditeur | exit 0 |
| Build Game | exit 0 |
| `Sceno.Validation.Rules` | réussi : DMX, plage, collision/rotation, marge, surcharge, puissance inconnue, circuit absent, désactivation, tri, scène inchangée |
| `Sceno.Validation.Loader` | réussi : dimensions, puissance, footprint et circuit lus depuis SQLite |
| Suite `Sceno` | **191 tests**, 0 échec |

## 6. Limites

- **2D seulement** : pas de collision avec les structures, les perches, les murs ou les
  obstacles qui ne sont pas des fixtures.
- **Dimensions déclaratives** : un type sans largeur/profondeur utilise le repli de 40 cm,
  qui peut produire un faux positif ou masquer un chevauchement réel.
- **Pas de règle de sécurité certifiée** : la validation aide à préparer, elle ne remplace
  pas une étude de charges, un calcul de structure ou une vérification électrique.
- **Pas de validation du câblage** : les câbles T4 ne sont pas encore contrôlés (extrémités,
  longueur, chaîne DMX).
- **Sélection des règles non persistée** : elle est perdue à la fermeture de la fenêtre.
- **Pas de correction automatique** : les alertes décrivent, elles ne déplacent ni ne
  renumérotent rien.
