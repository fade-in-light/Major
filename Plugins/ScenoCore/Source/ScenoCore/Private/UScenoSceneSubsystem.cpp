// Copyright Epic Games, Inc. All Rights Reserved.

#include "UScenoSceneSubsystem.h"
#include "ScenoLogs.h"

#include "ScenoCoreLog.h"

void UScenoSceneSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	const FBox Bounds(FVector(-100000.f), FVector(100000.f));
	Octree = MakeUnique<FScenoOctree>(Bounds);
}

void UScenoSceneSubsystem::Deinitialize()
{
	Octree.Reset();
	Super::Deinitialize();
}

FScenoEntityId UScenoSceneSubsystem::SpawnEntity(const FScenoTransform& LocalTransform, FScenoEntityId Parent)
{
	const FScenoEntityId Id = Registry.Create(LocalTransform, Parent);
	const FTransform World = Registry.GetWorldTransform(Id);
	Octree->Insert(Id, World.GetLocation());
	OnSceneChanged.Broadcast();
	UE_LOG(LogScenoScene, Verbose, TEXT("[ScenoScene] entite creee : id=%lld parent=%lld"),
		Id.Value, Parent.Value);
	return Id;
}

void UScenoSceneSubsystem::RemoveEntity(FScenoEntityId Id)
{
	// Retirer du octree l'entite et tous ses descendants avant destruction.
	TArray<FScenoEntityId> ToRemove;
	ToRemove.Add(Id);
	// Parcours en profondeur des enfants.
	TArray<FScenoEntityId> Stack;
	Stack.Add(Id);
	while (Stack.Num() > 0)
	{
		const FScenoEntityId Cur = Stack.Pop();
		for (const FScenoEntityId Child : Registry.GetChildren(Cur))
		{
			ToRemove.Add(Child);
			Stack.Add(Child);
		}
	}
	for (const FScenoEntityId E : ToRemove)
	{
		Octree->Remove(E);
	}
	Registry.Destroy(Id);
	OnSceneChanged.Broadcast();
	UE_LOG(LogScenoScene, Verbose, TEXT("[ScenoScene] entites retirees : id=%lld nombre=%d"),
		Id.Value, ToRemove.Num());
}

bool UScenoSceneSubsystem::AttachEntity(FScenoEntityId Child, FScenoEntityId Parent)
{
	const bool bOk = Registry.SetParent(Child, Parent);
	if (bOk)
	{
		Octree->Remove(Child);
		Octree->Insert(Child, Registry.GetWorldTransform(Child).GetLocation());
		OnSceneChanged.Broadcast();
	}
	return bOk;
}

FTransform UScenoSceneSubsystem::GetWorldTransform(FScenoEntityId Id)
{
	return Registry.GetWorldTransform(Id);
}

TArray<FScenoEntityId> UScenoSceneSubsystem::QuerySphere(const FVector& Center, float Radius) const
{
	TArray<FScenoEntityId> Result;
	if (Octree.IsValid())
	{
		Octree->QuerySphere(Center, Radius, Result);
	}
	return Result;
}

TArray<FScenoEntityId> UScenoSceneSubsystem::QueryBox(const FBox& Box) const
{
	TArray<FScenoEntityId> Result;
	if (Octree.IsValid())
	{
		Octree->QueryBox(Box, Result);
	}
	return Result;
}

TArray<FScenoEntityId> UScenoSceneSubsystem::QueryRay(const FVector& Origin, const FVector& Direction, float MaxDistance) const
{
	TArray<FScenoEntityId> Result;
	if (Octree.IsValid())
	{
		Octree->QueryRay(Origin, Direction, MaxDistance, Result);
	}
	return Result;
}

int32 UScenoSceneSubsystem::GetEntityCount() const
{
	return Registry.Num();
}
