# Versioning et snapshots — T10

Étape **T10** de [`App2.md`](../App2.md). Un snapshot est une **version nommée de la scène**
d’un projet, enregistrée dans un fichier JSON. Il permet de revenir à un état antérieur, de
comparer deux états et de conserver des variantes sans créer de projet séparé.

---

## 1. Format

Un fichier `sceno.snapshot` version 1 contient :

| Champ | Contenu |
|---|---|
| `format`, `version` | `sceno.snapshot`, version 1 |
| `id` | identifiant unique du snapshot |
| `project_id` | projet auquel il appartient |
| `name` | nom donné par l’utilisateur |
| `created_at`, `created_at_iso` | date de création |
| `scene` | scène canonique `sceno.scene` : calques, types, fixtures, circuits et câbles |

L’écriture est atomique : un fichier temporaire est écrit puis renommé, afin qu’une
interruption ne remplace pas un snapshot valide par un JSON tronqué.

Emplacement :

```
Saved/ScenoSnapshots/<project_id>/<timestamp>-<id>.json
```

Le fichier reste lisible et diffusable : les blobs GDTF ne sont pas inclus. Lors d’une
restauration, le blob GDTF déjà présent dans la fiche du type est conservé ; il n’est pas
remplacé par une valeur vide.

## 2. Création, liste et comparaison

L’onglet **Versions** propose :

- un champ de nom et **Créer un snapshot** ;
- la liste des snapshots du projet, du plus récent au plus ancien, avec date, nombre de
  calques, de fixtures et de câbles ;
- **Restaurer**, **Comparer** et **Supprimer** pour chaque entrée.

La comparaison est volontairement simple :

- nombres de calques, types, fixtures, circuits et câbles ;
- calques ajoutés ou supprimés ;
- fixtures ajoutées ou supprimées ;
- position, rotation, type/mode, patch DMX et calque modifiés ;
- câbles ajoutés ou supprimés.

Elle compare le snapshot sélectionné à la scène **courante** du projet.

## 3. Restauration

La restauration remplace, pour le projet courant, les câbles, fixtures, circuits et calques
par ceux du snapshot, puis remet à jour le nom du projet. Elle ne restaure que les fiches de
types réellement référencées par les fixtures du snapshot : les autres types globaux ne sont
ni écrasés ni supprimés. Elle s’exécute dans une transaction SQLite `BEGIN IMMEDIATE` :

- une erreur de lecture, de validation ou d’écriture annule toute la transaction ;
- la scène courante reste alors intacte ;
- un snapshot appartenant à un autre projet est refusé ;
- les calques, fixtures, types, circuits et câbles du snapshot sont vérifiés avant toute
  suppression.

Après une restauration réussie, le cache de fixtures, les acteurs de la scène et le viewport
sont rechargés. Les acteurs dont la fixture n’existe plus sont détruits.

## 4. Vérifications

| Contrôle | Résultat |
|---|---|
| Build éditeur | exit 0 |
| Build Game | exit 0 |
| `Sceno.Snapshot.Versions` | création, liste, comparaison, restauration, refus d’un JSON corrompu, conservation du blob GDTF et préservation d’un type global non utilisé |
| `Sceno.Snapshot.RestoreRollback` | échec réel de clé primaire en fin de transaction, scène et projet voisin intacts après rollback |
| Suite `Sceno` | **191 tests**, 0 échec |

Le test enregistre une scène avec un calque, un type, un circuit, une fixture et un câble,
crée un premier snapshot, déplace la fixture et en ajoute une seconde, puis vérifie la
comparaison et restaure le premier état.

## 5. Limites

- **Scene uniquement** : les salles, le rigging, les accessoires, les groupes et les réglages
  de vue ne sont pas dans le snapshot.
- **Pas de fusion** : une restauration remplace la scène ; elle ne combine pas deux versions.
- **Pas d’auto-save** : les snapshots sont explicites et nommés ; l’enregistrement du projet
  reste une opération distincte.
- **Bibliothèque de types globale** : seuls les types référencés par les fixtures du snapshot
  sont restaurés ; les autres fiches globales ne sont ni modifiées ni supprimées.
- **Comparaison de surface** : elle ne produit pas de diff ligne à ligne des métadonnées ni
  des tables non prises en charge.
- **Suppression immédiate** : le bouton Supprimer enlève le fichier du snapshot, sans Corbeille
  interne.
- **Pas de test visuel** : l’onglet Versions et le rechargement du viewport n’ont pas été
  contrôlés à l’écran ; les tests couvrent le format, la transaction et les données.
