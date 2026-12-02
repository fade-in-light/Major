# Étape 17 — Finalisation du SDK et du Marketplace

## 1. Livrables

| Fichier | Lignes | Rôle |
|---|---:|---|
| `Plugins/ScenoMarket/Source/ScenoMarket/Public/Market/ScenoMarketTypes.h` | 183 | SemVer, permissions, manifeste, catalogue |
| `Plugins/ScenoMarket/Source/ScenoMarket/Public/Market/ScenoCrypto.h` | 45 | SHA-256 et Ed25519 via OpenSSL |
| `Plugins/ScenoMarket/Source/ScenoMarket/Public/Market/ScenoPluginInstaller.h` | 120 | Installation, activation, désinstallation |
| `Plugins/ScenoMarket/Source/ScenoMarket/Private/Market/PluginInstaller.cpp` | 607 | Vérification, extraction ZIP, audit, permissions |
| `Plugins/ScenoMarket/Source/ScenoMarket/Private/Market/ScenoCrypto.cpp` | 224 | EVP SHA-256, Ed25519, base64 |
| `Plugins/ScenoMarket/Source/ScenoMarket/Private/Market/ScenoMarketTypes.cpp` | 461 | Parsing, validation, payload signé stable |
| `Marketplace/manifest.schema.json` | 86 | Schéma JSON du manifeste v1 |
| `Marketplace/server/sign_manifest.py` | 331 | Packaging ZIP_STORED, signature, vérification |
| `Marketplace/server/marketplace_server.py` | 1 179 | Portail HTTP : auth, upload, revue, publication, catalogue, révocation |
| `Marketplace/server/test_marketplace.py` | 367 | 9 tests HTTP |
| `Marketplace/demo/build_demo.ps1` | 32 | Compilation reproductible du plugin de démonstration |
| `Marketplace/demo/package_demo.py` | 70 | Clé de démo, archive et manifeste signés |
| `Marketplace/demo/e2e_demo.py` | 229 | Upload → revue → publication → téléchargement → installation |
| `Marketplace/demo/README.md` | 57 | Procédure de reproduction |
| `Docs/API/*.md` | 10 guides | Référence générée + GettingStarted, Lifecycle, Shaders, Protocols, DataModel, Marketplace, BestPractices |
| `SDK/` | 98 fichiers | 59 en-têtes publics, 3 samples, template, docs, CHANGELOG, `BuildSdk.ps1` |

## 2. Definition of Done

| Critère | État | Preuve mesurée |
|---|---|---|
| Documentation API complète | Fait | `Docs/API/Reference.md` : 433 méthodes, 59 en-têtes ; 10 guides Markdown |
| SDK packagé | Fait | `SDK/BuildSdk.ps1` : `EXIT=0`, 59 en-têtes, `sdk.json`, `SDK/Docs/API` |
| Manifeste signé Ed25519 | Fait | Vecteur RFC 8032 et SHA-256 `abc` validés ; signature altérée refusée |
| Portail Marketplace | Fait | `test_marketplace.py` : **9/9**, 1,644 s |
| Plugin de démonstration installé et exécuté depuis le portail | Fait | `e2e_demo.py` : upload, revue, publication, téléchargement, `hotload=PASS` |

## 3. Validation mesurée

### 3.1 Campagne automation complète

Commande exécutée avec les trois variables `SCENO_MARKET_DEMO_*` pointant sur le paquet
signé final :

```text
Automation RunTests Sceno
Automation Test Queue Empty 97 tests performed.
```

| Mesure | Valeur |
|---|---:|
| Tests exécutés | **97** |
| Succès | **97** |
| Échecs | **0** |
| Dont `Sceno.Market.Install.HotLoad` | **Succès, non ignoré** |

Journal : `Saved/Logs/ScenoFullStep17Final.log`. Le test a réellement chargé
`LogScenoMarketDemo: Module charge depuis le paquet installe.` puis
`ScenoMarketDemo actif sans redemarrage`, avant désinstallation.

### 3.2 Bout en bout depuis le portail

`python Marketplace/demo/e2e_demo.py` :

| Étape | Résultat |
|---|---|
| Upload développeur | HTTP 200 |
| Revue + publication | HTTP 200 |
| Catalogue | 1 paquet `com.sceno.demo` `1.0.0` |
| Téléchargement | HTTP 200, `application/zip`, hash identique au manifeste |
| Installation à chaud | `Test Completed. Result={Success} Name={HotLoad}` |
| Nettoyage | aucun `Plugins/ScenoMarketDemo` restant |

Archive : **67 441 octets**, SHA-256
`sha256:152f5b0f7087f93c0ff9c4cd5f4287ccd6f2e1e992c574de21227a34c25f1991`.
Journal : `Saved/Logs/ScenoMarketE2E.log`.

### 3.3 Compilations

| Cible | Résultat |
|---|---|
| `ScenoSuiteEditor Win64 Development` | `BUILD=0` |
| `ScenoMarketDemo` | DLL 62 464 octets, chargée à chaud puis déchargée |
| `ScenoSamplePlugin` (copie temporaire dans `Plugins/`) | `BUILD=0`, DLL 63 488 octets |
| `BlankPlugin` (template, copie temporaire) | `BUILD=0`, DLL 55 808 octets |
| `SDK/BuildSdk.ps1` | `EXIT=0`, 59 en-têtes |

Les copies temporaires de `ScenoSamplePlugin` et `BlankPlugin` ont été supprimées après
compilation ; le projet final ne contient ni ces plugins ni le plugin de démonstration
dans `Plugins/`.

## 4. Sécurité et limites

- **Signature** : Ed25519 sur un payload texte stable `ScenoMarketManifest/1`, jamais sur
  un JSON re-canonicalisé. Le hash SHA-256 porte sur l'archive ZIP non compressée.
- **Permissions** : `FScenoPluginPermissionGuard` est une **barrière applicative**, pas un
  sandbox OS. Un plugin natif peut toujours appeler l'API système directement.
- **Scan antivirus** : le portail effectue un **scan structurel** (chemins, types de
  fichiers, tailles, binaires à auditer), pas une analyse antivirus. La revue manuelle
  reste obligatoire.
- **Mode permissif** : non implémenté ; seul le mode strict est livré.
- **Doxygen** : absent de la machine (`doxygen: command not found`). La référence Markdown
  est générée par `Tools/generate_reference.py` ; la sortie HTML Doxygen n'est pas produite.
- **Interface client** : le portail est HTTP et l'installation est l'API C++. Aucune UI
  Slate de navigation Marketplace n'est livrée.
- **Clé privée de démonstration** : stockée localement dans `Saved/ScenoMarketDemo/keys/`,
  hors archive et hors SDK ; elle ne doit pas être publiée.
- **Binaire de démonstration** : compilé avec UE 5.5 sur cette machine ; il doit être
  recompilé si le moteur ou le projet change.

## 5. Reproduction

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File Marketplace/demo/build_demo.ps1
```

```bash
python Marketplace/demo/package_demo.py
python Marketplace/server/test_marketplace.py
python Marketplace/demo/e2e_demo.py
```

Le test C++ seul s'exécute avec `SCENO_MARKET_DEMO_ARCHIVE`,
`SCENO_MARKET_DEMO_MANIFEST` et `SCENO_MARKET_DEMO_PUBKEY` définies.
