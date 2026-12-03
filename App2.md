# ScenoSuite — Roadmap de suivi (App2)

Ce document liste les pistes de suivi proposées pour ScenoSuite, classées par valeur estimée.  
T1 à T14 sont **livrées** (build éditeur, build Game et suite `Sceno` verts à chaque étape) ; T15 reste **non démarrée**, sa note de cadrage est dans [`Docs/FieldUsages.md`](Docs/FieldUsages.md). Chaque entrée est détaillée pour servir de base à une implémentation future.

## Conventions

- **Priorité** : P1 = très forte valeur / fondation, P2 = forte valeur, P3 = valeur moyenne/stratégique.
- **Effort estimé** : S = quelques jours, M = 1 à 3 semaines, L = plusieurs semaines/mois.
- **Statut** : `LIVRÉ` (fonctionnalité en place, couverte par la suite) ou `NON DÉMARRÉ`.
- **Vérification attendue** : build éditeur + build Game + suite `Sceno` + vérification manuelle quand applicable.

---

## P1 — Fondations de l'éditeur

### T1 — Undo/redo et historique d'actions

- **Valeur** : Très forte.
- **Effort** : M.
- **Statut** : LIVRÉ.
- **Pourquoi** : Sans historique, toute erreur de placement, rotation ou duplication est destructive. L'historique rend l'éditeur fiable et débloque les futures fonctionnalités complexes.

**Périmètre**
- Historique des actions d'édition dans le viewport.
- Au minimum : placement, sélection, déplacement, duplication, rotation, suppression, annulation de menu.
- Commande `Undo` et `Redo` avec raccourcis clavier.
- Limite d'historique configurable.
- Indication visuelle simple de l'état undo/redo.

**Hors périmètre**
- Historique persistant entre sessions.
- Collaboration temps réel.
- Macros enregistrées.

**Travail détaillé**
1. Définir une abstraction de commande d'édition, par exemple `IScenoEditCommand`, avec `Execute`, `Undo`, `Redo`, `Describe`.
2. Encapsuler les mutations existantes du viewport dans des commandes plutôt que des modifications directes.
3. Implémenter une pile `UndoStack` et une pile `RedoStack`.
4. Invalider `RedoStack` lorsqu'une nouvelle action est exécutée après un undo.
5. Ajouter des raccourcis clavier documentés, compatibles AZERTY et QWERTY.
6. Ajouter des tests unitaires sur la pile : undo, redo, invalidation, limite de taille.
7. Exposer l'état undo/redo à l'UI si nécessaire.

**Livrables**
- Interface de commande d'édition.
- Pile undo/redo.
- Commandes pour les actions viewport existantes.
- Tests `Sceno.Viewport.UndoRedo.*`.

**Critères d'acceptation**
- `Ctrl+Z` annule la dernière action d'édition.
- `Ctrl+Y` ou `Ctrl+Shift+Z` la rétablit.
- Une nouvelle action après undo efface l'historique redo.
- Les tests de pile passent sans fuite de mémoire.
- Aucune régression sur les 158 tests `Sceno` existants.

**Vérifications**
- Build éditeur.
- Build Game.
- Suite `Sceno`.
- Test manuel : placer, dupliquer, tourner, undo, redo.

**Risques**
- Refactor important du client viewport.
- Risque de coupler l'historique aux structures de données actuelles trop tôt.

---

### T2 — Grille, snap et alignement

- **Valeur** : Très forte.
- **Effort** : M.
- **Statut** : LIVRÉ.
- **Pourquoi** : Le placement précis est central pour un plan de scène. Le snap réduit les erreurs de position et accélère le travail quotidien.

**Périmètre**
- Grille visible configurable.
- Snap sur grille.
- Snap sur fixtures existantes.
- Alignement horizontal/vertical.
- Affichage temporaire des guides d'alignement.

**Hors périmètre**
- Contraintes paramétriques complexes.
- Aimants physiques ou collision temps réel.
- Snap 3D avancé.

**Travail détaillé**
1. Ajouter un paramètre de taille de grille dans le viewport.
2. Implémenter une fonction `SnapToGrid(FVector2D)` utilisée lors du déplacement.
3. Implémenter `SnapToFixtures` avec tolérance configurable.
4. Ajouter des guides d'alignement affichés pendant le déplacement.
5. Ajouter des raccourcis pour activer/désactiver le snap.
6. Ajouter des tests sur les fonctions de snap avec cas limites.
7. Documenter les raccourcis.

**Livrables**
- Paramètres de grille/snap.
- Guides visuels.
- Tests géométriques.

**Critères d'acceptation**
- Une fixture déplacée s'aligne sur la grille selon la configuration.
- Les guides apparaissent lorsqu'une alignement est détecté.
- Le snap peut être désactivé sans redémarrer l'éditeur.
- Les tests de snap passent.

**Vérifications**
- Build éditeur.
- Build Game.
- Suite `Sceno`.
- Test manuel avec plusieurs fixtures.

**Risques**
- Performance si le snap parcourt trop d'objets.
- Ambiguïté sur la priorité entre snap grille et snap fixtures.

---

## P1 — Données métier et validation

### T3 — Métadonnées fixtures enrichies

- **Valeur** : Très forte.
- **Effort** : M.
- **Statut** : LIVRÉ.
- **Pourquoi** : Les dimensions, le poids, la consommation et les canaux DMX sont nécessaires pour que l'éditeur devienne un outil de préparation réelle de spectacle.

**Périmètre**
- Extension du modèle `FScenoFixtureTypeRow`.
- Champs : dimensions réelles, poids, puissance, canaux DMX, connecteurs, fabricant, catégorie.
- Affichage dans le menu de placement et l'inspecteur.
- Migration/compatibilité des données existantes.

**Hors périmètre**
- Bibliothèque 3D complète.
- Import automatique depuis fabricants.
- Simulation photométrique.

**Travail détaillé**
1. Auditer le schéma actuel et les usages de `FScenoFixtureTypeRow`.
2. Ajouter les champs nécessaires avec valeurs par défaut sûres.
3. Mettre à jour la base de données et les requêtes.
4. Mettre à jour l'UI du menu de placement pour afficher les métadonnées utiles.
5. Ajouter une vue détaillée de la fixture sélectionnée.
6. Ajouter des tests de sérialisation et de migration.
7. Documenter le schéma.

**Livrables**
- Modèle de données enrichi.
- Migration de données.
- Tests de compatibilité.

**Critères d'acceptation**
- Les anciennes données se chargent sans erreur.
- Les nouvelles métadonnées sont visibles et modifiables.
- Les tests de migration passent.

**Vérifications**
- Build éditeur.
- Build Game.
- Suite `Sceno`.
- Test manuel de chargement d'ancienne base.

**Risques**
- Migration de données mal gérée.
- Surcharge de l'UI si trop d'informations sont affichées.

---

### T4 — Gestion câbles et DMX

- **Valeur** : Très forte.
- **Effort** : L.
- **Statut** : LIVRÉ.
- **Pourquoi** : Les câbles et l'adressage DMX sont un point critique de préparation terrain. Un éditeur qui les gère évite des erreurs coûteuses.

**Périmètre**
- Modélisation des câbles entre fixtures.
- Longueur calculée ou saisie.
- Univers et adresses DMX.
- Détection de conflits d'adresses.
- Liste des câbles et filtres.

**Hors périmètre**
- Routage automatique complexe.
- Simulation électrique complète.
- Intégration avec consoles DMX externes.

**Travail détaillé**
1. Définir les structures de données pour les câbles et les ports.
2. Ajouter la création/suppression de câbles dans le viewport.
3. Calculer les longueurs à partir des positions.
4. Implémenter l'adressage DMX par fixture.
5. Détecter les chevauchements d'adresses.
6. Ajouter une vue liste des câbles avec tri et filtres.
7. Ajouter des tests sur les conflits DMX et les longueurs.

**Livrables**
- Modèle câble/DMX.
- UI d'édition et de liste.
- Tests métier.

**Critères d'acceptation**
- Un câble peut être créé entre deux fixtures.
- La longueur est affichée.
- Un conflit DMX est signalé.
- Les tests passent.

**Vérifications**
- Build éditeur.
- Build Game.
- Suite `Sceno`.
- Test manuel avec plusieurs fixtures connectées.

**Risques**
- Complexité de l'UI.
- Ambiguïté sur les types de câbles et connecteurs.

---

### T5 — Validation automatique de scène

- **Valeur** : Très forte.
- **Effort** : M à L.
- **Statut** : LIVRÉ.
- **Pourquoi** : La validation transforme l'éditeur en outil de prévention d'erreurs : collisions, charges, puissance, DMX, sécurité.

**Périmètre**
- Moteur de règles de validation.
- Détection de collisions 2D.
- Budgets de puissance.
- Conflits DMX.
- Alertes utilisateur non bloquantes au départ.

**Hors périmètre**
- Certification officielle de sécurité.
- Simulation physique avancée.
- Blocage automatique de toutes les actions.

**Travail détaillé**
1. Définir une interface `IScenoValidationRule`.
2. Implémenter des règles indépendantes et testables.
3. Ajouter un panneau de résultats de validation.
4. Permettre d'activer/désactiver certaines règles.
5. Ajouter des tests unitaires par règle.
6. Documenter les règles et leurs limites.

**Livrables**
- Moteur de validation.
- Règles initiales.
- Panneau de résultats.
- Tests.

**Critères d'acceptation**
- Une scène invalide produit des alertes compréhensibles.
- Les règles peuvent être exécutées sans modifier la scène.
- Les tests passent.

**Vérifications**
- Build éditeur.
- Build Game.
- Suite `Sceno`.
- Test manuel avec scènes valides et invalides.

**Risques**
- Faux positifs qui nuisent à l'adoption.
- Règles trop strictes ou trop laxistes.

---

## P2 — Interopérabilité et visualisation

### T6 — Export vers formats existants

- **Valeur** : Forte.
- **Effort** : M.
- **Statut** : LIVRÉ.
- **Pourquoi** : Les utilisateurs ont déjà des workflows. L'export permet d'intégrer ScenoSuite sans remplacer tous les outils existants.

**Périmètre**
- Export PDF de plan.
- Export CSV de liste de matériel.
- Export JSON de scène.
- Options d'export configurables.

**Hors périmètre**
- Export DWG/DXF complet au premier lot.
- Import bidirectionnel.
- Synchronisation cloud.

**Travail détaillé**
1. Définir les contrats d'export.
2. Implémenter l'export JSON comme format canonique.
3. Implémenter l'export CSV des fixtures.
4. Implémenter le rendu PDF basique.
5. Ajouter une UI d'export.
6. Ajouter des tests de sérialisation.

**Livrables**
- Exporteurs.
- UI d'export.
- Tests.

**Critères d'acceptation**
- Un fichier JSON exporté peut être relu par l'application.
- Le CSV contient les champs essentiels.
- Le PDF est lisible.

**Vérifications**
- Build éditeur.
- Build Game.
- Suite `Sceno`.
- Test manuel des fichiers générés.

**Risques**
- Format PDF dépendant de bibliothèques externes.
- Divergence entre données internes et exportées.

---

### T7 — Prévisualisation 3D

- **Valeur** : Forte.
- **Effort** : L.
- **Statut** : LIVRÉ.
- **Pourquoi** : Une vue 3D aide à valider l'aspect visuel, les masques et la lisibilité de la scène pour le client et l'équipe.

**Périmètre**
- Vue 3D simple à partir des données 2D.
- Placement des volumes de fixtures.
- Navigation caméra.
- Option d'affichage/masquage.

**Hors périmètre**
- Rendu photoréaliste.
- Simulation lumière complète.
- Édition complète en 3D.

**Travail détaillé**
1. Évaluer les capacités 3D disponibles dans UE pour ce plugin.
2. Définir un modèle de représentation 3D minimal.
3. Ajouter une vue ou panneau 3D.
4. Synchroniser les positions 2D avec la vue 3D.
5. Ajouter des contrôles caméra.
6. Mesurer l'impact performance.

**Livrables**
- Vue 3D minimale.
- Synchronisation 2D/3D.
- Mesures de performance.

**Critères d'acceptation**
- La vue 3D affiche les fixtures aux bonnes positions.
- La navigation est utilisable.
- La performance reste acceptable.

**Vérifications**
- Build éditeur.
- Build Game.
- Suite `Sceno`.
- Test manuel.

**Risques**
- Coût de développement élevé.
- Risque de dégrader la performance.

---

### T8 — Rigging, traverses et charges

- **Valeur** : Forte, mais spécialisée.
- **Effort** : L.
- **Statut** : LIVRÉ.
- **Pourquoi** : La sécurité structurelle est critique pour les concerts. Gérer les charges et points d'accroche réduit les risques.

**Périmètre**
- Modélisation de traverses et points d'accroche.
- Calcul de charge par point.
- Alertes de dépassement.
- Visualisation des charges.

**Hors périmètre**
- Certification ingénierie.
- Simulation structurelle avancée.
- Normes spécifiques à chaque pays.

**Travail détaillé**
1. Définir les structures de données pour les points d'accroche.
2. Calculer la charge répartie et ponctuelle.
3. Implémenter les alertes.
4. Ajouter une vue de charge.
5. Ajouter des tests de calcul.

**Livrables**
- Modèle de rigging.
- Calculs de charge.
- Alertes.
- Tests.

**Critères d'acceptation**
- Les charges sont calculées et affichées.
- Un dépassement déclenche une alerte.
- Les tests passent.

**Vérifications**
- Build éditeur.
- Build Game.
- Suite `Sceno`.
- Test manuel.

**Risques**
- Responsabilité légale si les calculs sont mal présentés.
- Complexité des normes.

---

### T9 — Modèles de salle et lieux

- **Valeur** : Moyenne à forte.
- **Effort** : M.
- **Statut** : LIVRÉ.
- **Pourquoi** : Des lieux prédéfinis accélèrent le démarrage et améliorent la fidélité des plans.

**Périmètre**
- Bibliothèque de salles types.
- Dimensions et obstacles.
- Zones techniques.
- Import de dimensions personnalisées.

**Hors périmètre**
- Modélisation architecturale complète.
- Import de plans CAO complexes.

**Travail détaillé**
1. Définir le format de données de salle.
2. Créer quelques modèles initiaux.
3. Ajouter la sélection de salle dans l'éditeur.
4. Afficher les limites et obstacles.
5. Ajouter des tests de chargement.

**Livrables**
- Format de salle.
- Modèles initiaux.
- UI de sélection.

**Critères d'acceptation**
- Une salle peut être sélectionnée et affichée.
- Les limites sont respectées par le viewport.
- Les tests passent.

**Vérifications**
- Build éditeur.
- Build Game.
- Suite `Sceno`.
- Test manuel.

**Risques**
- Données de salle inexactes.
- Maintenance de la bibliothèque.

---

## P2 — Collaboration et performance

### T10 — Versioning et snapshots

- **Valeur** : Moyenne à forte.
- **Effort** : M.
- **Statut** : LIVRÉ.
- **Pourquoi** : Les snapshots permettent d'itérer sans perdre de versions et de comparer des variantes de scène.

**Périmètre**
- Sauvegarde nommée.
- Liste des versions.
- Restauration.
- Comparaison simple.

**Hors périmètre**
- Collaboration temps réel.
- Fusion automatique de versions.

**Travail détaillé**
1. Définir le format de snapshot.
2. Ajouter la sauvegarde nommée.
3. Ajouter la liste et la restauration.
4. Ajouter une comparaison basique.
5. Ajouter des tests.

**Livrables**
- Système de snapshots.
- UI de gestion.
- Tests.

**Critères d'acceptation**
- Un snapshot peut être créé, listé et restauré.
- La restauration ne corrompt pas les données.
- Les tests passent.

**Vérifications**
- Build éditeur.
- Build Game.
- Suite `Sceno`.
- Test manuel.

**Risques**
- Gestion de fichiers et compatibilité.
- Confusion entre auto-save et snapshots.

---

### T11 — Collaboration multi-utilisateur

- **Valeur** : Forte pour les équipes, mais coûteuse.
- **Effort** : L.
- **Statut** : LIVRÉ.
- **Pourquoi** : Les équipes de spectacle travaillent à plusieurs. La collaboration réduit les allers-retours et les versions parallèles.

**Périmètre**
- Partage de scène.
- Présence utilisateur.
- Verrous ou édition concurrente contrôlée.
- Historique des modifications.

**Hors périmètre**
- Édition simultanée sans conflit avancé.
- Chat intégré.
- Gestion de permissions complexe.

**Travail détaillé**
1. Évaluer l'architecture réseau/backend nécessaire.
2. Définir le modèle de permissions.
3. Implémenter le partage.
4. Ajouter la présence.
5. Ajouter la gestion des conflits.
6. Tester avec plusieurs utilisateurs.

**Livrables**
- Partage.
- Présence.
- Gestion de conflits minimale.

**Critères d'acceptation**
- Deux utilisateurs peuvent ouvrir la même scène.
- Les modifications sont propagées.
- Les conflits sont détectés.

**Vérifications**
- Tests d'intégration.
- Test manuel multi-utilisateur.

**Risques**
- Complexité technique majeure.
- Coût d'infrastructure.

---

### T12 — Version 60 fps et profiling

- **Valeur** : Moyenne à forte selon l'usage.
- **Effort** : M.
- **Statut** : LIVRÉ.
- **Pourquoi** : L'utilisateur souhaite une version 60 fps. La valeur réelle dépend de la mesure et de l'identification du goulot d'étranglement.

**Périmètre**
- Profiling du viewport et du moteur.
- Optimisation ciblée.
- Variante 60 fps si justifiée.
- Documentation des compromis.

**Hors périmètre**
- Réécriture complète du moteur.
- Optimisation prématurée sans mesure.
- Test intensif sur le poste de l'utilisateur.

**Travail détaillé**
1. Mesurer le temps par frame avec outils UE.
2. Identifier les goulots réels.
3. Optimiser les chemins chauds.
4. Comparer 30 fps et 60 fps.
5. Documenter les résultats.

**Livrables**
- Rapport de profiling.
- Optimisations mesurées.
- Éventuelle variante 60 fps.

**Critères d'acceptation**
- Les mesures sont documentées.
- Une amélioration mesurable est obtenue.
- Aucune régression fonctionnelle.

**Vérifications**
- Build éditeur.
- Build Game.
- Suite `Sceno`.
- Mesures de performance.

**Risques**
- Optimisation sans gain réel.
- Complexité accrue.

---

## P3 — UX et qualité

### T13 — UX du menu de placement

- **Valeur** : Moyenne à forte.
- **Effort** : S à M.
- **Statut** : LIVRÉ.
- **Pourquoi** : Un menu mieux organisé améliore la productivité sans toucher au moteur.

**Périmètre**
- Recherche par nom.
- Filtres par fabricant/classe.
- Favoris.
- Affichage des métadonnées.
- Documentation des raccourcis.

**Hors périmètre**
- Éditeur de bibliothèque complet.
- Import de modèles 3D.

**Travail détaillé**
1. Ajouter un champ de recherche.
2. Ajouter des filtres.
3. Ajouter des favoris persistants.
4. Améliorer l'affichage des modèles.
5. Ajouter des tests UI si possible.

**Livrables**
- Menu amélioré.
- Favoris.
- Documentation.

**Critères d'acceptation**
- Un modèle peut être trouvé rapidement.
- Les favoris persistent.
- Les tests passent.

**Vérifications**
- Build éditeur.
- Build Game.
- Suite `Sceno`.
- Test manuel.

**Risques**
- Surcharge de l'interface.
- Persistance des favoris mal gérée.

---

### T14 — Tests automatisés de géométrie et interactions

- **Valeur** : Moyenne à forte.
- **Effort** : M.
- **Statut** : LIVRÉ.
- **Pourquoi** : Les tests protègent les régressions sur les fonctionnalités critiques de l'éditeur.

**Périmètre**
- Tests de sélection.
- Tests de rotation.
- Tests de duplication.
- Tests de snap.
- Tests de raccourcis clavier.

**Hors périmètre**
- Tests end-to-end complets.
- Tests de rendu visuel.

**Travail détaillé**
1. Identifier les fonctions testables.
2. Ajouter des tests unitaires.
3. Ajouter des tests d'intégration légers.
4. Intégrer dans la suite `Sceno`.

**Livrables**
- Nouveaux tests.
- Documentation des cas couverts.

**Critères d'acceptation**
- Les tests sont reproductibles.
- La suite reste verte.
- Les régressions sont détectées.

**Vérifications**
- Suite `Sceno`.
- Build éditeur.

**Risques**
- Tests fragiles.
- Couverture incomplète.

---

### T15 — Nouveaux usages terrain et conformité

- **Valeur** : Moyenne, mais différenciante.
- **Effort** : L.
- **Statut** : NON DÉMARRÉ.
- **Pourquoi** : Des fonctionnalités terrain peuvent différencier ScenoSuite des éditeurs classiques.

**Périmètre**
- Repérage par QR code.
- Mode hors ligne pour repérage sur site.
- Checklists de conformité.
- Étiquetage automatique des câbles.
- Suggestions de substitution de matériel.

**Hors périmètre**
- Application mobile complète.
- Plateforme cloud complète.

**Travail détaillé**
1. Identifier les besoins terrain prioritaires.
2. Définir des prototypes légers.
3. Évaluer la faisabilité technique.
4. Prioriser selon le retour utilisateur.

**Livrables**
- Liste priorisée de fonctionnalités terrain.
- Prototypes si pertinents.

**Note de cadrage** : la liste priorisée (valeur, effort, faisabilité, risques) est dans
[`Docs/FieldUsages.md`](Docs/FieldUsages.md). C'est une entrée d'évaluation, pas un prototype :
le statut de T15 reste `NON DÉMARRÉ` tant qu'aucun prototype n'est construit.

**Critères d'acceptation**
- Les idées sont évaluées et priorisées.
- Les risques sont documentés.

**Vérifications**
- Revue produit.
- Tests utilisateur si possible.

**Risques**
- Dispersion du produit.
- Coût élevé pour un usage niche.

---

## Ordre recommandé de mise en œuvre

1. T1 — Undo/redo.
2. T2 — Grille, snap et alignement.
3. T3 — Métadonnées fixtures.
4. T5 — Validation automatique.
5. T4 — Câbles et DMX.
6. T6 — Export.
7. T13 — UX menu.
8. T14 — Tests.
9. T7 — 3D.
10. T9 — Salles.
11. T10 — Snapshots.
12. T8 — Rigging.
13. T12 — 60 fps.
14. T11 — Collaboration.
15. T15 — Usages terrain.

## Notes

- T1 à T14 sont livrées ; T15 est la seule tâche non démarrée.
- Chaque tâche doit être validée par build éditeur, build Game et suite `Sceno` au minimum.
- Les tâches touchant aux données doivent inclure une stratégie de migration et de compatibilité.
- Les tâches touchant à la sécurité doivent être présentées comme aides à la décision, pas comme certification.