// Copyright Epic Games, Inc. All Rights Reserved.

#include "FScenoServiceRegistry.h"

#include "ScenoCoreLog.h"

bool FScenoServiceRegistry::RegisterServiceInternal(FName ServiceId, const TSharedPtr<void>& Service, FName TypeName)
{
	FScopeLock Lock(&Guard);

	if (!Service.IsValid())
	{
		UE_LOG(LogScenoCore, Error, TEXT("[ScenoCore] Enregistrement refuse : service nul pour l'identifiant '%s'."), *ServiceId.ToString());
		return false;
	}

	if (ServiceId.IsNone())
	{
		UE_LOG(LogScenoCore, Error, TEXT("[ScenoCore] Enregistrement refuse : identifiant de service vide."));
		return false;
	}

	if (const FScenoServiceEntry* Existing = Services.Find(ServiceId))
	{
		UE_LOG(LogScenoCore, Error,
			TEXT("[ScenoCore] Service '%s' deja enregistre par '%s' : remplacement interdit sans UnregisterService()."),
			*ServiceId.ToString(), *Existing->OwnerId.ToString());
		return false;
	}

	FScenoServiceEntry& Entry = Services.Add(ServiceId);
	Entry.Service = Service;
	Entry.TypeName = TypeName;
	Entry.OwnerId = CurrentOwner;

	UE_LOG(LogScenoCore, Log, TEXT("[ScenoCore] Service '%s' enregistre (proprietaire '%s')."),
		*ServiceId.ToString(), *Entry.OwnerId.ToString());
	return true;
}

bool FScenoServiceRegistry::ResolveServiceInternal(FName ServiceId, FName ExpectedTypeName, TSharedPtr<void>& OutService) const
{
	FScopeLock Lock(&Guard);

	const FScenoServiceEntry* Entry = Services.Find(ServiceId);
	if (Entry == nullptr)
	{
		UE_LOG(LogScenoCore, Verbose, TEXT("[ScenoCore] Service '%s' introuvable."), *ServiceId.ToString());
		return false;
	}

	if (Entry->TypeName != ExpectedTypeName)
	{
		UE_LOG(LogScenoCore, Error,
			TEXT("[ScenoCore] Service '%s' resolu avec un type incompatible : demande '%s', enregistre '%s'."),
			*ServiceId.ToString(), *ExpectedTypeName.ToString(), *Entry->TypeName.ToString());
		return false;
	}

	OutService = Entry->Service;
	return true;
}

bool FScenoServiceRegistry::Contains(FName ServiceId) const
{
	FScopeLock Lock(&Guard);
	return Services.Contains(ServiceId);
}

bool FScenoServiceRegistry::UnregisterService(FName ServiceId)
{
	FScopeLock Lock(&Guard);

	if (Services.Remove(ServiceId) > 0)
	{
		UE_LOG(LogScenoCore, Log, TEXT("[ScenoCore] Service '%s' retire."), *ServiceId.ToString());
		return true;
	}

	UE_LOG(LogScenoCore, Warning, TEXT("[ScenoCore] Retrait impossible : service '%s' absent."), *ServiceId.ToString());
	return false;
}

int32 FScenoServiceRegistry::UnregisterServicesOwnedBy(FName OwnerId)
{
	FScopeLock Lock(&Guard);

	TArray<FName> ToRemove;
	for (const TPair<FName, FScenoServiceEntry>& Pair : Services)
	{
		if (Pair.Value.OwnerId == OwnerId)
		{
			ToRemove.Add(Pair.Key);
		}
	}

	for (const FName& ServiceId : ToRemove)
	{
		Services.Remove(ServiceId);
		UE_LOG(LogScenoCore, Log, TEXT("[ScenoCore] Service '%s' retire (proprietaire '%s')."),
			*ServiceId.ToString(), *OwnerId.ToString());
	}

	return ToRemove.Num();
}


int32 FScenoServiceRegistry::NumServicesOwnedBy(FName OwnerId) const
{
	FScopeLock Lock(&Guard);

	int32 Count = 0;
	for (const TPair<FName, FScenoServiceEntry>& Pair : Services)
	{
		if (Pair.Value.OwnerId == OwnerId)
		{
			++Count;
		}
	}
	return Count;
}

int32 FScenoServiceRegistry::Num() const
{
	FScopeLock Lock(&Guard);
	return Services.Num();
}

void FScenoServiceRegistry::Reset()
{
	FScopeLock Lock(&Guard);
	Services.Reset();
	CurrentOwner = NAME_None;
}

void FScenoServiceRegistry::SetCurrentOwner(FName OwnerId)
{
	FScopeLock Lock(&Guard);
	CurrentOwner = OwnerId;
}

FName FScenoServiceRegistry::GetCurrentOwner() const
{
	FScopeLock Lock(&Guard);
	return CurrentOwner;
}
