// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "FScenoEntityRegistry.h"
#include "FScenoOctree.h"
#include "UScenoSceneSubsystem.generated.h"

DECLARE_DYNAMIC_MULTICAST_DELEGATE(FScenoSceneChangedSignature);

UCLASS()
class SCENOCORE_API UScenoSceneSubsystem : public UWorldSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** Cree une entite avec un transform local et un parent optionnel. */
	UFUNCTION(BlueprintCallable, Category = "Sceno|Scene")
	FScenoEntityId SpawnEntity(const FScenoTransform& LocalTransform, FScenoEntityId Parent = FScenoEntityId());

	/** Supprime une entite et ses enfants. */
	UFUNCTION(BlueprintCallable, Category = "Sceno|Scene")
	void RemoveEntity(FScenoEntityId Id);

	/** Attache un enfant a un parent (refuse les cycles). */
	UFUNCTION(BlueprintCallable, Category = "Sceno|Scene")
	bool AttachEntity(FScenoEntityId Child, FScenoEntityId Parent);

	/** Transform monde d'une entite. */
	UFUNCTION(BlueprintPure, Category = "Sceno|Scene")
	FTransform GetWorldTransform(FScenoEntityId Id);

	/** Requete spatiale : entites dans une sphere. */
	UFUNCTION(BlueprintCallable, Category = "Sceno|Scene")
	TArray<FScenoEntityId> QuerySphere(const FVector& Center, float Radius) const;

	/** Requete spatiale : entites dans une boite. */
	UFUNCTION(BlueprintCallable, Category = "Sceno|Scene")
	TArray<FScenoEntityId> QueryBox(const FBox& Box) const;

	/** Requete spatiale : entites le long d'un rayon (picking). */
	UFUNCTION(BlueprintCallable, Category = "Sceno|Scene")
	TArray<FScenoEntityId> QueryRay(const FVector& Origin, const FVector& Direction, float MaxDistance) const;

	/** Bus d'evenements pour l'etape 12 (reseau / sync). */
	UPROPERTY(BlueprintAssignable, Category = "Sceno|Scene")
	FScenoSceneChangedSignature OnSceneChanged;

	/** Nombre d'entites vivantes. */
	UFUNCTION(BlueprintPure, Category = "Sceno|Scene")
	int32 GetEntityCount() const;

	FScenoEntityRegistry& GetRegistry() { return Registry; }
	const FScenoEntityRegistry& GetRegistry() const { return Registry; }
	FScenoOctree& GetOctree() { return *Octree; }

private:
	FScenoEntityRegistry Registry;
	TUniquePtr<FScenoOctree> Octree;
};
