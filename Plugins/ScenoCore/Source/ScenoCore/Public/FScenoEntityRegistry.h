// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "FScenoEntityRegistry.generated.h"

/** Identifiant monotone d'une entite de scene. Jamais reutilise. */
USTRUCT(BlueprintType)
struct SCENOCORE_API FScenoEntityId
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite) int64 Value = 0;

	bool IsValid() const { return Value != 0; }
	bool operator==(const FScenoEntityId& Other) const { return Value == Other.Value; }
	bool operator!=(const FScenoEntityId& Other) const { return Value != Other.Value; }
	friend uint32 GetTypeHash(const FScenoEntityId& Id) { return GetTypeHash(Id.Value); }
};

/** Transform local d'une entite. */
USTRUCT(BlueprintType)
struct SCENOCORE_API FScenoTransform
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite) FVector Location = FVector::ZeroVector;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FQuat Rotation = FQuat::Identity;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FVector Scale = FVector::OneVector;

	FTransform ToFTransform() const { return FTransform(Rotation, Location, Scale); }
};

/**
 * Registre ECS leger : entites, hierarchie parent/enfant, transform monde cache.
 */
class SCENOCORE_API FScenoEntityRegistry
{
public:
	FScenoEntityRegistry() = default;

	FScenoEntityId Create(const FScenoTransform& LocalTransform, FScenoEntityId Parent = FScenoEntityId());

	void Destroy(FScenoEntityId Id);

	bool SetParent(FScenoEntityId Child, FScenoEntityId Parent);

	bool GetLocalTransform(FScenoEntityId Id, FScenoTransform& OutTransform) const;
	bool SetLocalTransform(FScenoEntityId Id, const FScenoTransform& Transform);

	FTransform GetWorldTransform(FScenoEntityId Id);

	TArray<FScenoEntityId> GetChildren(FScenoEntityId Id) const;

	bool IsValid(FScenoEntityId Id) const { return Entities.Contains(Id); }

	int32 Num() const { return Entities.Num(); }

	void InvalidateTransform(FScenoEntityId Id);

private:
	struct FEntityRecord
	{
		FScenoTransform Local;
		FScenoEntityId Parent;
		TArray<FScenoEntityId> Children;
		mutable FTransform CachedWorld;
		mutable bool bWorldDirty = true;
	};

	TMap<FScenoEntityId, FEntityRecord> Entities;
	int64 NextId = 1;

	bool WouldCreateCycle(FScenoEntityId Child, FScenoEntityId NewParent) const;
	FTransform ComputeWorldTransform(FScenoEntityId Id) const;
};
