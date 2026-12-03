# Rigging, traverses et charges — T8

Étape **T8** de [`App2.md`](../App2.md). Le module `ScenoRigging` existait déjà comme solveur
de poutres et rapport PDF/CSV ; T8 le relie à la scène réelle et ajoute la vue de charge dans
l’espace de travail.

---

## 1. Modèle

Le modèle structurel reste celui du module :

| Élément | Contenu |
|---|---|
| `FScenoTrussSection` | E, I, W, contrainte admissible, poids propre, flèche admissible |
| `FScenoTrussSpan` | portée, section, charges ponctuelles, appuis A/B, capacités constructeur |
| `FScenoHoistPoint` | position 3D, capacité, charge indépendante, catégorie |
| `FScenoStructure` | sections, travées et points de levage d’une implantation |

Le solveur traite chaque travée comme une poutre isostatique sur deux appuis simples. Il
calcule les réactions, le moment maximal, la flèche analytique, la contrainte et les
coefficients de sécurité. Aucune valeur constructeur n’est inventée : une section incomplète
ou un poids inconnu est refusé.

## 2. Construction depuis la scène

`ScenoRiggingScene::BuildFromProject` transforme les données du projet en structure :

- **un calque = un pont** ;
- les fixtures d’un calque sont projetées sur l’axe horizontal le plus long de leur emprise ;
- chaque masse vient de `fixture_type.weight_kg` ;
- deux points de levage sont placés aux extrémités, à l’altitude maximale du calque ;
- les charges situées au même centimètre sont agrégées ;
- les points de levage reçoivent la capacité saisie dans le panneau.

Un poids absent, un type introuvable ou une section incomplète **fait échouer** la
construction avec un message explicite : le calcul ne remplace jamais une masse inconnue par
zéro.

Un calque avec moins de deux fixtures, ou une portée inférieure à 50 cm, est ignoré avec un
avertissement. Un écart transversal supérieur à 25 cm est signalé : les charges sont alors
projetées sur l’axe du pont, ce qui ne modélise pas leur position hors axe. Un écart
d’altitude supérieur à 50 cm est également signalé : toutes les charges sont ramenées à
l’altitude maximale du calque, où sont placés les palans.

Les types de la palette Sceno reçoivent une masse de démonstration (22 kg pour un moving head,
3 kg pour un PAR LED, 7 kg pour un profile, 6 kg pour un strobe). Ces valeurs sont des
**données d’exemple**, à remplacer par les fiches constructeur avant toute exploitation.

## 3. Vue de charge

L’onglet **Rigging** propose :

- **Capacité palan (kg)** ;
- **Calculer depuis la scène** ;
- **Démonstration** ;
- **Exporter PDF** et **Exporter CSV** ;
- un résumé : nombre de ponts, charge totale, utilisation maximale, alertes rouges/orange ;
- pour chaque pont : longueur, état, barre d’utilisation colorée, réactions A/B, flèche,
  ratio de flèche et liste des charges avec leur position ;
- les points de levage avec charge/capacité et coefficient ;
- les alertes et les avertissements de projection.

Les couleurs suivent `ScenoSafetyFactors` : vert, orange sous 1,25 × le minimum, rouge sous le
minimum. Une capacité de palan trop faible produit donc une alerte visible, sans bloquer le
calcul.

## 4. Persistance et exports

Le dernier calcul est conservé en mémoire pour l’export. La structure de scène est aussi
sauvegardée sous `rigging:scene` dans `sceno_state`, comme la démonstration sous
`rigging:demo`. Les PDF et CSV sont écrits dans `Saved/ScenoRigging/` avec un horodatage.

## 5. Vérifications

| Contrôle | Résultat |
|---|---|
| Build éditeur | exit 0 |
| Build Game | exit 0 |
| `Sceno.Rigging.Scene.Loads` | réussi : deux calques → deux ponts, poids des types, positions, palans, calcul, alerte de surcharge, refus d’un poids inconnu |
| Tests `Sceno.Rigging.*` existants | solveur, sécurité, rapport, overlay |
| Suite `Sceno` | **189 tests**, 0 échec |

Exemple mesuré par le test : deux ponts (8 m et 6 m), quatre palans, **494 kg** avec poids
propre, utilisation maximale **5,8 %** pour la section d’exemple et 1000 kg par palan.

## 6. Limites

- **Un calque = un pont** : un calque contenant plusieurs traverses distinctes est traité
  comme une seule ligne ; il faut séparer les calques.
- **Projection sur un axe** : la largeur du pont et les charges hors axe ne sont pas
  modélisées. Un écart supérieur à 25 cm est seulement signalé.
- **Poutre isostatique** : pas de structure hyperstatique, de contreventement, de fatigue, de
  vent, de neige ni de dynamique.
- **Section d’exemple** : le panneau utilise `sx30` avec des valeurs de démonstration. Elles ne
  constituent pas une fiche constructeur.
- **Pas d’édition graphique des points d’accroche** : les palans sont déduits des extrémités du
  calque.
- **Pas de certification** : le calcul aide à préparer, il ne remplace ni un bureau d’études,
  ni une vérification de structure, ni une analyse de risque.
