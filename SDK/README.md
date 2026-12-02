# SDK ScenoSuite 1.0.0

SDK développeur pour écrire des extensions, drivers E/S, shaders et plugins de données
pour ScenoSuite (UE 5.5).

## Contenu

| Dossier | Contenu |
|---|---|
| `Include/` | en-têtes publics de ScenoCore, ScenoRender, ScenoData, ScenoMarket |
| `Lib/` | note sur le linkage des modules (aucun binaire opaque) |
| `Samples/ScenoSamplePlugin/` | extension complète avec service et hot reload |
| `Samples/ProtocolDriver/` | driver E/S en boucle locale |
| `Samples/ShaderEffect/` | extension shader et matériau réactif |
| `Templates/BlankPlugin/` | squelette à renommer |
| `Docs/` | guides API et référence générée |
| `CHANGELOG.md` | historique et limites connues |
| `BuildSdk.ps1` | assemblage reproductible |

## Démarrage rapide

Lire `Docs/API/GettingStarted.md`, copier `Samples/ScenoSamplePlugin` dans
`<Projet>/Plugins/`, compiler, puis charger l'extension via
`FScenoExtensionManager::LoadExtension`.

## Reconstruire le SDK

```bat
powershell -NoProfile -ExecutionPolicy Bypass -File SDK\BuildSdk.ps1
powershell -NoProfile -ExecutionPolicy Bypass -File SDK\BuildSdk.ps1 -Archive
```

`Include/` et `Docs/` sont régénérés depuis les en-têtes du dépôt ; `Samples/` et
`Templates/` sont livrés tels quels. La version vient de `VERSION` (surchargable avec
`-Version`). `-Archive` produit `dist/ScenoSuite-SDK-<version>.zip`.

## Compatibilité

- UE 5.5, contrat `IScenoExtension` v1.
- Compatibilité garantie sur une mineure ; une rupture passe en 2.0.0.
- Un plugin déclare `minSdk` dans son manifeste ; le client refuse une version trop
  ancienne du SDK.

## Sécurité

Les plugins distribués sont signés Ed25519 et vérifiés par SHA-256. Le client applique
le mode strict (signature obligatoire), les permissions déclaratives et la révocation.
Ces mécanismes ne remplacent ni un audit humain ni un sandbox OS : voir
`Docs/API/Marketplace.md`.
