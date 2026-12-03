# Usages terrain et conformité — liste priorisée (T15)

Note de cadrage pour **T15** de [`App2.md`](../App2.md). Elle évalue les cinq usages terrain de la
roadmap (repérage par QR, mode hors ligne, checklists de conformité, étiquetage des câbles,
substitution de matériel) et les classe. C'était une **entrée de décision** ; depuis, P1 a été
livrée avec sa planche d'étiquettes (voir §3) et P2 avec son mécanisme de checklists (voir §4
et [`Checklists.md`](Checklists.md)). Les trois autres usages restent à ouvrir.

---

## 1. Méthode

Chaque usage est noté sur trois axes, dans l'état du code au moment de l'étude :

- **Valeur** (1 à 5) : à quel point le geste manque aujourd'hui sur site, et à quelle fréquence.
- **Effort** : S = quelques jours, M = 1 à 3 semaines, L = plusieurs semaines à un mois.
- **Faisabilité** : haute = s'appuie sur des briques déjà livrées ; moyenne = une brique
  structurante manque ; basse = il faudrait un produit ou une dépendance qui n'existent pas.

La priorisation est **valeur / effort**, avec la faisabilité comme filtre : un usage à faisabilité
basse ne passe pas en tête même s'il a de la valeur, parce qu'il coûterait surtout des
incertitudes.

Briques disponibles aujourd'hui (vérifiées dans le code) : base SQLite locale et migrations
001→013, métadonnées de types (T3), câbles typés avec longueur, patch DMX (`Sceno.Patch.*`),
rigging et charges (T8), validation à 5 règles (T5), exports PDF/CSV/JSON (T6), plans vectoriels
et planches (`ScenoVector`, `ScenoLayout`), snapshots (T10), nommage des fixtures
(`Sceno.FixtureNaming.*`), planche d'étiquettes des câbles, suite de 189 tests.

## 2. Classement

| # | Usage | Valeur | Effort | Faisabilité | Décision proposée |
|---|---|---|---|---|---|
| **P1** | Étiquetage automatique des câbles | 4/5 | S | Haute | **Livré** (§3) : repère, viewport, planche A4 |
| **P2** | Checklists de conformité | 5/5 | M | Moyenne-haute | **Mécanisme livré** (§4) : modèle, migration 014, signature, PDF ; contenu métier toujours à valider |
| **P3** | Substitution de matériel assistée | 4/5 | M | Moyenne | Prototype en « suggestion », jamais automatique |
| **P4** | Repérage par QR | 3/5 | M-L | Moyenne-basse | À confirmer par un retour terrain avant d'ouvrir |
| **P5** | Mode hors ligne pour repérage sur site | 3/5 | L | Basse | Requalifier le besoin (voir §7) |

## 3. P1 — Étiquetage automatique des câbles

**Besoin terrain.** Au montage, au démontage et au SAV, il faut retrouver « quel câble va où »
sans suivre le câble à la main. Aujourd'hui un câble a un identifiant technique, pas un
repère lisible sur le terrain.

**Ce qui existe.** `FScenoCable` porte l'origine, la destination, le connecteur, la longueur et
une note, mais **aucun libellé** ; la création se fait dans le viewport (T4) ; les règles de
nommage des fixtures sont déjà écrites et testées ; les exports CSV matériel et les plans PDF
existent, donc une planche d'étiquettes est un format de sortie de plus, pas un nouveau moteur.

**Ce qui manque.** Une règle de numérotation stable (par exemple `L1-024` par calque ou par
zone), une colonne dédiée en base (migration 013), l'unicité par projet, et une planche
d'étiquettes imprimable (texte + éventuellement code).

**Prototype proposé.** Attribution du libellé à la création, affichage dans le viewport à côté
du câble, export « planche d'étiquettes » A4. Aucune nouvelle interaction : on réutilise le flux
de création existant.

**Hypothèse de numérotation retenue (modifiable).** `<PRÉFIXE>-<NNN>` : un préfixe de trois
caractères majuscules tiré du nom du calque de la fixture de départ (« Cour » → `COU`), un
numéro sur trois chiffres pris comme `max(existant) + 1` pour ce préfixe. Exemples : `COU-001`,
`JAR-001`, `CAB-007`. Ce n'est pas une contrainte de schéma : la règle vit dans
`ScenoCableLabels` (`MakePrefix` / `FormatLabel`) et se change sans migration.

**État : livré.** Le libellé est attribué à la création dans
`FScenoCableCommands::CreateCable` (colonne `cable.label`, migration 013), l'unicité est garantie
par un index partiel `(project_id, label) WHERE label <> ''`, et le repère est exporté en JSON
et affiché au milieu du câble dans le viewport. Un libellé fourni (import, reprise d'une
étiquette collée) est conservé tel quel. La planche d'étiquettes A4 (`ScenoLayout`,
`WriteLabelSheetPdf`) imprime le repère et les deux extrémités, deux exemplaires par câble
(voir [`Cabling.md`](Cabling.md) §7). Reste le choix du préfixe par l'équipe, aujourd'hui dérivé
du nom de calque.

**Risques.**
- *Numérotation instable* : si le libellé est recalculé à chaque tri, les étiquettes déjà collées
  deviennent fausses. Le libellé doit être **attribué une fois** et jamais réattribué.
- *Collisions* entre projets et entre zones d'un même projet.
- *Habitudes d'équipe* : les préfixes par zone (cour, jardin, face) varient ; la règle doit être
  configurable, sinon elle sera contournée.

**Critère de succès.** Un câble créé reçoit un libellé unique ; supprimer un câble ne réattribue
pas son libellé ; la planche imprimée et le plan montrent le même repère.

## 4. P2 — Checklists de conformité

**Besoin terrain.** Avant l'ouverture au public, il faut pouvoir prouver que les contrôles ont
été faits : élingues, circuits et puissance, DMX, sorties, extincteurs. C'est un document daté,
nominatif, souvent demandé par l'exploitant.

**Ce qui existe.** Cinq règles de validation calculent déjà des constats exploitables
(`dmx.overlap`, `dmx.range`, `layout.collision`, `power.budget`, `power.circuit-missing`) ; les
snapshots figent un état ; l'export PDF est en place.

**Ce qui manque.** Un modèle de checklist (sections, items, caractère bloquant), l'état de chaque
item avec auteur et horodatage, un verrouillage après signature, et le lien entre un item et une
règle automatique (« cet item se remplit tout seul »).

**Prototype proposé.** Une checklist « montage » de huit items dont trois alimentés par les
règles existantes ; un état « prêt à ouvrir » calculé à partir des items bloquants ; un PDF daté
et nominatif.

**Risques.**
- *Responsabilité juridique* : une checklist interne n'est pas une certification. Le document doit
  dire ce qu'il est (aide à la décision) et ce qu'il n'est pas, comme le note déjà `App2.md`.
- *Contenu réglementaire* : il dépend du pays et du type de salle. Il doit être validé par un
  professionnel du spectacle, pas inventé par l'équipe de développement.
- *Cocher sans regarder* : sur les items critiques, exiger une preuve (valeur mesurée, photo,
  commentaire) plutôt qu'une simple case.

**Critère de succès.** Impossible de déclarer « prêt » avec un item bloquant vide ; le PDF produit
est daté, nominatif et non modifiable sans nouvelle révision.

**État : mécanisme livré, contenu ouvert.** Le modèle (`ScenoChecklist`), la migration 014
(`checklist_run`, `checklist_item`), le dépôt (`FScenoChecklistRepo`), l'état « prêt à ouvrir »,
la signature qui fige la révision et le PDF daté et nominatif
(`ScenoLayoutExport::WriteChecklistPdf`) sont en place et testés
(`Sceno.Checklist.Model`, `.Persistence`, `.Pdf`). Le modèle vierge ne contient que les cinq
règles automatiques : **aucun item réglementaire n'est inventé**. Les items métier, validés par
un professionnel, restent à saisir, et le panneau dans l'espace de travail reste à écrire. Voir
[`Checklists.md`](Checklists.md).

## 5. P3 — Substitution de matériel assistée

**Besoin terrain.** Un modèle est indisponible : quel matériel équivalent puis-je mettre sans
refaire le patch DMX ni dépasser la puissance du circuit ?

**Ce qui existe.** Les métadonnées de types (classe, canaux, puissance, connecteurs, dimensions,
poids), le patch DMX et ses modes, les contrôles de puissance et de collision, le calcul de
charges.

**Ce qui manque.** Un score de similarité **explicable** (même classe, canaux ≤, puissance ≤,
connecteurs compatibles) et une vérification que le patch reste valide après substitution.

**Prototype proposé.** Une action « proposer un équivalent » qui liste trois candidats avec, pour
chacun, les critères satisfaits et ceux qui changent (canaux, puissance, poids). Aucune
application automatique : choisir un candidat crée un snapshot avant modification.

**Risques.**
- *Suggestion dangereuse* : l'optique, la chaleur et le poids ne se déduisent pas de la fiche.
  Une substitution doit rester une **proposition** validée par un humain.
- *Données incomplètes* : les valeurs absentes sont déjà traitées comme « ? » et non comme zéro ;
  le score doit refuser de conclure sur une donnée manquante plutôt que de la supposer bonne.
- *Attente de disponibilité* : le logiciel ne connaît pas le stock réel ; ne pas laisser croire
  qu'un candidat est disponible.

**Critère de succès.** Chaque candidat affiche pourquoi il convient et ce qui change ; appliquer
exige une confirmation explicite ; un type sans métadonnées n'est jamais proposé en premier.

## 6. P4 — Repérage par QR

**Besoin terrain.** Retrouver un objet physique dans le plan (fixture, câble, accessoire) et
vérifier l'inventaire au chargement.

**Ce qui existe.** Des identifiants stables, l'impression de plans et de planches. **Aucun code
QR** n'existe dans le dépôt (vérifié) : ni encodage, ni décodage, ni lecteur.

**Ce qui manque.** Deux briques non triviales : encoder un QR (implémentation ou bibliothèque
tierce, avec sa licence) et le décoder depuis une caméra. S'y ajoutent la planche d'étiquettes et
un mode « scan » — or l'application est un poste desktop : la caméra est un cas d'usage à
confirmer.

**Prototype proposé (si le besoin est confirmé).** Génération des QR dans la planche d'étiquettes,
saisie ou scan d'un code ramenant la sélection sur l'objet dans le viewport.

**Risques.**
- *Dépendance tierce* : licence, taille, maintenance ; à arbitrer avant tout prototype.
- *Lecture en salle* : obscurité, étiquettes sales ou abîmées, reflets.
- *Logistique* : imprimer, coller, protéger, réimprimer à chaque changement — c'est un coût
  récurrent pour l'équipe, pas seulement un coût de développement.
- *Cycle de vie* : une étiquette survit au matériel ; un identifiant réutilisé envoie sur le
  mauvais objet.

**Critère de succès.** Un scan ramène la sélection sur le bon objet en moins de deux secondes,
sans réseau. Sans ce niveau de fiabilité, le QR reste un gadget.

## 7. P5 — Mode hors ligne

**Besoin exprimé.** « Travailler sur site, sans réseau. »

**Ce qui existe déjà.** L'application desktop **est** hors ligne : base SQLite locale, aucun
service cloud, exports PDF/CSV autonomes. Le besoin « ne pas dépendre du réseau sur le poste » est
donc déjà satisfait, et il faut le dire clairement pour ne pas financer deux fois la même chose.

**Le vrai écart.** Si le besoin est « sur une tablette en salle, pendant le montage », alors il
faut un **client mobile** : aucune interface tactile n'existe, et le rendu UE mobile est un
produit à part entière, avec sa propre synchronisation.

**Requalification proposée.** Traiter le besoin en deux questions : (a) le poste doit-il
fonctionner sans réseau ? Déjà acquis. (b) faut-il une tablette sur site ? Décision produit
distincte, effort L, à ne pas mélanger avec T15.

**Risques.** Doubler la surface de maintenance et les tests ; conflits de synchronisation entre
poste et tablette ; données de tournée à protéger sur un appareil nomade.

**Critère de succès (si (b) est retenu).** Une modification faite sur tablette revient sur le
poste sans perte ni doublon, avec un conflit signalé plutôt que fusionné en silence.

## 8. Ordre recommandé

1. **P1 — étiquetage des câbles** : gain immédiat, effort court, aucune dépendance nouvelle,
   réutilise les exports et le nommage déjà testés.
2. **P2 — checklists** : la plus forte valeur (sécurité et preuve), mais commencer par faire
   valider le contenu par un professionnel ; le reste s'appuie sur la validation et le PDF
   existants.
3. **P3 — substitution** : utile et différenciant, à condition de rester une suggestion explicable.
4. **P4 — QR** : seulement après un retour terrain qui confirme le geste et son support
   (desktop ? tablette ?).
5. **P5 — hors ligne** : requalifier ; ne pas ouvrir un client mobile tant que (b) n'est pas
   tranché.

## 9. Ce que cette note ne fait pas

- Aucun code, aucune migration, aucun prototype : les cinq usages restent à implémenter.
- Aucune mesure d'usage réel : la valeur est une estimation argumentée, à confirmer par des
  entretiens avec des équipes de tournée.
- Aucun chiffrage en jours-homme : les efforts sont relatifs (S/M/L), comme dans `App2.md`.

## 10. Décisions demandées

| Question | Pourquoi elle bloque |
|---|---|
| Schéma de numérotation des câbles (par zone ? par calque ? préfixe libre ?) | Il détermine la migration et l'unicité ; le changer après impression invalide les étiquettes collées |
| Contenu des checklists validé par un professionnel | Le contenu réglementaire ne peut pas être inventé par l'équipe |
| Le repérage se fait-il au poste ou sur tablette ? | Il décide entre P4 (QR au poste) et P5 (client mobile) |
| La substitution doit-elle proposer hors catalogue ? | Il décide du périmètre de données et du risque de suggestion fausse |
