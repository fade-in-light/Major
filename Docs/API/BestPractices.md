# Bonnes pratiques

## Performance

- Un tick de plugin doit rester sous **0,1 ms** au repos ; mesurer avant d'annoncer un gain.
- Ne pas allouer par frame : réutiliser les `TArray` et les buffers.
- Les imports utilisent `InsertBatch` (une transaction, une requête préparée) plutôt
  qu'une écriture par entité.
- Les vues s'abonnent au canal précis (`Fixture.<id>`) plutôt qu'à `All`.
- Un shader ou un matériau coûteux se mesure avec `stat gpu`, pas à l'estime.

## Threading

- Le game thread ne bloque jamais sur un socket, un fichier ou un `join`.
- Un thread de réception publie des copies immuables ou passe par `AsyncTask`.
- Un service partagé est immuable ou protégé ; `FScenoServiceRegistry` protège sa table,
  pas les objets qu'elle contient.
- Décharger un module exige qu'aucun thread à lui ne soit encore actif.

## Sécurité

- Le Marketplace n'accepte que des manifestes **signés Ed25519** ; le mode permissif
  (`bAllowUnsigned`) n'est pas implémenté dans cette version.
- Une permission déclarée est une **barrière applicative**, pas un sandbox OS : elle
  bloque les appels passés par `FScenoPluginPermissionGuard`, pas un accès direct aux
  API moteur. La revue humaine reste obligatoire.
- Refuser les archives compressées, les chemins absolus, `..`, les liens et les tailles
  non bornées. L'installeur applique ces règles avant extraction.
- Ne jamais embarquer une clé privée dans un plugin ni dans le dépôt. La clé publique
  de confiance est fournie au client séparément.
- Journaliser installation, activation, refus et révocation dans
  `Saved/ScenoMarket/install.log`.

## Compatibilité

- Version sémantique `MAJOR.MINOR.PATCH` ; une mineure garantit la compatibilité.
- `minSdk` reflète l'API réellement utilisée, pas la version de l'éditeur.
- `GetApiVersion()` des interfaces (`IScenoProtocolDriver`, `IScenoShaderExtension`)
  doit correspondre à la version compilée.
- Tester sur une instance **vierge** : plugin seul, sans fichier résiduel.

## Qualité

- Un plugin = un module, un `.uplugin`, un README et un test automation.
- Pas de dépendance à `UnrealEd` pour un plugin Runtime destiné au jeu.
- Pas de logs par frame ; utiliser `Verbose` pour le diagnostic.
- Documenter les permissions demandées et leur justification dans la revue.

## Checklist avant publication

- [ ] Compilation `Development` et `Shipping` sans avertissement nouveau.
- [ ] Signature valide, hash vérifié, archive ZIP_STORED.
- [ ] `minSdk` correct, permissions minimales.
- [ ] Installation testée sur une instance vierge, activation sans redémarrage.
- [ ] Désinstallation propre (module déchargé, services retirés, dossier supprimé).
- [ ] Revue de sécurité, performance et qualité cochée.
