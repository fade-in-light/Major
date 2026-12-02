// Copyright Epic Games, Inc. All Rights Reserved.

#include "FScenoOctree.h"
#include <functional>

FScenoOctree::FScenoOctree(const FBox& InBounds, int32 InMaxDepth, int32 InMaxItemsPerNode)
	: RootBounds(InBounds)
	, MaxDepth(InMaxDepth)
	, MaxItemsPerNode(InMaxItemsPerNode)
{
	Root = MakeUnique<FNode>();
	Root->Bounds = InBounds;
	Root->Depth = 0;
	Root->bLeaf = true;
}

void FScenoOctree::Subdivide(FNode& Node)
{
	if (Node.Depth >= MaxDepth)
	{
		return;
	}

	const FVector Center = Node.Bounds.GetCenter();
	const FVector Extent = Node.Bounds.GetExtent();

	for (int32 i = 0; i < 8; ++i)
	{
		FVector ChildMin = Node.Bounds.Min;
		FVector ChildMax = Center;

		if (i & 1) { ChildMin.X = Center.X; ChildMax.X = Node.Bounds.Max.X; }
		if (i & 2) { ChildMin.Y = Center.Y; ChildMax.Y = Node.Bounds.Max.Y; }
		if (i & 4) { ChildMin.Z = Center.Z; ChildMax.Z = Node.Bounds.Max.Z; }

		auto Child = MakeUnique<FNode>();
		Child->Bounds = FBox(ChildMin, ChildMax);
		Child->Depth = Node.Depth + 1;
		Child->bLeaf = true;
		Node.Children.Add(MoveTemp(Child));
	}

	Node.bLeaf = false;
}

void FScenoOctree::InsertInto(FNode& Node, FScenoEntityId Id, const FVector& Position)
{
	if (!Node.Bounds.IsInside(Position))
	{
		// Hors limites : on ignore silencieusement (ou on elargirait la racine).
		return;
	}

	if (Node.bLeaf)
	{
		if (Node.Items.Num() < MaxItemsPerNode || Node.Depth >= MaxDepth)
		{
			Node.Items.Add({ Id, Position });
			++TotalItems;
			return;
		}

		// Depassement : on subdivise puis on redistribue (y compris le nouvel item).
		Subdivide(Node);
		TArray<TPair<FScenoEntityId, FVector>> OldItems = MoveTemp(Node.Items);
		Node.Items.Reset();
		for (const auto& Pair : OldItems)
		{
			InsertInto(Node, Pair.Key, Pair.Value);
		}
		InsertInto(Node, Id, Position);
		return;
	}

	for (const auto& Child : Node.Children)
	{
		if (Child->Bounds.IsInside(Position))
		{
			InsertInto(*Child, Id, Position);
			return;
		}
	}
}

void FScenoOctree::Insert(FScenoEntityId Id, const FVector& Position)
{
	if (Root.IsValid())
	{
		InsertInto(*Root, Id, Position);
	}
}

void FScenoOctree::Remove(FScenoEntityId Id)
{
	// Parcours recursif des noeuds pour retirer l'entite des feuilles.
	struct FVisitor
	{
		FScenoEntityId Target;
		int32& Total;
		void Visit(FNode& Node)
		{
			if (Node.bLeaf)
			{
				for (int32 i = Node.Items.Num() - 1; i >= 0; --i)
				{
					if (Node.Items[i].Key == Target)
					{
						Node.Items.RemoveAt(i);
						--Total;
					}
				}
				return;
			}
			for (auto& Child : Node.Children)
			{
				Visit(*Child);
			}
		}
	};

	if (Root.IsValid())
	{
		FVisitor Visitor{ Id, TotalItems };
		Visitor.Visit(*Root);
	}
}

void FScenoOctree::QuerySphereNode(const FNode& Node, const FVector& Center, float Radius, TArray<FScenoEntityId>& Out) const
{
	if (!Node.Bounds.Intersect(FBox(Center - FVector(Radius), Center + FVector(Radius))))
	{
		return;
	}

	if (Node.bLeaf)
	{
		for (const auto& Pair : Node.Items)
		{
			if (FVector::DistSquared(Pair.Value, Center) <= Radius * Radius)
			{
				Out.Add(Pair.Key);
			}
		}
		return;
	}

	for (const auto& Child : Node.Children)
	{
		QuerySphereNode(*Child, Center, Radius, Out);
	}
}

void FScenoOctree::QuerySphere(const FVector& Center, float Radius, TArray<FScenoEntityId>& OutIds) const
{
	OutIds.Reset();
	if (Root.IsValid())
	{
		QuerySphereNode(*Root, Center, Radius, OutIds);
	}
}

void FScenoOctree::QueryBoxNode(const FNode& Node, const FBox& Box, TArray<FScenoEntityId>& Out) const
{
	if (!Node.Bounds.Intersect(Box))
	{
		return;
	}

	if (Node.bLeaf)
	{
		for (const auto& Pair : Node.Items)
		{
			if (Box.IsInside(Pair.Value))
			{
				Out.Add(Pair.Key);
			}
		}
		return;
	}

	for (const auto& Child : Node.Children)
	{
		QueryBoxNode(*Child, Box, Out);
	}
}

void FScenoOctree::QueryBox(const FBox& Box, TArray<FScenoEntityId>& OutIds) const
{
	OutIds.Reset();
	if (Root.IsValid())
	{
		QueryBoxNode(*Root, Box, OutIds);
	}
}

void FScenoOctree::QueryRayNode(const FNode& Node, const FVector& Origin, const FVector& Direction, float MaxDistance, float Tolerance, TArray<FScenoEntityId>& Out) const
{
	// Test d'intersection rayon/AABB du noeud.
	if (!FMath::LineBoxIntersection(Node.Bounds, Origin, Origin + Direction * MaxDistance, Direction))
	{
		return;
	}

	if (Node.bLeaf)
	{
		for (const auto& Pair : Node.Items)
		{
			// Distance point-droite.
			const FVector ToPoint = Pair.Value - Origin;
			const float Proj = FVector::DotProduct(ToPoint, Direction);
			if (Proj < 0.f || Proj > MaxDistance)
			{
				continue;
			}
			const FVector Closest = Origin + Direction * Proj;
			if (FVector::DistSquared(Closest, Pair.Value) <= Tolerance * Tolerance)
			{
				Out.Add(Pair.Key);
			}
		}
		return;
	}

	for (const auto& Child : Node.Children)
	{
		QueryRayNode(*Child, Origin, Direction, MaxDistance, Tolerance, Out);
	}
}

void FScenoOctree::QueryRay(const FVector& Origin, const FVector& Direction, float MaxDistance, TArray<FScenoEntityId>& OutIds, float Tolerance) const
{
	OutIds.Reset();
	if (Root.IsValid())
	{
		QueryRayNode(*Root, Origin, Direction.GetSafeNormal(), MaxDistance, Tolerance, OutIds);
	}
}

void FScenoOctree::Clear()
{
	Root = MakeUnique<FNode>();
	Root->Bounds = RootBounds;
	Root->Depth = 0;
	Root->bLeaf = true;
	TotalItems = 0;
}
