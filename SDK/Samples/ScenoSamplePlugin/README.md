# ScenoSamplePlugin — exemple complet

Plugin Runtime minimal qui prouve le contrat `IScenoExtension` : fabrique enregistrée
au chargement, service publié à l'activation, services retirés à la désactivation.

## Construire et exécuter

1. Copier ce dossier dans `<Projet>/Plugins/ScenoSamplePlugin`.
2. Compiler l'éditeur (`Build.bat ScenoSuiteEditor Win64 Development -Project="...\ScenoSuite.uproject"`).
3. Lancer l'éditeur : le module est découvert mais **non chargé** (`ExplicitlyLoaded: true`).
4. Charger l'extension depuis du code C++ (ou le nœud Blueprint
   `Load Sceno Extension` de `UScenoCoreBlueprintLibrary`) :

```cpp
#include "FScenoExtensionManager.h"

FString Error;
FScenoExtensionManager& Manager = FScenoExtensionManager::Get();
Manager.Initialize(&Error);
Manager.LoadExtension(TEXT("ScenoSamplePlugin"), &Error);
Manager.UnloadExtension(TEXT("ScenoSamplePlugin"), &Error);
```

La sortie doit contenir `Extension active : Bonjour depuis ScenoSamplePlugin, Sceno !`
et `Extension desactivee.` — sans redémarrage. Le test automation
`Sceno.Core.Extension.HotLoadUnload` montre le cycle complet ; `Sceno.Market.Install.HotLoad`
installe puis active un paquet signé de la même façon.

## Adapter à votre plugin

- Remplacer `ScenoSamplePlugin` partout (dossier, `.uplugin`, module, classe, API macro).
- Garder `GetExtensionId()` égal au nom du plugin : c'est la convention du noyau.
- Enregistrer la fabrique dans `StartupModule()` et la retirer dans `ShutdownModule()`.
- Ne jamais conserver un pointeur vers un service d'un autre module après `OnDeactivate()`.
- Déclarer les dépendances réelles dans `GetDependencies()` et dans le champ `Plugins` du `.uplugin`.

## Empaqueter pour le Marketplace

```bash
python Marketplace/server/sign_manifest.py package \
  --plugin-dir SDK/Samples/ScenoSamplePlugin \
  --private-key private.pem \
  --id com.example.sample --name "Sceno Sample Plugin" \
  --version 1.0.0 --min-sdk 1.0.0 --author "Votre studio" \
  --permissions filesystem.project \
  --out dist --json
```

L'archive produite doit être **non compressée** (ZIP_STORED) : le lecteur d'archives
du client ne décompresse pas. Le manifeste, la signature Ed25519 et le hash SHA-256
sont générés ensemble ; ne jamais modifier l'archive après signature.
