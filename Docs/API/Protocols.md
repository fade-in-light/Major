# Écrire un driver d'E/S (étape 09)

## Contrat

`IScenoProtocolDriver` est une interface C++ pure, versionnée (`ApiVersion = 1`).
Un driver tiers l'implémente, puis enregistre une fabrique :

```cpp
void FMyModule::StartupModule()
{
    ScenoProtocols::RegisterFactory(TEXT("MYSTUDIO.PROTO"), TEXT("MyPlugin"),
        []() -> TSharedPtr<IScenoProtocolDriver>
        {
            return MakeShared<FMyDriver>();
        });
}

void FMyModule::ShutdownModule()
{
    ScenoProtocols::UnregisterFactory(TEXT("MYSTUDIO.PROTO"));
}
```

Le sous-système `UScenoProtocolRegistry` instancie les fabriques des plugins chargés.
Un driver dont `GetApiVersion()` ne vaut pas 1 est refusé, comme un `ProtocolId` déjà
enregistré ou un pointeur nul.

## Cycle de vie

| Méthode | Attendu |
|---|---|
| `GetProtocolId()` | identifiant stable, unique, préfixé par le studio |
| `GetCapabilities()` | capacités réellement supportées (`in`, `out`, `inout`) |
| `Start(Config, OutError)` | démarre sans bloquer le game thread ; `false` + message clair en cas d'échec |
| `IsRunning()` / `GetState()` | état cohérent avec le socket/thread réel |
| `Send(Message)` | non bloquant, jamais d'exception ; met l'état à `Error` en cas de perte |
| `OnMessage()` | diffusable depuis le thread du driver ; les abonnés doivent être thread-safe |
| `Tick(DeltaSeconds)` | optionnel, appelé côté game thread |
| `Stop()` | idempotent, attend la fin du thread avant libération |

Un échec de `Start()` place le driver en `Error` sans empêcher les autres de démarrer.

## Threading

Le driver possède son thread de réception. Règles :

- ne jamais toucher un `UObject` depuis ce thread sans passer par `AsyncTask(ENamedThreads::GameThread, ...)` ;
- protéger les structures partagées (mutex ou copies immuables) ;
- ne pas appeler `Stop()` depuis le thread de réception lui-même (join sur soi-même) ;
- borner les files : un flux trop rapide doit être agrégé ou jeter les plus anciens messages.

## Configuration

`FScenoDriverConfig` fournit `BindAddress`, `Port`, `bMulticast` et `Extra`
(`TMap<FName, FString>`) pour les paramètres propres au protocole. Un driver ne lit
jamais un fichier de configuration global : tout passe par cette structure.

## Messages

`FScenoMessage` transporte `Protocol`, `Address`, `Attribute`, `NumericValue`,
`TextValue`, `Payload` et `TimestampSeconds`. La latence de dispatch est exposée par
`GetLastDispatchLatencyMs()` ; `GetMessageCount()` compte les messages reçus.

## Exemple

`SDK/Samples/ProtocolDriver` est un driver boucle locale sans matériel : il montre
`Start`/`Stop`, l'envoi et la réception via `OnMessage()`. Les drivers réels du projet
(`OSC`, `CITP`, Art-Net, sACN) suivent le même contrat.
