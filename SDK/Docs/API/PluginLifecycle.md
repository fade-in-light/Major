# Cycle de vie, dépendances et rechargement à chaud

## Découverte

`FScenoExtensionManager::Initialize()` interroge `IPluginManager::GetDiscoveredPlugins()`.
Seuls les plugins dont le nom commence par `Sceno` (sensible à la casse), possédant au
moins un module et différents de `ScenoCore`, sont candidats. Le manager charge leurs
modules si nécessaire, puis appelle `FScenoExtensionFactories::Create(PluginName)`.

Conséquences pratiques :

- Un plugin communautaire **doit** s'appeler `Sceno<Nom>` pour être découvert.
- `GetExtensionId()` doit renvoyer le nom exact du plugin. Un écart est journalisé en
  avertissement mais l'extension reste connue sous son identifiant déclaré.
- Un module chargé sans fabrique enregistrée est simplement ignoré.

## Enregistrement de la fabrique

```cpp
void FMyModule::StartupModule()
{
    FScenoExtensionFactories::RegisterFactory(MyIds::ExtensionId, []
    {
        return MakeShared<FMyExtension>();
    });
}

void FMyModule::ShutdownModule()
{
    FScenoExtensionFactories::UnregisterFactory(MyIds::ExtensionId);
}
```

La fabrique doit être retirée **avant** le déchargement de la DLL. `ScenoCore` possède
la table, donc un plugin déchargé ne laisse pas de pointeur de fonction mort.

## Activation

`LoadExtension(Id)` :

1. recharge la liste si l'extension est inconnue ;
2. calcule la fermeture transitive des dépendances ;
3. trie le sous-graphe (Kahn) et refuse cycles ou dépendances manquantes ;
4. active chaque extension dans l'ordre : `OnActivate(Registry)` ;
5. si `OnActivate` renvoie `false`, l'activation est interrompue et les services de
   l'extension sont retirés.

Pendant `OnActivate`, `FScenoServiceRegistry::SetCurrentOwner(Id)` est positionné par le
manager : tout service enregistré est automatiquement rattaché à l'extension et retiré
à sa désactivation.

## Désactivation et déchargement

`UnloadExtension(Id)` refuse tant qu'une extension active déclare `Id` en dépendance.
Sinon : `OnDeactivate()`, retrait des services possédés, puis déchargement du module si
c'est le manager qui l'avait chargé et si le plugin est `ExplicitlyLoaded`.

`GetDependencies()` décrit les dépendances **d'exécution**. Les dépendances de link
(`Build.cs`, champ `Plugins` du `.uplugin`) restent nécessaires pour compiler.

## Hot reload

Le rechargement à chaud exige :

- `SupportsDynamicReloading()` → `true` ;
- aucune variable statique ne conservant un pointeur vers un autre module ;
- des services rendus par `TSharedPtr` et retirés à la désactivation ;
- un plugin `ExplicitlyLoaded: true` pour que le Plugin Manager autorise le montage
  explicite après installation.

Le test `Sceno.Core.Extension.HotLoadUnload` vérifie le cycle chargement → service →
déchargement → rechargement sur `ScenoHelloExtension`.

## Erreurs fréquentes

| Erreur | Explication |
|---|---|
| `extension introuvable` | nom du plugin ≠ préfixe `Sceno`, module non compilé, ou fabrique non enregistrée |
| `cycle detecte` | `GetDependencies()` contient une boucle |
| `dependance manquante` | dépendance déclarée mais plugin absent ou désactivé |
| `impossible de desactiver` | une extension active dépend encore de celle-ci |
| service `nullptr` | type résolu différent du type enregistré, ou service retiré |
