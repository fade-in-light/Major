# Changelog — SDK ScenoSuite

Le format suit [Keep a Changelog](https://keepachangelog.com/fr/1.1.0/) et le
versionnement sémantique `MAJOR.MINOR.PATCH`.

## [1.0.0] — 2026-11-30

Première version publique du SDK, alignée sur UE 5.5 et l'API d'extension v1.

### Ajouté

- En-têtes publics de `ScenoCore`, `ScenoRender`, `ScenoData` et `ScenoMarket`.
- Exemples : `ScenoSamplePlugin`, `ProtocolDriver`, `ShaderEffect`.
- Template `BlankPlugin`.
- Guides : démarrage, cycle de vie, shaders, protocoles, modèle de données,
  Marketplace, bonnes pratiques, référence générée.
- `BuildSdk.ps1` : assemblage reproductible du dossier `SDK`.
- Manifeste Marketplace signé Ed25519, schéma JSON, outil de packaging et portail
  d'upload/revue/publication.
- `FScenoPluginInstaller` : vérification, installation, activation à chaud,
  désinstallation, permissions et audit.

### Limites connues

- Le mode permissif (plugins non signés) n'est pas implémenté : mode strict uniquement.
- `FScenoPluginPermissionGuard` est une barrière applicative, pas un sandbox OS.
- Le scan du portail est structurel, pas un moteur antivirus ; la revue humaine reste
  obligatoire.
- La référence HTML Doxygen n'est pas générée sur cette machine (Doxygen absent) ;
  `Reference.md` est produite par l'analyseur fourni.
- Les archives de plugins doivent être non compressées (contrainte du lecteur ZIP UE).
