// Copyright Epic Games, Inc. All Rights Reserved.

#include "Binding/ScenoChangeBus.h"

#include "Engine/GameInstance.h"
#include "Kismet/GameplayStatics.h"
#include "ScenoDataLog.h"

const FName FScenoChangeBus::AllChannel(TEXT("All"));

namespace
{
	const TCHAR* EntityKindName(EScenoEntityKind Kind)
	{
		switch (Kind)
		{
		case EScenoEntityKind::Project: return TEXT("Project");
		case EScenoEntityKind::Layer: return TEXT("Layer");
		case EScenoEntityKind::FixtureType: return TEXT("FixtureType");
		case EScenoEntityKind::Fixture: return TEXT("Fixture");
		case EScenoEntityKind::Cable: return TEXT("Cable");
		case EScenoEntityKind::InventoryItem: return TEXT("InventoryItem");
		}
		return TEXT("Unknown");
	}
}

FName FScenoChangeBus::MakeChannel(EScenoEntityKind Kind, const FString& EntityId)
{
	return FName(*FString::Printf(TEXT("%s.%s"), EntityKindName(Kind), *EntityId));
}

FDelegateHandle FScenoChangeBus::Subscribe(FName Channel, FScenoChangeDelegate::FDelegate Delegate)
{
	const FDelegateHandle Handle = Channels.FindOrAdd(Channel).Add(MoveTemp(Delegate));
	if (Handle.IsValid())
	{
		++SubscriberCounts.FindOrAdd(Channel);
	}
	return Handle;
}

void FScenoChangeBus::Unsubscribe(FName Channel, FDelegateHandle Handle)
{
	if (FScenoChangeDelegate* Delegate = Channels.Find(Channel))
	{
		Delegate->Remove(Handle);
		if (int32* Count = SubscriberCounts.Find(Channel))
		{
			*Count = FMath::Max(0, *Count - 1);
		}
	}
}

void FScenoChangeBus::DispatchTo(FName Channel, const FScenoChangeSet& ChangeSet)
{
	const FScenoChangeDelegate* Delegate = Channels.Find(Channel);
	if (Delegate == nullptr)
	{
		return;
	}

	Delegate->Broadcast(ChangeSet);
	DeliveryCount += SubscriberCounts.FindRef(Channel);
}

bool FScenoChangeBus::Publish(const FScenoChangeSet& ChangeSet)
{
	if (!ChangeSet.IsValid())
	{
		// Sans identifiant de transaction l'anti-boucle est impossible, sans entite il n'y a rien
		// a livrer : dans les deux cas le change set est refuse.
		UE_LOG(LogScenoData, Warning, TEXT("[ScenoData] Change set vide ou sans TransactionId ignore."));
		return false;
	}

	if (SeenTransactions.Contains(ChangeSet.TransactionId))
	{
		++EchoSuppressedCount;
		return false;
	}

	SeenTransactions.Add(ChangeSet.TransactionId);
	SeenOrder.Add(ChangeSet.TransactionId);
	if (SeenOrder.Num() > MaxSeenTransactions)
	{
		const FGuid Oldest = SeenOrder[0];
		SeenOrder.RemoveAt(0);
		SeenTransactions.Remove(Oldest);
	}

	++PublishedCount;

	DispatchTo(AllChannel, ChangeSet);

	TSet<FName> DeliveredChannels;
	for (const FScenoEntityEdit& Edit : ChangeSet.Entities)
	{
		const FName Channel = MakeChannel(ChangeSet.Kind, Edit.EntityId);
		if (DeliveredChannels.Contains(Channel))
		{
			continue;
		}
		DeliveredChannels.Add(Channel);
		DispatchTo(Channel, ChangeSet);
	}

	return true;
}

void FScenoChangeBus::ResetStats()
{
	PublishedCount = 0;
	EchoSuppressedCount = 0;
	DeliveryCount = 0;
}

void FScenoChangeBus::ClearSubscriptions()
{
	Channels.Reset();
	SubscriberCounts.Reset();
}

UScenoChangeBus* UScenoChangeBus::Get(const UObject* WorldContextObject)
{
	if (const UGameInstance* GameInstance = UGameplayStatics::GetGameInstance(WorldContextObject))
	{
		return GameInstance->GetSubsystem<UScenoChangeBus>();
	}
	return nullptr;
}
