# Étape 09 — Protocol Abstraction Layer (API drivers E/S)

**Phase 3 — Stack réseau E/S & Tracking** · UE 5.5 · Windows

## 1. Livrables

| Fichier | Rôle |
|---|---|
| `Plugins/ScenoCore/Source/ScenoCore/Public/Protocol/IScenoProtocolDriver.h` | Contrat versionné + `EScenoDriverState`, `FScenoCapability`, `FScenoDriverConfig`, `FScenoMessage` |
| `Plugins/ScenoCore/Source/ScenoCore/Public/Protocol/ScenoProtocolRegistry.h` (+ `.cpp`) | `FScenoProtocolRegistryCore` (logique testable) + `UScenoProtocolRegistry` (sous-système) + fabriques de plugins |
| `Plugins/ScenoCore/Source/ScenoCore/Public/Protocol/OscDriver.h` + `Private/Protocol/OscDriver.cpp` | Parseur OSC 1.0 et driver de référence |
| `Plugins/ScenoCore/Source/ScenoCore/Public/Protocol/CitpDriver.h` + `Private/Protocol/CitpDriver.cpp` | Parseur CITP/MSEX et driver de découverte |
| `Plugins/ScenoCore/Source/ScenoCore/Private/Protocol/ScenoProtocolProbe.cpp` | `Sceno.ProtocolStatus`, `Sceno.MeasureOsc`, `Sceno.CitpSelfTest` |
| `Plugins/ScenoCore/Source/ScenoCore/Private/Tests/ScenoProtocolTests.cpp` | 10 tests automation |
| `Plugins/ScenoProtocolExample/*` | Plugin de démonstration (driver `EXAMPLE.LOOPBACK`) |

## 2. Contrat `IScenoProtocolDriver`

Interface **C++ pure** (et non `UINTERFACE`) : elle doit pouvoir être détenue en `TSharedPtr` et
déchargée avec le module du plugin qui la fournit, ce qu'une interface `UObject` ne garantit pas
à travers une frontière de DLL.

```cpp
class IScenoProtocolDriver
{
public:
    static constexpr int32 ApiVersion = 1;             // version d'API : un driver incompatible est refusé
    virtual int32 GetApiVersion() const;
    virtual FName GetProtocolId() const = 0;           // "OSC", "CITP", "LASER-XYZ"
    virtual FString GetVersion() const = 0;
    virtual TArray<FScenoCapability> GetCapabilities() const = 0;
    virtual bool Start(const FScenoDriverConfig& Config, FString& OutError) = 0;
    virtual void Stop() = 0;
    virtual bool IsRunning() const = 0;
    virtual EScenoDriverState GetState() const = 0;
    virtual void Send(const FScenoMessage& Message) = 0;
    virtual FScenoProtocolMessageEvent& OnMessage() = 0;
    virtual void Tick(float DeltaSeconds);
};
```

`GetState()` suit `Created → Started → Stopped`, `Error` en cas d'échec. Chaque transition est
journalisée par le registre (`LogScenoProtocol`).

## 3. Registre et chargement des plugins

- `FScenoProtocolRegistryCore` : `RegisterDriver`, `UnregisterDriver`, `FindDriver`, `StartDriver`,
  `StopDriver`, `StopAll`, `GetCapabilities`, `GetCapabilitiesOf`, `GetState`.
  Refuse un driver nul, un `ProtocolId` vide ou déjà pris, et une API incompatible.
- `UScenoProtocolRegistry` (sous-système de `UGameInstance`) instancie au démarrage les fabriques
  enregistrées par les modules de plugins (`ScenoProtocols::RegisterFactory`) puis peut les
  démarrer (`StartAll`, `LoadPluginDrivers`).
- Un driver qui échoue au démarrage passe en `Error` ; les autres continuent (test
  `Sceno.Protocol.Registry.Isolation`).

## 4. Driver OSC

- Parseur OSC 1.0 : messages (`adresse`, typetag, arguments `i`/`f`/`s`/`T`/`F`) et bundles
  (`#bundle` + timetag + taille + élément, profondeur max 4).
- Rejet strict : taille incohérente, chaîne sans terminateur, type non géré (`d`, blob, MIDI),
  paquet > 4 096 octets. Aucune exception, aucun dépassement.
- Table de mapping adresse OSC → attribut interne (`AddMapping`, ou clé `map` de `FScenoDriverConfig::Extra`
  au format `adresse=attribut;...`).
- **Encodage des chaînes** : les adresses OSC et les noms de pairs CITP sont décodés
  octet par octet en **ASCII / Latin-1**. L'UTF-8 n'est pas interprété : une adresse OSC ou un nom
  de serveur accentué sera restitué en caractères Latin-1, pas en Unicode. Les chaînes émises
  (adresses OSC construites, noms envoyés dans `PInf`) restent en UTF-8 côté encodage.
- Envoi (feedback) sur le même socket ; socket UDP 9 000 par défaut, `SO_RCVBUF` 512 Ko.
- Les messages sont diffusés **depuis le thread de réception** : la latence mesurée
  (réception → dispatch) ne dépend pas de la cadence d'image.

## 5. Driver CITP

- En-tête CITP : `CITP` + version (2) + type (4) + taille (2, LE) + cookie (2) = 14 octets.
- `PInf` / `PLoc` : LayerId (2, LE) + nom du pair terminé par 0 → liste de serveurs média.
- Découverte : `PInf` émis en broadcast (ou multicast `224.0.0.180`) au démarrage, port 4 809,
  abonnement multicast si `bMulticast`.
- Capacité annoncée : **`media.discovery` uniquement**. Les couches (`LstM`/`SLst`) et les
  thumbnails (`FPTC`) ne sont pas encore parses : ils ne sont donc pas annoncés. Les charges
  reçues sont transmises telles quelles au pipeline vidéo de l'étape 10.
- **Limite assumée** : sous-ensemble MSEX validé contre nos paquets de test, pas contre un serveur
  média commercial (champs optionnels non interprétés).

## 6. Plugin de démonstration

`Plugins/ScenoProtocolExample` (module Runtime, chargé par défaut) enregistre une fabrique dans
`StartupModule` et la retire dans `ShutdownModule` ; le driver `EXAMPLE.LOOPBACK` est ainsi créé
par le registre sans toucher au cœur. Il conserve le dernier message envoyé et le rediffuse
(bouclage en mémoire) pour vérifier le cycle de vie complet.

## 7. Résultats mesurés

### 7.1 Chargement du driver plugin

`Sceno.ProtocolStatus` dans une partie : le registre instancie la fabrique du plugin au démarrage.
Test `Sceno.Protocol.Plugin.Factory` : fabrique `EXAMPLE.LOOPBACK` présente, driver instancié,
version `1.0`, capacités non vides. **Actif sans redémarrage** (chargement au démarrage du module).

### 7.2 Message OSC — latence de dispatch

Banc : `UnrealEditor-Cmd.exe ScenoSuite.uproject /Engine/Maps/Entry -game -RenderOffscreen
-ExecCmds="Sceno.MeasureOsc 2000"` ; émission de 2 000 messages `/sceno/fixture/N/dimmer` sur la
boucle locale, port 9 300.

| Envoyés | Reçus | Rejetés | Perte | Latence dispatch (dernier) | **p99** |
|---|---|---|---|---|---|
| 1 751 | 1 751 | 0 | **0,000 %** | 0,006 ms | **0,012 ms** |

La fenêtre de mesure (`messages × 1 ms + 1 s`) a coupé l'émetteur après 1 751 messages : les
1 751 émis ont tous été reçus et décodés. Cible < 5 ms : **atteinte** (0,012 ms p99).
Log : `Saved/Logs/ScenoOscFix.log`.

### 7.3 Découverte CITP

`Sceno.CitpSelfTest` injecte un `PInf` synthétique et vérifie la découverte :
`serveurs=1`, `messages=1`, `capacites=1`, serveur `ScenoMediaTest` (couche 7, 127.0.0.1).
Log : `Saved/Logs/ScenoCitpFix.log`. Un vrai serveur média n'a pas été testé.

### 7.4 Tests automation

`Automation RunTests Sceno` : **35/35 `Result={Success}`, 0 échec** (`Saved/Logs/ScenoTestsFix.log`),
dont les 10 tests de cette étape :

| Test | Vérifie |
|---|---|
| `Sceno.Protocol.Osc.Parse` | message `/adresse ,f 0.75` décodé (adresse, typetag, valeur) ; message texte `,s` |
| `Sceno.Protocol.Osc.Bundle` | bundle ouvert, message interne retrouvé |
| `Sceno.Protocol.Osc.RejectInvalid` | troncature, paquet non-OSC, type non géré, paquet vide rejetés |
| `Sceno.Protocol.Osc.Mapping` | table adresse → attribut, état initial `Created`, 2 capacités |
| `Sceno.Protocol.Citp.Parse` | en-tête, type `PInf`, couche et nom de pair |
| `Sceno.Protocol.Citp.RejectInvalid` | magie invalide, message tronqué, taille annoncée incohérente |
| `Sceno.Protocol.Registry.DuplicateId` | doublon refusé avec message explicite, API incompatible, `ProtocolId` vide |
| `Sceno.Protocol.Registry.Lifecycle` | inscription → démarrage → arrêt → retrait, config transmise, capacités |
| `Sceno.Protocol.Registry.Isolation` | driver en échec isolé, l'autre démarre quand même |
| `Sceno.Protocol.Plugin.Factory` | fabrique du plugin enregistrée et driver instancié |

## 8. Non fait / non vérifié

| Point | État |
|---|---|
| Serveur média CITP réel (MSEX complet, thumbnails `FPTC`) | non testé : auto-test avec paquet synthétique, champs optionnels non interprétés |
| Signature des plugins | non implémentée (prévue étape 17) |
| Sandbox d'accès fichier pour drivers tiers | non implémenté : les drivers ne reçoivent que `FScenoDriverConfig` et n'ont pas d'API fichier |
| Heartbeat / timeout par driver | non implémenté (`Tick` existe dans le contrat, aucun driver ne s'en sert encore) |
| Persistance de `FScenoDriverConfig` en base | non fait (dépend de l'étape 11) ; la config est fournie à `Start` |
| Drivers laser/vidéo constructeur | non écrits : le contrat est en place, seuls OSC, CITP et le bouclage d'exemple existent |
