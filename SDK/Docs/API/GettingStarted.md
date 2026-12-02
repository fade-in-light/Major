# Premier plugin Sceno en moins de 10 minutes

Ce guide construit, charge et signe le plugin d'exemple `ScenoSamplePlugin`.
Prérequis : UE 5.5, projet ScenoSuite compilé, Python 3 et OpenSSL 1.1.1+ dans le `PATH`.

## 1. Copier le template (1 min)

```bash
cp -R SDK/Samples/ScenoSamplePlugin "<Projet>/Plugins/ScenoSamplePlugin"
```

Le plugin est volontairement `ExplicitlyLoaded: true` : il est découvert mais son module
n'est chargé que lorsque Sceno le demande.

## 2. Compiler (3–5 min)

```bat
"C:\Program Files\Epic Games\UE_5.5\Engine\Build\BatchFiles\Build.bat" ^
  ScenoSuiteEditor Win64 Development ^
  -Project="<Projet>\ScenoSuite.uproject" -WaitMutex -NoHotReloadFromIDE
```

La compilation doit produire `UnrealEditor-ScenoSamplePlugin.dll` sous
`Plugins/ScenoSamplePlugin/Binaries/Win64/`.

## 3. Charger à chaud (1 min)

Le noyau découvre les plugins `Sceno*` au `OnPostEngineInit`. Pour charger explicitement
l'extension depuis du code (éditeur ou jeu) :

```cpp
#include "FScenoExtensionManager.h"

FString Error;
FScenoExtensionManager& Manager = FScenoExtensionManager::Get();
Manager.Initialize(&Error);

if (!Manager.LoadExtension(TEXT("ScenoSamplePlugin"), &Error))
{
    UE_LOG(LogTemp, Error, TEXT("Chargement refuse : %s"), *Error);
}
```

Le service `ScenoSampleGreeting` est alors présent dans
`Manager.GetServiceRegistry()`. Pour décharger :

```cpp
Manager.UnloadExtension(TEXT("ScenoSamplePlugin"), &Error);
```

Le test automation `Sceno.Core.Extension.HotLoadUnload` montre le cycle complet. Le
test `Sceno.Market.Install.HotLoad` installe puis active un paquet signé sans redémarrer
(il s'exécute lorsque les variables `SCENO_MARKET_DEMO_*` sont définies).

## 4. Signer le paquet (1 min)

```bash
openssl genpkey -algorithm ED25519 -out private.pem
python Marketplace/server/sign_manifest.py package \
  --plugin-dir SDK/Samples/ScenoSamplePlugin \
  --private-key private.pem \
  --id com.example.sample \
  --name "Sceno Sample Plugin" \
  --version 1.0.0 --min-sdk 1.0.0 \
  --author "Votre studio" \
  --permissions filesystem.project \
  --out dist --json
```

Sortie : `dist/com.example.sample-1.0.0.zip` (ZIP **non compressé**), son manifeste
`.manifest.json` et la clé publique `.public.pem`. Conserver `private.pem` hors du dépôt.

## 5. Installer côté client (1 min)

```cpp
#include "Market/ScenoPluginInstaller.h"
#include "Misc/FileHelper.h"

FString ManifestJson;
FFileHelper::LoadFileToString(ManifestJson, *ManifestPath);

FScenoInstallOptions Options;
Options.InstallRoot = FScenoPluginInstaller::GetDefaultInstallRoot();
Options.TrustedPublicKey = TrustedKeyBytes; // 32 octets Ed25519, JAMAIS la cle privee
Options.bAllowUpgrade = false;

const FScenoInstallResult Result = FScenoPluginInstaller::InstallArchive(
    *ArchivePath, ManifestJson, Options);

if (!Result.bSuccess)
{
    UE_LOG(LogTemp, Error, TEXT("Installation refusee (%d) : %s"),
        static_cast<int32>(Result.Error), *Result.ErrorMessage);
}
```

`VerifyPackage()` effectue les mêmes contrôles sans écrire. `ActivateInstalledPlugin()`
monte le plugin après installation ; `Uninstall()` le retire. Les chemins absolus de
l'exemple sont à remplacer par ceux de votre projet.

L'installeur vérifie la signature Ed25519, le hash SHA-256, la version SDK, les
permissions, extrait l'archive et écrit `market.json`. `ActivateInstalledPlugin()`
monte ensuite le module et active l'extension sans redémarrage. Une permission
inconnue, un chemin `..`, une signature invalide ou un `minSdk` supérieur au SDK
installé sont refusés avant toute écriture.

## Dépannage

| Symptôme | Cause probable |
|---|---|
| `plugin introuvable` | module non compilé ou plugin hors de `Plugins/` |
| `signature Ed25519 invalide` | archive modifiée après signature, ou mauvaise clé publique |
| `hash different` | archive réempaquetée (les horodatages ZIP changent le hash) |
| `SDK x.y.z requis` | `minSdk` supérieur à la version du client |
| `permissions inconnues` | permission hors liste du schéma |
| `archive compressee` | utiliser `ZIP_STORED` (défaut de `sign_manifest.py`) |
