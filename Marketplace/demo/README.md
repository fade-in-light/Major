# ScenoMarketDemo — preuve d'installation depuis le Marketplace

Plugin Runtime compilé, empaqueté avec `ExplicitlyLoaded: true`, qui publie le service
`ScenoMarketDemo.Service` à l'activation. Il n'est **pas** dans `Plugins/` au démarrage :
le test l'installe depuis l'archive téléchargée, le monte à chaud, vérifie l'extension
active et le service, puis le désinstalle.

## 1. Compiler le plugin

```powershell
powershell -NoProfile -ExecutionPolicy Bypass -File Marketplace/demo/build_demo.ps1
```

Le script copie temporairement le plugin dans `Plugins/`, compile `ScenoSuiteEditor`, copie
`Binaries/` dans `Marketplace/demo/ScenoMarketDemo/`, puis retire la copie temporaire.
Le paquet livré a été compilé avec UE 5.5 ; recompiler après toute modification du code.

## 2. Empaqueter et signer

```bash
python Marketplace/demo/package_demo.py
```

La clé privée est créée dans `Saved/ScenoMarketDemo/keys/` et n'est jamais incluse dans
l'archive. La sortie est `Saved/ScenoMarketDemo/dist/com.sceno.demo-1.0.0.zip`
(ZIP_STORED), son manifeste signé et la clé publique.

## 3. Test de bout en bout

```bash
python Marketplace/demo/e2e_demo.py
```

Le script démarre un portail local, connecte le développeur, uploade l'archive, effectue
la revue et la publication, lit le catalogue, télécharge l'archive **par le portail**,
puis lance `Sceno.Market.Install.HotLoad` avec ces octets. Sortie attendue :

```text
catalogue=1 paquet(s), hash telecharge=<sha256 du manifeste>
unreal_exit=0 hotload=PASS
```

Le journal détaillé est `Saved/Logs/ScenoMarketE2E.log`. Aucun plugin ne reste dans
`Plugins/` après le test.

## 4. Test C++ seul

Le test `Sceno.Market.Install.HotLoad` est ignoré si les variables suivantes sont absentes :

```text
SCENO_MARKET_DEMO_ARCHIVE   archive ZIP signée
SCENO_MARKET_DEMO_MANIFEST  manifeste JSON
SCENO_MARKET_DEMO_PUBKEY    clé publique Ed25519 brute en base64 (32 octets)
```

Il vérifie l'extraction de `market.json`, du `.uplugin` et de la DLL, l'inactivité avant
montage, l'activation à chaud, la présence du service, puis la désinstallation complète.
