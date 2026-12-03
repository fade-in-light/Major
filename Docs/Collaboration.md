# Collaboration multi-utilisateur — T11

Étape **T11** de [`App2.md`](../App2.md). Plusieurs personnes peuvent ouvrir la même scène :
la base du projet porte la présence, les verrous et le journal des modifications. Aucun
serveur n’est nécessaire — un dossier partagé, une archive `.sceno` ou un snapshot suffisent
à diffuser la scène, et les collisions sont détectées à l’écriture.

---

## 1. Modèle

Quatre tables, ajoutées par la migration `012_add_collaboration.sql` :

| Table | Rôle |
|---|---|
| `collab_peer` | une ligne par personne connectée : nom, session, couleur, dernier battement |
| `collab_lock` | un verrou consultatif par entité, avec bail (`expires_at`) |
| `collab_change` | journal des modifications : pair, entité, opération, révision de base, état |
| `collab_conflict` | modifications refusées : révision de base, révision courante, résolution |

Les entités supportées sont `fixture`, `layer`, `cable`, `circuit` et `type`. La révision
provient des colonnes `revision` existantes (migration `003_add_revision.sql`).

## 2. Présence

- **Rejoindre** enregistre un pair (`ScenoCollaboration::JoinPeer`). Un pair actif du même
  nom est réutilisé : rouvrir l’éditeur ne crée pas de doublon.
- Un pair est **actif** s’il a battu il y a moins de 90 s (`PresenceTimeoutSeconds`).
- **Quitter** libère ses verrous puis supprime sa ligne (`LeavePeer`) ; la fermeture de la
  fenêtre fait de même.
- `PrunePeers` supprime les pairs périmés et leurs verrous : un poste fermé brutalement ne
  bloque rien durablement.

## 3. Verrous

`AcquireLock` prend ou renouvelle le verrou d’une entité pour un pair, avec un bail
(600 s par défaut) :

- un verrou détenu par un autre pair et encore valide renvoie `Locked` ;
- un bail échu est repris sans négociation ;
- un verrou d’autrui bloque aussi `RecordChange` (`Locked`) ;
- seul le détenteur libère (`ReleaseLock` renvoie `Denied` sinon) ;
- `ReleaseExpiredLocks` purge les baux échus.

Le verrou est **consultatif** : il protège les postes qui passent par cette API, pas un outil
tiers qui écrirait directement dans la base.

## 4. Journal et conflits

`RecordChange` journalise une modification avec la révision sur laquelle le pair a travaillé
(`base_revision`) :

- si `base_revision` égale la révision courante, l’entrée est **en attente** et applicable ;
- sinon, l’entrée est marquée **conflit** et une ligne `collab_conflict` porte les deux
  révisions. Rien n’est écrit dans la scène.

`ApplyChange` applique une entrée acceptée. Seuls les **déplacements de fixtures** portent une
charge utile appliquée (`format: sceno.collab.fixture`, position et rotation), et l’écriture
utilise le verrou optimiste `revision = base_revision` : si la ligne a avancé entre-temps, un
conflit est enregistré et la fixture reste intacte. Les autres types sont journalisés puis
marqués appliqués, la résolution restant manuelle.

Un conflit se traite par `ResolveConflict` : la résolution est enregistrée, le conflit sort de
la liste ouverte et reste consultable dans l’historique. Aucune entité n’est modifiée par la
résolution.

## 5. Interface

L’onglet **Équipe** affiche :

- un champ de nom, **Rejoindre** et **Quitter** ;
- les pairs actifs, avec l’heure du dernier battement et la mention « vous » ;
- les verrous en cours, avec leur détenteur ;
- les dix dernières entrées du journal, avec leur état ;
- les conflits ouverts, avec un bouton **Résoudre** (version locale conservée).

La fenêtre se déclare présente à l’ouverture de la session et quitte la scène à sa fermeture.

## 6. Vérifications

| Contrôle | Résultat |
|---|---|
| Build éditeur | exit 0 |
| Build Game | exit 0 |
| `Sceno.Collab.PresenceLocks` | deux pairs, réutilisation du même nom, refus d’un projet inconnu, verrou refusé puis renouvelé, journalisation bloquée sous verrou, reprise après bail échu, sortie qui libère les verrous, purge de présence |
| `Sceno.Collab.Changes` | déplacement accepté puis appliqué, journal incrémental, conflit sur révision périmée sans écrasement, conflit résolu, nouvelle modification acceptée depuis la révision courante, types d’entité et pairs inconnus refusés |
| Suite `Sceno` | **189 tests**, 0 échec |

## 7. Limites

- **Pas de temps réel** : la présence et le journal sont lus à l’ouverture de l’onglet ou au
  rafraîchissement ; il n’y a ni websocket ni notification poussée.
- **Application partielle** : seuls les déplacements de fixtures sont appliqués ; les autres
  modifications sont journalisées et traitées manuellement.
- **Pas de permissions** : tout pair de la base peut verrouiller et journaliser ; il n’y a ni
  rôles ni droits par entité.
- **Portée par projet** : deux projets différents dans la même base ne partagent pas leur
  présence.
- **Pas de fusion automatique** : un conflit est signalé, jamais résolu automatiquement.
- **Pas de test visuel** : l’onglet Équipe n’a pas été contrôlé à l’écran ; les tests couvrent
  la base, les verrous, le journal et les conflits.
