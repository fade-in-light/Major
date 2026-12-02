// Copyright Epic Games, Inc. All Rights Reserved.

#include "FScenoExtensionManager.h"

#include "IScenoExtension.h"
#include "ScenoCoreLog.h"
#include "ScenoDependencyGraph.h"
#include "ScenoExtensionFactory.h"

#include "Interfaces/IPluginManager.h"
#include "Modules/ModuleManager.h"
#include "ModuleDescriptor.h"
#include "PluginDescriptor.h"

namespace ScenoExtensionManagerPrivate
{
	FString JoinNames(const TArray<FName>& Names)
	{
		TArray<FString> Parts;
		Parts.Reserve(Names.Num());
		for (const FName& Name : Names)
		{
			Parts.Add(Name.ToString());
		}
		return FString::Join(Parts, TEXT(", "));
	}

	TSharedPtr<IPlugin> FindDiscoveredPlugin(const FString& PluginName)
	{
		for (const TSharedRef<IPlugin>& Plugin : IPluginManager::Get().GetDiscoveredPlugins())
		{
			if (Plugin->GetName() == PluginName)
			{
				return Plugin;
			}
		}
		return nullptr;
	}

	bool IsModuleRelevantForTarget(const FModuleDescriptor& ModuleDescriptor)
	{
#if WITH_EDITOR
		return true;
#else
		return ModuleDescriptor.Type != EHostType::Editor && ModuleDescriptor.Type != EHostType::EditorNoCommandlet;
#endif
	}

	/** Charge (ou monte a chaud) les modules d'un plugin si necessaire. */
	bool EnsurePluginModulesLoaded(const IPlugin& Plugin, bool& bOutLoadedByManager, FString& OutError)
	{
		bOutLoadedByManager = false;

		const FPluginDescriptor& Descriptor = Plugin.GetDescriptor();
		const FString PluginName = Plugin.GetName();

		TArray<FName> ModuleNames;
		for (const FModuleDescriptor& ModuleDescriptor : Descriptor.Modules)
		{
			if (IsModuleRelevantForTarget(ModuleDescriptor))
			{
				ModuleNames.Add(ModuleDescriptor.Name);
			}
		}

		if (ModuleNames.Num() == 0)
		{
			OutError = FString::Printf(TEXT("le plugin '%s' ne contient aucun module chargeable pour la cible courante"), *PluginName);
			return false;
		}

		bool bNeedsLoad = false;
		for (const FName& ModuleName : ModuleNames)
		{
			if (!FModuleManager::Get().IsModuleLoaded(ModuleName))
			{
				bNeedsLoad = true;
				break;
			}
		}

		if (!bNeedsLoad)
		{
			return true;
		}

		// Plugin "ExplicitlyLoaded" : le Plugin Manager sait le monter a chaud (contenu + DLL).
		if (Descriptor.bExplicitlyLoaded)
		{
			if (!IPluginManager::Get().MountExplicitlyLoadedPlugin(PluginName))
			{
				OutError = FString::Printf(TEXT("montage a chaud refuse pour '%s' (plugin introuvable sur le disque ou cible incompatible)"), *PluginName);
				return false;
			}
			bOutLoadedByManager = true;
		}

		for (const FName& ModuleName : ModuleNames)
		{
			if (FModuleManager::Get().IsModuleLoaded(ModuleName))
			{
				continue;
			}

			if (FModuleManager::Get().LoadModule(ModuleName) == nullptr)
			{
				OutError = FString::Printf(TEXT("chargement du module '%s' du plugin '%s' impossible (DLL absente : compiler le projet)"),
					*ModuleName.ToString(), *PluginName);
				return false;
			}
			bOutLoadedByManager = true;
		}

		return true;
	}

	/** Decharge les modules d'un plugin si son descripteur l'autorise. */
	bool UnloadPluginModules(const IPlugin& Plugin, FString& OutError)
	{
		const FPluginDescriptor& Descriptor = Plugin.GetDescriptor();

		if (!Descriptor.bExplicitlyLoaded)
		{
			OutError = FString::Printf(
				TEXT("plugin '%s' sans 'ExplicitlyLoaded' : seule la desactivation logique est possible, le code reste en memoire"),
				*Plugin.GetName());
			return false;
		}

		bool bAnyLoaded = false;
		for (const FModuleDescriptor& ModuleDescriptor : Descriptor.Modules)
		{
			if (IsModuleRelevantForTarget(ModuleDescriptor) && FModuleManager::Get().IsModuleLoaded(ModuleDescriptor.Name))
			{
				bAnyLoaded = true;
				break;
			}
		}

		if (!bAnyLoaded)
		{
			return true;
		}

		FText Reason;
		if (!IPluginManager::Get().UnmountExplicitlyLoadedPlugin(Plugin.GetName(), &Reason, /*bAllowUnloadCode*/ true))
		{
			OutError = Reason.IsEmpty()
				? FString::Printf(TEXT("dechargement du plugin '%s' refuse par le Plugin Manager"), *Plugin.GetName())
				: Reason.ToString();
			return false;
		}

		return true;
	}
}

FScenoExtensionManager& FScenoExtensionManager::Get()
{
	static FScenoExtensionManager Manager;
	return Manager;
}

bool FScenoExtensionManager::Initialize(FString* OutError)
{
	if (bInitialized)
	{
		return true;
	}

	FString Error;
	const bool bDiscovered = RefreshDiscoveredExtensions(&Error);
	bInitialized = true;

	if (!bDiscovered)
	{
		UE_LOG(LogScenoCore, Error, TEXT("[ScenoCore] Initialisation du noyau : %s"), *Error);
		if (OutError != nullptr)
		{
			*OutError = Error;
		}
		return false;
	}

	UE_LOG(LogScenoCore, Log, TEXT("[ScenoCore] Noyau initialise : %d extension(s) decouverte(s) [%s]."),
		Records.Num(), *ScenoExtensionManagerPrivate::JoinNames(GetDiscoveredExtensions()));
	return true;
}

void FScenoExtensionManager::Shutdown()
{
	DeactivateAll();

	for (TPair<FName, FScenoExtensionRecord>& Pair : Records)
	{
		FScenoExtensionRecord& Record = Pair.Value;
		Record.Instance.Reset();

		if (Record.bModuleLoadedByManager)
		{
			if (const TSharedPtr<IPlugin> Plugin = ScenoExtensionManagerPrivate::FindDiscoveredPlugin(Record.PluginName))
			{
				FString UnloadError;
				if (ScenoExtensionManagerPrivate::UnloadPluginModules(*Plugin, UnloadError))
				{
					FScenoExtensionFactories::UnregisterFactory(Record.ExtensionId);
					UE_LOG(LogScenoCore, Log, TEXT("[ScenoCore] Module '%s' decharge (arret du noyau)."), *Record.PluginName);
				}
				else
				{
					UE_LOG(LogScenoCore, Verbose, TEXT("[ScenoCore] Module '%s' conserve : %s."), *Record.PluginName, *UnloadError);
				}
			}
		}
	}

	Records.Reset();
	LastActivationOrder.Reset();
	LastGraphError.Reset();
	ServiceRegistry.Reset();
	bInitialized = false;

	UE_LOG(LogScenoCore, Log, TEXT("[ScenoCore] Noyau arrete."));
}

bool FScenoExtensionManager::RefreshDiscoveredExtensions(FString* OutError)
{
	IPluginManager& PluginManager = IPluginManager::Get();

	// 1. Candidats : tout plugin "Sceno*" portant du code, sauf le noyau lui-meme.
	TArray<FString> Candidates;
	for (const TSharedRef<IPlugin>& Plugin : PluginManager.GetDiscoveredPlugins())
	{
		const FString PluginName = Plugin->GetName();
		if (!PluginName.StartsWith(TEXT("Sceno"), ESearchCase::CaseSensitive))
		{
			continue;
		}
		if (PluginName.Equals(TEXT("ScenoCore"), ESearchCase::CaseSensitive))
		{
			continue;
		}
		if (Plugin->GetDescriptor().Modules.Num() == 0)
		{
			continue;
		}
		Candidates.Add(PluginName);
	}
	Candidates.Sort();

	// 2. Chargement des modules et instanciation des extensions encore inconnues.
	for (const FString& PluginName : Candidates)
	{
		const TSharedPtr<IPlugin> Plugin = ScenoExtensionManagerPrivate::FindDiscoveredPlugin(PluginName);
		if (!Plugin.IsValid())
		{
			continue;
		}

		bool bLoadedByManager = false;
		FString LoadError;
		if (!ScenoExtensionManagerPrivate::EnsurePluginModulesLoaded(*Plugin, bLoadedByManager, LoadError))
		{
			UE_LOG(LogScenoCore, Error, TEXT("[ScenoCore] Plugin '%s' ignore : %s."), *PluginName, *LoadError);
			if (OutError != nullptr)
			{
				*OutError = FString::Printf(TEXT("plugin '%s' : %s"), *PluginName, *LoadError);
			}
			continue;
		}

		const FName PluginId(*PluginName);
		if (Records.Contains(PluginId))
		{
			continue;
		}

		const TSharedPtr<IScenoExtension> Instance = FScenoExtensionFactories::Create(PluginId);
		if (!Instance.IsValid())
		{
			UE_LOG(LogScenoCore, Verbose,
				TEXT("[ScenoCore] Plugin '%s' charge mais sans extension Sceno declaree (aucune fabrique enregistree)."), *PluginName);
			continue;
		}

		FScenoExtensionRecord Record;
		Record.ExtensionId = Instance->GetExtensionId();
		Record.PluginName = PluginName;
		Record.SemanticVersion = Instance->GetSemanticVersion();
		Record.Dependencies = Instance->GetDependencies();
		Record.Instance = Instance;
		Record.bModuleLoadedByManager = bLoadedByManager;

		if (Record.ExtensionId != PluginId)
		{
			UE_LOG(LogScenoCore, Warning,
				TEXT("[ScenoCore] L'extension du plugin '%s' declare l'identifiant '%s' : la convention impose le nom du plugin."),
				*PluginName, *Record.ExtensionId.ToString());
		}

		UE_LOG(LogScenoCore, Log, TEXT("[ScenoCore] Extension decouverte : %s v%s (dependances : %s)."),
			*Record.ExtensionId.ToString(), *Record.SemanticVersion,
			*ScenoExtensionManagerPrivate::JoinNames(Record.Dependencies));

		Records.Add(Record.ExtensionId, Record);
	}

	// 3. Construction du graphe (tri topologique + detection de cycles).
	LastActivationOrder.Reset();
	LastGraphError.Reset();

	FString GraphError;
	if (!FScenoDependencyGraphUtils::ComputeActivationOrder(BuildDependencyMap(), LastActivationOrder, GraphError))
	{
		LastGraphError = GraphError;
		UE_LOG(LogScenoCore, Error, TEXT("[ScenoCore] Graphe de dependances rejete : %s"), *GraphError);
	}
	else
	{
		UE_LOG(LogScenoCore, Log, TEXT("[ScenoCore] Graphe valide, ordre d'activation : %s."),
			*FScenoDependencyGraphUtils::DescribeOrder(LastActivationOrder));
	}

	return true;
}

TMap<FName, TArray<FName>> FScenoExtensionManager::BuildDependencyMap() const
{
	TMap<FName, TArray<FName>> Graph;
	Graph.Reserve(Records.Num());

	for (const TPair<FName, FScenoExtensionRecord>& Pair : Records)
	{
		Graph.Add(Pair.Key, Pair.Value.Dependencies);
	}

	return Graph;
}

int32 FScenoExtensionManager::ActivateAll()
{
	Initialize();

	if (Records.Num() == 0)
	{
		return 0;
	}

	if (!LastGraphError.IsEmpty())
	{
		UE_LOG(LogScenoCore, Error,
			TEXT("[ScenoCore] Activation annulee : graphe de dependances invalide (%s)."), *LastGraphError);
		return 0;
	}

	int32 ActivatedCount = 0;
	for (const FName& ExtensionId : LastActivationOrder)
	{
		FString ActivateError;
		if (ActivateExtension(ExtensionId, ActivateError))
		{
			++ActivatedCount;
		}
	}

	UE_LOG(LogScenoCore, Log, TEXT("[ScenoCore] %d/%d extension(s) activee(s) : %s."),
		ActivatedCount, LastActivationOrder.Num(),
		*ScenoExtensionManagerPrivate::JoinNames(GetLoadedExtensions()));
	return ActivatedCount;
}

void FScenoExtensionManager::DeactivateAll()
{
	TArray<FName> Ordered = LastActivationOrder;
	if (Ordered.Num() == 0)
	{
		Records.GetKeys(Ordered);
		Ordered.Sort(FNameLexicalLess());
	}

	// Ordre inverse de l'activation.
	for (int32 Index = Ordered.Num() - 1; Index >= 0; --Index)
	{
		DeactivateExtension(Ordered[Index]);
	}

	// Filet de securite : toute extension encore active est desactivee.
	for (const TPair<FName, FScenoExtensionRecord>& Pair : Records)
	{
		if (Pair.Value.bActive)
		{
			DeactivateExtension(Pair.Key);
		}
	}

	ServiceRegistry.Reset();
}

bool FScenoExtensionManager::LoadExtension(FName ExtensionId, FString* OutError)
{
	Initialize();

	FScenoExtensionRecord* Record = Records.Find(ExtensionId);
	if (Record == nullptr)
	{
		// Le plugin a peut-etre ete monte apres la derniere decouverte.
		RefreshDiscoveredExtensions();
		Record = Records.Find(ExtensionId);
	}

	if (Record == nullptr)
	{
		const FString Error = FString::Printf(TEXT("extension '%s' introuvable. Extensions decouvertes : %s"),
			*ExtensionId.ToString(), *ScenoExtensionManagerPrivate::JoinNames(GetDiscoveredExtensions()));
		UE_LOG(LogScenoCore, Error, TEXT("[ScenoCore] Chargement impossible : %s."), *Error);
		if (OutError != nullptr)
		{
			*OutError = Error;
		}
		return false;
	}

	if (Record->bActive)
	{
		UE_LOG(LogScenoCore, Verbose, TEXT("[ScenoCore] Extension '%s' deja active."), *ExtensionId.ToString());
		return true;
	}

	TSet<FName> Closure;
	FString ClosureError;
	if (!CollectDependencyClosure(ExtensionId, Closure, ClosureError))
	{
		UE_LOG(LogScenoCore, Error, TEXT("[ScenoCore] Chargement de '%s' refuse : %s."), *ExtensionId.ToString(), *ClosureError);
		if (OutError != nullptr)
		{
			*OutError = ClosureError;
		}
		return false;
	}

	TMap<FName, TArray<FName>> SubGraph;
	for (const FName& Id : Closure)
	{
		if (const FScenoExtensionRecord* Found = Records.Find(Id))
		{
			SubGraph.Add(Id, Found->Dependencies);
		}
	}

	TArray<FName> Order;
	FString OrderError;
	if (!FScenoDependencyGraphUtils::ComputeActivationOrder(SubGraph, Order, OrderError))
	{
		UE_LOG(LogScenoCore, Error, TEXT("[ScenoCore] Chargement de '%s' refuse : %s."), *ExtensionId.ToString(), *OrderError);
		if (OutError != nullptr)
		{
			*OutError = OrderError;
		}
		return false;
	}

	for (const FName& Id : Order)
	{
		FString ActivateError;
		if (!ActivateExtension(Id, ActivateError))
		{
			UE_LOG(LogScenoCore, Error, TEXT("[ScenoCore] Chargement de '%s' interrompu par '%s' : %s."),
				*ExtensionId.ToString(), *Id.ToString(), *ActivateError);
			if (OutError != nullptr)
			{
				*OutError = ActivateError;
			}
			return false;
		}
	}

	return true;
}

bool FScenoExtensionManager::UnloadExtension(FName ExtensionId, FString* OutError)
{
	Initialize();

	FScenoExtensionRecord* Record = Records.Find(ExtensionId);
	if (Record == nullptr)
	{
		const FString Error = FString::Printf(TEXT("extension '%s' introuvable"), *ExtensionId.ToString());
		UE_LOG(LogScenoCore, Error, TEXT("[ScenoCore] Dechargement impossible : %s."), *Error);
		if (OutError != nullptr)
		{
			*OutError = Error;
		}
		return false;
	}

	if (!Record->bActive && !Record->Instance.IsValid())
	{
		UE_LOG(LogScenoCore, Verbose, TEXT("[ScenoCore] Extension '%s' deja inactive."), *ExtensionId.ToString());
		return true;
	}

	// 1. Refus si une extension active en depend : l'ordre topologique doit etre respecte.
	TArray<FName> ActiveDependents;
	for (const TPair<FName, FScenoExtensionRecord>& Pair : Records)
	{
		if (Pair.Value.bActive && Pair.Value.Dependencies.Contains(ExtensionId))
		{
			ActiveDependents.Add(Pair.Key);
		}
	}

	if (ActiveDependents.Num() > 0)
	{
		const FString Error = FString::Printf(
			TEXT("impossible de desactiver '%s' : %s en depend encore. Decharger les dependants d'abord."),
			*ExtensionId.ToString(), *ScenoExtensionManagerPrivate::JoinNames(ActiveDependents));
		UE_LOG(LogScenoCore, Error, TEXT("[ScenoCore] %s"), *Error);
		if (OutError != nullptr)
		{
			*OutError = Error;
		}
		return false;
	}

	// 2. Desactivation logique : OnDeactivate puis retrait des services possedes.
	DeactivateExtension(ExtensionId);

	// 3. Liberation du code : l'instance doit mourir avant le dechargement de la DLL.
	Record->Instance.Reset();

	FString UnloadError;
	if (Record->bModuleLoadedByManager)
	{
		if (const TSharedPtr<IPlugin> Plugin = ScenoExtensionManagerPrivate::FindDiscoveredPlugin(Record->PluginName))
		{
			if (ScenoExtensionManagerPrivate::UnloadPluginModules(*Plugin, UnloadError))
			{
				// La fabrique pointe sur du code decharge : elle doit disparaitre du noyau.
				FScenoExtensionFactories::UnregisterFactory(ExtensionId);
				Record->bModuleLoadedByManager = false;
				UE_LOG(LogScenoCore, Log, TEXT("[ScenoCore] Module '%s' decharge a chaud."), *Record->PluginName);
			}
			else
			{
				UE_LOG(LogScenoCore, Warning,
					TEXT("[ScenoCore] Extension '%s' desactivee, code non decharge : %s."), *ExtensionId.ToString(), *UnloadError);
				if (OutError != nullptr)
				{
					*OutError = UnloadError;
				}
			}
		}
	}

	UE_LOG(LogScenoCore, Log, TEXT("[ScenoCore] Extension '%s' dechargee."), *ExtensionId.ToString());
	return true;
}

bool FScenoExtensionManager::IsExtensionActive(FName ExtensionId) const
{
	const FScenoExtensionRecord* Record = Records.Find(ExtensionId);
	return Record != nullptr && Record->bActive;
}

TArray<FName> FScenoExtensionManager::GetLoadedExtensions() const
{
	TArray<FName> Ids;
	for (const TPair<FName, FScenoExtensionRecord>& Pair : Records)
	{
		if (Pair.Value.bActive)
		{
			Ids.Add(Pair.Key);
		}
	}
	Ids.Sort(FNameLexicalLess());
	return Ids;
}

TArray<FName> FScenoExtensionManager::GetDiscoveredExtensions() const
{
	TArray<FName> Ids;
	Records.GetKeys(Ids);
	Ids.Sort(FNameLexicalLess());
	return Ids;
}


bool FScenoExtensionManager::GetExtensionVersion(FName ExtensionId, FString& OutVersion) const
{
	const FScenoExtensionRecord* Record = Records.Find(ExtensionId);
	if (Record == nullptr)
	{
		return false;
	}

	OutVersion = Record->SemanticVersion;
	return true;
}

bool FScenoExtensionManager::EnsureExtensionInstance(FScenoExtensionRecord& Record, FString& OutError)
{
	if (Record.Instance.IsValid())
	{
		return true;
	}

	const TSharedPtr<IPlugin> Plugin = ScenoExtensionManagerPrivate::FindDiscoveredPlugin(Record.PluginName);
	if (!Plugin.IsValid())
	{
		OutError = FString::Printf(TEXT("plugin '%s' introuvable sur le disque"), *Record.PluginName);
		return false;
	}

	bool bLoadedByManager = false;
	if (!ScenoExtensionManagerPrivate::EnsurePluginModulesLoaded(*Plugin, bLoadedByManager, OutError))
	{
		return false;
	}
	Record.bModuleLoadedByManager |= bLoadedByManager;

	// Apres un dechargement a chaud, le module vient de re-enregistrer sa fabrique.
	const TSharedPtr<IScenoExtension> Instance = FScenoExtensionFactories::Create(Record.ExtensionId);
	if (!Instance.IsValid())
	{
		OutError = FString::Printf(
			TEXT("aucune fabrique enregistree pour '%s' (FScenoExtensionFactories::RegisterFactory dans StartupModule)"),
			*Record.ExtensionId.ToString());
		return false;
	}

	Record.Instance = Instance;
	Record.SemanticVersion = Instance->GetSemanticVersion();
	Record.Dependencies = Instance->GetDependencies();
	return true;
}

bool FScenoExtensionManager::ActivateExtension(FName ExtensionId, FString& OutError)
{
	FScenoExtensionRecord* Record = Records.Find(ExtensionId);
	if (Record == nullptr)
	{
		OutError = FString::Printf(TEXT("extension '%s' inconnue"), *ExtensionId.ToString());
		return false;
	}

	if (Record->bActive)
	{
		return true;
	}

	if (!EnsureExtensionInstance(*Record, OutError))
	{
		return false;
	}

	// Les dependances doivent deja etre actives (garanti par l'ordre topologique).
	for (const FName& Dependency : Record->Dependencies)
	{
		if (!IsExtensionActive(Dependency))
		{
			OutError = FString::Printf(TEXT("dependance '%s' non active"), *Dependency.ToString());
			return false;
		}
	}

	ServiceRegistry.SetCurrentOwner(ExtensionId);
	const bool bActivated = Record->Instance->OnActivate(ServiceRegistry);
	ServiceRegistry.SetCurrentOwner(NAME_None);

	if (!bActivated)
	{
		// Rollback : aucun service d'une extension refusee ne doit rester.
		ServiceRegistry.UnregisterServicesOwnedBy(ExtensionId);
		OutError = FString::Printf(TEXT("OnActivate a refuse l'activation de '%s'"), *ExtensionId.ToString());
		return false;
	}

	Record->bActive = true;
	UE_LOG(LogScenoCore, Log, TEXT("[ScenoCore] Extension '%s' v%s activee."),
		*ExtensionId.ToString(), *Record->SemanticVersion);
	return true;
}

bool FScenoExtensionManager::DeactivateExtension(FName ExtensionId)
{
	FScenoExtensionRecord* Record = Records.Find(ExtensionId);
	if (Record == nullptr || !Record->bActive || !Record->Instance.IsValid())
	{
		return false;
	}

	Record->Instance->OnDeactivate();
	Record->bActive = false;

	const int32 RemovedServices = ServiceRegistry.UnregisterServicesOwnedBy(ExtensionId);
	UE_LOG(LogScenoCore, Log, TEXT("[ScenoCore] Extension '%s' desactivee (%d service(s) retire(s))."),
		*ExtensionId.ToString(), RemovedServices);
	return true;
}

bool FScenoExtensionManager::CollectDependencyClosure(FName ExtensionId, TSet<FName>& OutClosure, FString& OutError) const
{
	OutClosure.Reset();

	TArray<FName> Pending;
	Pending.Add(ExtensionId);

	while (Pending.Num() > 0)
	{
		const FName Current = Pending.Pop();
		if (OutClosure.Contains(Current))
		{
			continue;
		}

		const FScenoExtensionRecord* Record = Records.Find(Current);
		if (Record == nullptr)
		{
			OutError = FString::Printf(TEXT("dependance manquante : extension '%s' inconnue"), *Current.ToString());
			return false;
		}

		OutClosure.Add(Current);

		for (const FName& Dependency : Record->Dependencies)
		{
			if (!OutClosure.Contains(Dependency))
			{
				Pending.Add(Dependency);
			}
		}
	}

	return true;
}
