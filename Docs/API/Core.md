# API publique — `ScenoCore` v1.0.0

Documentation du socle d'extensibilité de **ScenoSuite** (étape 01).
Contrat gelé : toute évolution incompatible impose une version majeure.

---

## 1. Vue d'ensemble

| Élément | Fichier | Rôle |
|---|---|---|
| `IScenoExtension` | `Public/IScenoExtension.h` | Contrat d'extension (id, version, dépendances, activation) |
| `FScenoExtensionFactories` | `Public/ScenoExtensionFactory.h` | Table des fabriques, remplie par chaque plugin |
| `FScenoServiceRegistry` | `Public/FScenoServiceRegistry.h` | Registre de services typé |
| `FScenoDependencyGraphUtils` | `Public/ScenoDependencyGraph.h` | Tri topologique (Kahn) + détection de cycles |
| `FScenoExtensionManager` | `Public/FScenoExtensionManager.h` | Découverte, graphe, cycle de vie (chargement à chaud) |
| `UScenoCoreBlueprintLibrary` | `Public/UScenoCoreBlueprintLibrary.h` | API Blueprint (éditeur et jeu) |

Le manager vit au **niveau du module** (`FScenoExtensionManager::Get()`), pas au niveau d'un
monde : il est donc utilisable dans l'éditeur hors PIE, condition nécessaire au chargement
à chaud. Il doit être sollicité depuis le **thread principal**.

---

## 2. `IScenoExtension` — contrat d'extension

```cpp
class IScenoExtension
{
public:
    virtual FName          GetExtensionId() const = 0;
    virtual FString        GetSemanticVersion() const;      // "1.0.0" par défaut
    virtual TArray<FName>  GetDependencies() const;         // vide par défaut
    virtual bool           OnActivate(FScenoServiceRegistry& Registry) = 0;
    virtual void           OnDeactivate() = 0;
};
```

Règles du contrat :

- **Identifiant** : `GetExtensionId()` doit renvoyer **exactement le nom du plugin**
  qui héberge l'extension (`ScenoHelloExtension` → `ScenoHelloExtension`). Une divergence
  est signalée dans le log (`LogScenoCore`, Warning).
- **Version** : sémantique `MAJOR.MINOR.PATCH`.
- **Dépendances** : identifiants d'autres extensions ; elles sont activées **avant**.
- **`OnActivate`** : retourne `false` pour refuser l'activation. Le noyau retire alors
  automatiquement tous les services enregistrés pendant l'appel (rollback).
- **`OnDeactivate`** : doit libérer les ressources propres à l'extension. Les services
  qu'elle possède sont retirés d'office par le noyau ; inutile (et inutilement risqué)
  de les retirer à la main.

Le contrat est une `UINTERFACE` (`MinimalAPI`, `BlueprintType`) mais n'est **pas**
implémentable en Blueprint : les extensions sont du code C++ chargé dynamiquement.

---

## 3. `FScenoExtensionFactories` — instanciation

```cpp
FScenoExtensionFactories::RegisterFactory(ScenoHelloExtensionIds::ExtensionId, []
{
    return MakeShared<FScenoHelloExtension>();
});
```

- À appeler dans `StartupModule()` du module du plugin ; le retrait est fait par le noyau
  avant tout déchargement de code (ou dans `ShutdownModule()`).
- `Create(Id)` renvoie une instance neuve à chaque chargement, `nullptr` si aucune fabrique
  n'est enregistrée.
- L'état est stocké dans `ScenoCore` (fonctions exportées) : il est unique et partagé par
  toutes les DLL, un plugin déchargé ne laisse donc pas de pointeur mort.

---

## 4. `FScenoServiceRegistry` — registre de services

```cpp
bool                RegisterService<T>(FName ServiceId, const TSharedRef<T>& Service);
TSharedPtr<T>       ResolveService<T>(FName ServiceId) const;
bool                Contains(FName ServiceId) const;
bool                UnregisterService(FName ServiceId);
int32               UnregisterServicesOwnedBy(FName OwnerId);

int32               Num() const;
int32               NumServicesOwnedBy(FName OwnerId) const;
void                Reset();
void                SetCurrentOwner(FName OwnerId);
FName               GetCurrentOwner() const;
```

- **Un seul service par identifiant** : un second enregistrement est refusé et journalisé
  en erreur. Un remplacement exige `UnregisterService()` explicite.
- **Propriété** : le noyau positionne le propriétaire courant autour de `OnActivate` ;
  tous les services enregistrés sont donc rattachés à l'extension et retirés à sa
  désactivation (`UnregisterServicesOwnedBy`).
- **Type** : le service est stocké de façon type-érasée (`TSharedPtr<void>`), mais
  l'enregistrement mémorise une étiquette de type (`ScenoServiceTypeName<T>()`).
  `ResolveService<T>` renvoie `nullptr` **et journalise une erreur** si le type demandé
  diffère du type enregistré — sans RTTI (désactivé dans UE par défaut).
- **Thread safety** : toutes les opérations sont protégées par un verrou interne.

---

## 5. `FScenoDependencyGraphUtils` — graphe

```cpp
static bool ComputeActivationOrder(const TMap<FName, TArray<FName>>& InDependencies,
                                   TArray<FName>& OutOrder, FString& OutError);
static bool FindCycle(const TMap<FName, TArray<FName>>& InDependencies, TArray<FName>& OutCycle);
static FString DescribeOrder(const TArray<FName>& Order);
```

- Tri **topologique de Kahn**, avec consommation déterministe des nœuds prêts (ordre
  alphabétique) : l'ordre d'activation ne dépend que du graphe déclaré, jamais de l'ordre
  de découverte des plugins.
- **Dépendance manquante** → `false` + message citant la dépendance et la dépendante.
- **Cycle** → `false` + message citant la boucle complète (`A -> B -> A`).
- `OutOrder` est vidé en cas d'échec : aucun ordre partiel n'est jamais activé.

---

## 6. `FScenoExtensionManager` — cycle de vie

```cpp
static FScenoExtensionManager& Get();

bool  Initialize(FString* OutError = nullptr);
void  Shutdown();
bool  RefreshDiscoveredExtensions(FString* OutError = nullptr);
int32 ActivateAll();
void  DeactivateAll();
bool  LoadExtension(FName ExtensionId, FString* OutError = nullptr);
bool  UnloadExtension(FName ExtensionId, FString* OutError = nullptr);

bool            IsExtensionActive(FName ExtensionId) const;
TArray<FName>   GetLoadedExtensions() const;      // trié
TArray<FName>   GetDiscoveredExtensions() const;  // trié
TArray<FName>   GetActivationOrder() const;
bool            GetExtensionVersion(FName ExtensionId, FString& OutVersion) const;
const FString&  GetLastGraphError() const;
FScenoServiceRegistry& GetServiceRegistry();
```

### Découverte

1. Parcours des plugins découverts par `IPluginManager` (`GetDiscoveredPlugins()`).
2. Sélection de ceux dont le nom commence par `Sceno`, hors `ScenoCore`, avec du code.
3. Chargement du module (`MountExplicitlyLoadedPlugin` pour un plugin marqué
   `"ExplicitlyLoaded": true`, sinon `FModuleManager::LoadModule`).
4. Instanciation via la fabrique enregistrée, lecture de la version et des dépendances.
5. Construction du graphe → tri topologique → `GetActivationOrder()`.

Un plugin `Sceno*` sans fabrique est simplement ignoré (Verbose).

### Activation / désactivation

`LoadExtension(Id)` : calcule la fermeture transitive des dépendances, trie ce sous-graphe,
puis pour chaque extension de l'ordre (`ActivateExtension`) : instancie si besoin, vérifie
que les dépendances sont actives, positionne le propriétaire du registre,
appelle `OnActivate`. En cas de refus, rollback des services et arrêt.

`UnloadExtension(Id)` :
1. refus explicite si une extension **active** en dépend (message listant les dépendants) ;
2. `OnDeactivate` + retrait des services de l'extension ;
3. destruction de l'instance **avant** le déchargement du code ;
4. `UnmountExplicitlyLoadedPlugin` → la DLL est réellement déchargée, la fabrique est
   retirée. Si le déchargement est refusé, l'extension reste désactivée logiquement et un
   Warning explique pourquoi (aucun crash, aucune fuite de service).

### Erreurs

Aucune de ces méthodes ne lève d'exception ni ne provoque de crash : elles renvoient
`false`, remplissent `OutError` (optionnel) et journalisent via `LogScenoCore`.

---

## 7. `UScenoCoreBlueprintLibrary`

```text
LoadScenoExtension(ExtensionId) -> bool
UnloadScenoExtension(ExtensionId) -> bool
IsScenoExtensionActive(ExtensionId) -> bool
GetLoadedScenoExtensions() -> TArray<FName>
GetDiscoveredScenoExtensions() -> TArray<FName>
```

Utilisable depuis l'éditeur (Blueprint, Level Blueprint, Editor Utility Blueprint), sans
démarrer de partie.

---

## 8. Créer une extension — procédure

1. Créer un plugin **Runtime** dont le nom commence par `Sceno` (ex. `ScenoMyTool`).
2. Dans son `.uplugin`, ajouter `"ScenoCore"` dans `plugins` et, pour un chargement à
   chaud, `"ExplicitlyLoaded": true`.
3. Dans son `Build.cs`, ajouter `ScenoCore` dans `PrivateDependencyModuleNames`.
4. Déclarer une classe `public IScenoExtension` (objet C++ simple, pas un `UObject`).
5. Enregistrer la fabrique dans `StartupModule()`, la retirer dans `ShutdownModule()`.
6. Compiler, lancer : le plugin apparaît dans `GetDiscoveredScenoExtensions()`.

Modèle complet : `Plugins/ScenoHelloExtension`.

---

## 9. Conventions

- Préfixe `Sceno` sur toute classe exposée.
- `TSharedPtr` pour les services, `TWeakPtr` pour toute référence longue durée vers un
  module susceptible d'être déchargé, jamais de pointeur brut.
- Identifiants en `FName`, stables, jamais d'index de tableau.
- Unités SI pour toute grandeur physique (mètres, candelas, lux, newtons).
- Tout ajout d'API doit être accompagné d'un test dans
  `Plugins/ScenoCore/Source/ScenoCore/Private/Tests`.
