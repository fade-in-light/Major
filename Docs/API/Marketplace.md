# Marketplace : signature, revue et installation

## Manifeste

Le schéma de référence est `Marketplace/manifest.schema.json`. Champs obligatoires :

| Champ | Contrainte |
|---|---|
| `id` | inverse-DNS minuscule, ex. `com.studio.laserpack` |
| `name` | 1–80 caractères |
| `version` | `MAJOR.MINOR.PATCH` |
| `minSdk` | version minimale du SDK |
| `author` | 1–120 caractères |
| `entry` | nom du `.uplugin` **à la racine**, sans `/` |
| `permissions` | au moins une permission connue |
| `signature` | `ed25519:<base64 64 octets>` |
| `hash` | `sha256:<64 hex>` de l'archive |

Permissions connues : `network.udp`, `network.tcp`, `filesystem.project`,
`filesystem.user`, `process.spawn`, `ui.panel`, `render.shader`, `protocol.raw`.

## Signature

La signature porte sur un payload texte stable, **pas** sur le JSON canonicalisé :

```text
ScenoMarketManifest/1
id:<id>
name:<name>
version:<version>
minSdk:<minSdk>
author:<author>
entry:<entry>
permissions:<perm1,perm2>
hash:<sha256:...>
```

`sign_manifest.py` et `PluginInstaller.cpp` construisent ce payload de façon identique.
Modifier un champ, l'ordre des permissions ou l'archive invalide la signature.

```bash
openssl genpkey -algorithm ED25519 -out private.pem
python Marketplace/server/sign_manifest.py package \
  --plugin-dir <plugin> --private-key private.pem \
  --id com.studio.laserpack --name "Laser Pack" \
  --version 1.2.0 --min-sdk 1.0.0 --author "Studio X" \
  --permissions network.udp,filesystem.project \
  --out dist
```

Sorties : archive ZIP **non compressée**, manifeste JSON, clé publique PEM et base64.
Le script vérifie sa propre signature avant de rendre la main.

## Portail

```bash
export SCENO_MARKET_DEV_PASSWORD='...'
export SCENO_MARKET_ADMIN_PASSWORD='...'
export SCENO_MARKET_SECRET='...'
python Marketplace/server/marketplace_server.py \
  --public-key dist/com.studio.laserpack-1.2.0.public.pem \
  --data Marketplace/data --host 127.0.0.1 --port 8080
```

Routes principales :

| Route | Rôle |
|---|---|
| `GET /` | catalogue public |
| `POST /login` | session développeur/relecteur (cookie HttpOnly, SameSite=Lax) |
| `GET /developer` | formulaire d'upload |
| `POST /developer/upload` | archive + manifeste, vérification immédiate |
| `GET /review` | file de revue (relecteur) |
| `POST /review/<id>/<version>` | décision + checklist |
| `POST /review/<id>/<version>/publish` | publication |
| `GET /api/catalog` | catalogue JSON |
| `GET /api/plugins/<id>/<version>/manifest` | manifeste signé |
| `GET /download/<id>/<version>` | archive signée |
| `POST /admin/revoke` | révocation par hash |
| `GET /api/revocations` | liste de révocation |

Toutes les mutations vérifient le jeton CSRF et l'origine (`Origin`/`Referer`) ;
une origine étrangère est refusée. Les mots de passe sont comparés en temps constant.

## Vérifications automatiques

1. forme du manifeste et permissions connues ;
2. SHA-256 de l'archive ;
3. signature Ed25519 avec la clé publique du portail ;
4. `minSdk` ≤ version SDK du portail ;
5. liste de révocation ;
6. structure ZIP : chemins relatifs sûrs, pas de `..`, pas de liens, tailles bornées.

Le « scan antivirus » est un **scan structurel** : il repère les binaires et scripts à
auditer, les noms suspects et les chemins dangereux. Ce n'est pas un moteur antivirus
et il ne prouve pas l'absence de code malveillant : la revue humaine est obligatoire.

## Côté client

`FScenoPluginInstaller` applique la même séquence, puis extrait dans un dossier
temporaire et déplace le répertoire de façon atomique. Il enregistre `market.json`,
les permissions et l'audit. `ActivateInstalledPlugin()` monte ensuite le module et
active l'extension sans redémarrage si le descripteur déclare `ExplicitlyLoaded` ;
`Uninstall()` décharge l'extension avant de supprimer le répertoire.

- Mode strict : signature obligatoire. Le mode permissif n'est pas implémenté.
- Une version révoquée est refusée à l'installation.
- `FScenoPluginPermissionGuard::HasPermission()` est une barrière applicative, pas un
  bac à sable OS.
