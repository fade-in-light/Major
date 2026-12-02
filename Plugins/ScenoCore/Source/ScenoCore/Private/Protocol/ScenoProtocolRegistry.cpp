// Copyright Epic Games, Inc. All Rights Reserved.

#include "Protocol/ScenoProtocolRegistry.h"

DEFINE_LOG_CATEGORY(LogScenoProtocol);

namespace
{
	/** Fabriques enregistrees par les modules de plugins. */
	struct FScenoFactoryEntry
	{
		FString ModuleName;
		ScenoProtocols::FScenoDriverFactory Factory;
	};

	TMap<FName, FScenoFactoryEntry>& GetFactories()
	{
		static TMap<FName, FScenoFactoryEntry> Factories;
		return Factories;
	}

	FCriticalSection& GetFactoriesLock()
	{
		static FCriticalSection Lock;
		return Lock;
	}
}

void ScenoProtocols::RegisterFactory(FName ProtocolId, const FString& ModuleName, FScenoDriverFactory Factory)
{
	if (ProtocolId.IsNone() || !Factory)
	{
		UE_LOG(LogScenoProtocol, Error, TEXT("[ScenoProtocol] Fabrique invalide pour '%s'."), *ProtocolId.ToString());
		return;
	}

	FScopeLock Lock(&GetFactoriesLock());
	if (GetFactories().Contains(ProtocolId))
	{
		UE_LOG(LogScenoProtocol, Error, TEXT("[ScenoProtocol] Fabrique '%s' deja enregistree par %s."),
			*ProtocolId.ToString(), *GetFactories()[ProtocolId].ModuleName);
		return;
	}

	FScenoFactoryEntry Entry;
	Entry.ModuleName = ModuleName;
	Entry.Factory = MoveTemp(Factory);
	GetFactories().Add(ProtocolId, MoveTemp(Entry));

	UE_LOG(LogScenoProtocol, Log, TEXT("[ScenoProtocol] Fabrique '%s' enregistree par %s."),
		*ProtocolId.ToString(), *ModuleName);
}

void ScenoProtocols::UnregisterFactory(FName ProtocolId)
{
	FScopeLock Lock(&GetFactoriesLock());
	if (GetFactories().Remove(ProtocolId) > 0)
	{
		UE_LOG(LogScenoProtocol, Log, TEXT("[ScenoProtocol] Fabrique '%s' retiree."), *ProtocolId.ToString());
	}
}

TArray<TSharedPtr<IScenoProtocolDriver>> ScenoProtocols::CreateAllDrivers()
{
	TArray<TSharedPtr<IScenoProtocolDriver>> Result;

	FScopeLock Lock(&GetFactoriesLock());
	for (const TPair<FName, FScenoFactoryEntry>& Pair : GetFactories())
	{
		if (!Pair.Value.Factory)
		{
			continue;
		}

		TSharedPtr<IScenoProtocolDriver> Driver = Pair.Value.Factory();
		if (Driver.IsValid())
		{
			Result.Add(Driver);
		}
		else
		{
			UE_LOG(LogScenoProtocol, Error, TEXT("[ScenoProtocol] La fabrique '%s' n'a retourne aucun driver."),
				*Pair.Key.ToString());
		}
	}
	return Result;
}

TArray<FName> ScenoProtocols::GetFactoryIds()
{
	TArray<FName> Ids;

	FScopeLock Lock(&GetFactoriesLock());
	GetFactories().GetKeys(Ids);
	return Ids;
}

bool FScenoProtocolRegistryCore::RegisterDriver(const TSharedPtr<IScenoProtocolDriver>& Driver, FName SourceModule, FString& OutError)
{
	if (!Driver.IsValid())
	{
		OutError = TEXT("driver nul");
		UE_LOG(LogScenoProtocol, Warning, TEXT("[ScenoProtocol] Inscription refusee : %s."), *OutError);
		return false;
	}

	const FName ProtocolId = Driver->GetProtocolId();
	if (ProtocolId.IsNone())
	{
		OutError = TEXT("ProtocolId vide");
		UE_LOG(LogScenoProtocol, Warning, TEXT("[ScenoProtocol] Inscription refusee : %s."), *OutError);
		return false;
	}

	if (Driver->GetApiVersion() != IScenoProtocolDriver::ApiVersion)
	{
		OutError = FString::Printf(TEXT("API %d incompatible (attendu %d)"),
			Driver->GetApiVersion(), IScenoProtocolDriver::ApiVersion);
		UE_LOG(LogScenoProtocol, Warning, TEXT("[ScenoProtocol] Inscription refusee pour '%s' : %s."),
			*ProtocolId.ToString(), *OutError);
		return false;
	}

	if (Drivers.Contains(ProtocolId))
	{
		OutError = FString::Printf(TEXT("ProtocolId deja enregistre : %s"), *ProtocolId.ToString());
		UE_LOG(LogScenoProtocol, Warning, TEXT("[ScenoProtocol] Inscription refusee : %s (module %s)."),
			*OutError, *SourceModule.ToString());
		return false;
	}

	FScenoRegisteredDriver Entry;
	Entry.Driver = Driver;
	Entry.SourceModule = SourceModule;
	Drivers.Add(ProtocolId, Entry);

	UE_LOG(LogScenoProtocol, Log, TEXT("[ScenoProtocol] Driver '%s' v%s enregistre (module %s, %d capacite(s))."),
		*ProtocolId.ToString(), *Driver->GetVersion(), *SourceModule.ToString(),
		Driver->GetCapabilities().Num());
	return true;
}

bool FScenoProtocolRegistryCore::UnregisterDriver(FName ProtocolId)
{
	FScenoRegisteredDriver Entry;
	if (!Drivers.RemoveAndCopyValue(ProtocolId, Entry))
	{
		return false;
	}

	if (Entry.Driver.IsValid())
	{
		const EScenoDriverState Before = Entry.Driver->GetState();
		Entry.Driver->Stop();
		LogTransition(Entry, Before, Entry.Driver->GetState());
	}

	UE_LOG(LogScenoProtocol, Log, TEXT("[ScenoProtocol] Driver '%s' retire du registre."), *ProtocolId.ToString());
	return true;
}

TSharedPtr<IScenoProtocolDriver> FScenoProtocolRegistryCore::FindDriver(FName ProtocolId) const
{
	if (const FScenoRegisteredDriver* Found = Drivers.Find(ProtocolId))
	{
		return Found->Driver;
	}
	return nullptr;
}

TArray<FName> FScenoProtocolRegistryCore::GetDriverIds() const
{
	TArray<FName> Ids;
	Drivers.GetKeys(Ids);
	return Ids;
}

bool FScenoProtocolRegistryCore::StartDriver(FName ProtocolId, const FScenoDriverConfig& Config, FString& OutError)
{
	FScenoRegisteredDriver* Entry = Drivers.Find(ProtocolId);
	if (Entry == nullptr || !Entry->Driver.IsValid())
	{
		OutError = FString::Printf(TEXT("driver inconnu : %s"), *ProtocolId.ToString());
		return false;
	}

	const EScenoDriverState Before = Entry->Driver->GetState();
	const bool bStarted = Entry->Driver->Start(Config, OutError);
	Entry->Config = Config;

	if (!bStarted)
	{
		Entry->Driver->Stop();
		LogTransition(*Entry, Before, Entry->Driver->GetState());
		UE_LOG(LogScenoProtocol, Warning, TEXT("[ScenoProtocol] Driver '%s' en erreur : %s (les autres drivers continuent)."),
			*ProtocolId.ToString(), *OutError);
		return false;
	}

	LogTransition(*Entry, Before, Entry->Driver->GetState());
	return true;
}

void FScenoProtocolRegistryCore::StopDriver(FName ProtocolId)
{
	FScenoRegisteredDriver* Entry = Drivers.Find(ProtocolId);
	if (Entry == nullptr || !Entry->Driver.IsValid())
	{
		return;
	}

	const EScenoDriverState Before = Entry->Driver->GetState();
	Entry->Driver->Stop();
	LogTransition(*Entry, Before, Entry->Driver->GetState());
}

void FScenoProtocolRegistryCore::StopAll()
{
	for (const TPair<FName, FScenoRegisteredDriver>& Pair : Drivers)
	{
		StopDriver(Pair.Key);
	}
}

int32 FScenoProtocolRegistryCore::StartAll(const FScenoDriverConfig& Config)
{
	int32 Started = 0;
	for (const FName& Id : GetDriverIds())
	{
		FString Error;
		if (StartDriver(Id, Config, Error))
		{
			++Started;
		}
	}
	return Started;
}

TArray<FScenoCapability> FScenoProtocolRegistryCore::GetCapabilities() const
{
	TArray<FScenoCapability> Result;
	for (const TPair<FName, FScenoRegisteredDriver>& Pair : Drivers)
	{
		if (Pair.Value.Driver.IsValid())
		{
			Result.Append(Pair.Value.Driver->GetCapabilities());
		}
	}
	return Result;
}

TArray<FScenoCapability> FScenoProtocolRegistryCore::GetCapabilitiesOf(FName ProtocolId) const
{
	const TSharedPtr<IScenoProtocolDriver> Driver = FindDriver(ProtocolId);
	return Driver.IsValid() ? Driver->GetCapabilities() : TArray<FScenoCapability>();
}

EScenoDriverState FScenoProtocolRegistryCore::GetState(FName ProtocolId) const
{
	const TSharedPtr<IScenoProtocolDriver> Driver = FindDriver(ProtocolId);
	return Driver.IsValid() ? Driver->GetState() : EScenoDriverState::Error;
}

void FScenoProtocolRegistryCore::LogTransition(const FScenoRegisteredDriver& Entry, EScenoDriverState From, EScenoDriverState To) const
{
	const FString ProtocolId = Entry.Driver.IsValid() ? Entry.Driver->GetProtocolId().ToString() : TEXT("?");
	UE_LOG(LogScenoProtocol, Log, TEXT("[ScenoProtocol] %s : %s -> %s."),
		*ProtocolId, ScenoDriverStateName(From), ScenoDriverStateName(To));
}

void UScenoProtocolRegistry::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);
	const int32 Loaded = LoadPluginDrivers();
	UE_LOG(LogScenoProtocol, Log, TEXT("[ScenoProtocol] Sous-systeme initialise : %d driver(s) de plugin charge(s)."), Loaded);
}

void UScenoProtocolRegistry::Deinitialize()
{
	Core.StopAll();
	Super::Deinitialize();
}

bool UScenoProtocolRegistry::RegisterDriver(const TSharedPtr<IScenoProtocolDriver>& Driver, FString& OutError)
{
	return Core.RegisterDriver(Driver, TEXT("runtime"), OutError);
}

bool UScenoProtocolRegistry::UnregisterDriver(FName ProtocolId)
{
	return Core.UnregisterDriver(ProtocolId);
}

int32 UScenoProtocolRegistry::LoadPluginDrivers()
{
	int32 Added = 0;
	for (const TSharedPtr<IScenoProtocolDriver>& Driver : ScenoProtocols::CreateAllDrivers())
	{
		FString Error;
		if (Core.RegisterDriver(Driver, TEXT("plugin"), Error))
		{
			++Added;
		}
	}
	return Added;
}

int32 UScenoProtocolRegistry::StartAll()
{
	return Core.StartAll(FScenoDriverConfig());
}

void UScenoProtocolRegistry::StopAll()
{
	Core.StopAll();
}
