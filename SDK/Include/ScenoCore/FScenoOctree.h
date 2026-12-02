// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "FScenoEntityRegistry.h"

/**
 * Octree leger pour les requetes spatiales (point, sphere, boite).
 * Stocke des entites associees a une position monde.
 */
class SCENOCORE_API FScenoOctree
{
public:
	FScenoOctree(const FBox& InBounds, int32 InMaxDepth = 8, int32 InMaxItemsPerNode = 16);

	void Insert(FScenoEntityId Id, const FVector& Position);
	void Remove(FScenoEntityId Id);
	void QuerySphere(const FVector& Center, float Radius, TArray<FScenoEntityId>& OutIds) const;
	void QueryBox(const FBox& Box, TArray<FScenoEntityId>& OutIds) const;
	void QueryRay(const FVector& Origin, const FVector& Direction, float MaxDistance, TArray<FScenoEntityId>& OutIds, float Tolerance = 50.f) const;
	void Clear();

	int32 Num() const { return TotalItems; }

private:
	struct FNode
	{
		FBox Bounds;
		TArray<TPair<FScenoEntityId, FVector>> Items;
		TArray<TUniquePtr<FNode>> Children;
		int32 Depth = 0;
		bool bLeaf = true;
	};

	TUniquePtr<FNode> Root;
	FBox RootBounds;
	int32 MaxDepth;
	int32 MaxItemsPerNode;
	int32 TotalItems = 0;

	void Subdivide(FNode& Node);
	bool IsLeaf(const FNode& Node) const { return Node.bLeaf; }
	void InsertInto(FNode& Node, FScenoEntityId Id, const FVector& Position);
	void QuerySphereNode(const FNode& Node, const FVector& Center, float Radius, TArray<FScenoEntityId>& Out) const;
	void QueryBoxNode(const FNode& Node, const FBox& Box, TArray<FScenoEntityId>& Out) const;
	void QueryRayNode(const FNode& Node, const FVector& Origin, const FVector& Direction, float MaxDistance, float Tolerance, TArray<FScenoEntityId>& Out) const;
};
