// Copyright Epic Games, Inc. All Rights Reserved.

#include "Binding/ScenoSelection.h"

void FScenoSelection::Notify()
{
	++ChangeCount;
	Changed.Broadcast(*this);
}

void FScenoSelection::Select(const FString& EntityId)
{
	if (EntityId.IsEmpty())
	{
		Clear();
		return;
	}
	if (Selected.Num() == 1 && Selected[0].Equals(EntityId, ESearchCase::CaseSensitive))
	{
		// Deja seule selectionnee : aucune notification, aucun changement d'etat.
		return;
	}
	Selected.Reset();
	Selected.Add(EntityId);
	Notify();
}

void FScenoSelection::Add(const FString& EntityId)
{
	if (EntityId.IsEmpty() || Selected.Contains(EntityId))
	{
		return;
	}
	Selected.Add(EntityId);
	Notify();
}

void FScenoSelection::Remove(const FString& EntityId)
{
	if (Selected.Remove(EntityId) > 0)
	{
		// Le focus retombe naturellement sur la derniere entite restante.
		Notify();
	}
}

void FScenoSelection::Toggle(const FString& EntityId)
{
	if (EntityId.IsEmpty())
	{
		return;
	}
	if (Selected.Contains(EntityId))
	{
		Remove(EntityId);
	}
	else
	{
		Add(EntityId);
	}
}

void FScenoSelection::Set(const TArray<FString>& EntityIds)
{
	TArray<FString> Clean;
	Clean.Reserve(EntityIds.Num());
	for (const FString& Id : EntityIds)
	{
		if (!Id.IsEmpty() && !Clean.Contains(Id))
		{
			Clean.Add(Id);
		}
	}

	if (Clean == Selected)
	{
		return;
	}
	Selected = MoveTemp(Clean);
	Notify();
}

void FScenoSelection::Clear()
{
	if (Selected.Num() == 0)
	{
		return;
	}
	Selected.Reset();
	Notify();
}

FString FScenoSelection::Describe() const
{
	return FString::Printf(TEXT("selection=%d focus=%s"), Selected.Num(),
		Selected.Num() > 0 ? *Selected.Last() : TEXT("aucun"));
}
