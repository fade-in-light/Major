# Base de données, change sets et projet

## Base SQLite

`FScenoDatabase` ouvre le fichier de projet en mode WAL et applique :

```text
journal_mode = WAL
synchronous  = NORMAL
foreign_keys = ON
busy_timeout = 5000 ms
```

À l'ouverture, les migrations manquantes sont appliquées. Une base plus récente que le
binaire est refusée avec un message explicite : aucune écriture sur un schéma inconnu.
`OpenAtVersion()` sert uniquement aux tests de migration.

```cpp
FScenoDatabase Database;
FString Error;
if (!Database.Open(ProjectDbPath, Error)) { /* journaliser Error */ }
```

`RunIntegrityCheck()` exécute `PRAGMA integrity_check`. `CreateSnapshot()` produit une
copie cohérente via `VACUUM INTO` sans fermer la connexion. `GetHandle()` est réservé
aux dossiers `Private/Repo` et `Private/Db` : un plugin ne doit pas émettre de SQL.

## Transactions

`FScenoTransaction` prend un verrou d'écriture immédiat (`BEGIN IMMEDIATE`). La
destruction sans `Commit()` annule. Une erreur de commit laisse un message dans
`GetError()`.

```cpp
FScenoTransaction Transaction(Database);
if (!Repo.UpdateOptimistic(Fixture, Revision) || !Transaction.Commit())
{
    // rollback automatique à la destruction
}
```

## Dépôts

Chaque agrégat possède un dépôt dans `Private/Repo` (project, layer, fixture, câble,
inventaire). Les listes sont bornées par projet ou par calque. Les écritures
concurrentes utilisent `UpdateOptimistic()` : `WHERE id = ? AND revision = ?` renvoie
`EScenoWriteResult::Conflict` si la révision a changé.

## Change sets

Toute modification visible passe par `FScenoChangeSet` :

```cpp
FScenoChangeSet ChangeSet = FScenoChangeSet::Make(
    EScenoChangeOrigin::Patch, EScenoEntityKind::Fixture, Revision);

ChangeSet.AddEntity(FixtureId, {
    FScenoFieldChange(TEXT("Universe"), TEXT("1"), TEXT("2")),
    FScenoFieldChange(TEXT("Address"), TEXT("10"), TEXT("11"))
});
Bus.Publish(ChangeSet);
```

Garanties de `FScenoChangeBus` :

- diffusion d'un change set complet, jamais partiel ;
- canaux `All` et `Fixture.<id>` / `Layer.<id>` pour un rafraîchissement ciblé ;
- un `TransactionId` déjà vu est ignoré (anti-boucle) ;
- compteurs `GetPublishedCount()`, `GetEchoSuppressedCount()`, `GetDeliveryCount()`.

Un undo publie `MakeInverse(EScenoChangeOrigin::UndoRedo)`, qui échange anciennes et
nouvelles valeurs.

## Fichier projet `.sceno`

`FScenoProjectFile` écrit une archive ZIP non compressée contenant `project.db`
(après checkpoint WAL) et `assets/<nom>`. `Load()` extrait, vérifie l'intégrité SQLite
et supprime le fichier extrait si l'archive est invalide.

## Règles pour un plugin

- Ne pas ouvrir la base directement : passer par les dépôts et `FScenoDatabase`.
- Publier un change set après une écriture réussie, dans la même transaction logique.
- Ne jamais conserver un `FScenoChangeSet` au-delà du callback : copier les champs utiles.
- Les valeurs de champs sont sérialisées en texte ; un plugin doit documenter leur format.
