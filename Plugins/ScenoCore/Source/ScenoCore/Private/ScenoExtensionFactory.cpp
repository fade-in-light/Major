// Copyright Epic Games, Inc. All Rights Reserved.

#include "ScenoExtensionFactory.h"

#include "HAL/CriticalSection.h"
#include "IScenoExtension.h"
#include "ScenoCoreLog.h"

namespace ScenoExtensionFactoriesPrivate
{
	struct FState
	{
		FCriticalSection Guard;
		TMap<FName, FScenoExtensionFactory> Factories;
	};

	FState& GetState()
	{
		static FState State;
		return State;
	}
}

void FScenoExtensionFactories::RegisterFactory(FName ExtensionId, FScenoExtensionFactory Factory)
{
	using namespace ScenoExtensionFactoriesPrivate;

	if (ExtensionId.IsNone() || !Factory)
	{
		UE_LOG(LogScenoCore, Error, TEXT("[ScenoCore] Fabrique invalide pour '%s'."), *ExtensionId.ToString());
		return;
	}

	FScopeLock Lock(&GetState().Guard);
	FScenoExtensionFactory& Slot = GetState().Factories.FindOrAdd(ExtensionId);
	Slot = MoveTemp(Factory);

	UE_LOG(LogScenoCore, Log, TEXT("[ScenoCore] Fabrique d'extension '%s' enregistree."), *ExtensionId.ToString());
}

void FScenoExtensionFactories::UnregisterFactory(FName ExtensionId)
{
	using namespace ScenoExtensionFactoriesPrivate;

	FScopeLock Lock(&GetState().Guard);
	if (GetState().Factories.Remove(ExtensionId) > 0)
	{
		UE_LOG(LogScenoCore, Log, TEXT("[ScenoCore] Fabrique d'extension '%s' retiree."), *ExtensionId.ToString());
	}
}

TSharedPtr<IScenoExtension> FScenoExtensionFactories::Create(FName ExtensionId)
{
	using namespace ScenoExtensionFactoriesPrivate;

	FScenoExtensionFactory Factory;
	{
		FScopeLock Lock(&GetState().Guard);
		const FScenoExtensionFactory* Found = GetState().Factories.Find(ExtensionId);
		if (Found == nullptr)
		{
			return nullptr;
		}
		Factory = *Found;
	}

	// Invocation hors verrou : la fabrique peut elle-meme interroger le noyau.
	if (!Factory)
	{
		return nullptr;
	}

	return Factory();
}

bool FScenoExtensionFactories::HasFactory(FName ExtensionId)
{
	using namespace ScenoExtensionFactoriesPrivate;

	FScopeLock Lock(&GetState().Guard);
	return GetState().Factories.Contains(ExtensionId);
}

TArray<FName> FScenoExtensionFactories::GetRegisteredIds()
{
	using namespace ScenoExtensionFactoriesPrivate;

	FScopeLock Lock(&GetState().Guard);
	TArray<FName> Ids;
	GetState().Factories.GetKeys(Ids);
	Ids.Sort(FNameLexicalLess());
	return Ids;
}

void FScenoExtensionFactories::Reset()
{
	using namespace ScenoExtensionFactoriesPrivate;

	FScopeLock Lock(&GetState().Guard);
	GetState().Factories.Reset();
}
