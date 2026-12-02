// Copyright Epic Games, Inc. All Rights Reserved.

#include "Patch/ScenoPatchAllocator.h"

FScenoPatchAllocator::FScenoPatchAllocator(int32 InFirstUniverse, int32 InLastUniverse)
	: FirstUniverse(FMath::Max(1, InFirstUniverse))
	, LastUniverse(FMath::Max(FMath::Max(1, InFirstUniverse), InLastUniverse))
{
	Clear();
}

void FScenoPatchAllocator::Clear()
{
	const int32 Universes = LastUniverse - FirstUniverse + 1;
	Used.Reset();
	Used.SetNumZeroed(FMath::Max(0, Universes) * SlotsPerUniverse);
}

bool FScenoPatchAllocator::InRange(int32 Universe) const
{
	return Universe >= FirstUniverse && Universe <= LastUniverse;
}

int32 FScenoPatchAllocator::EffectiveFootprint(int32 Footprint)
{
	return FMath::Clamp(Footprint <= 0 ? 1 : Footprint, 1, SlotsPerUniverse);
}

bool FScenoPatchAllocator::Occupy(int32 Universe, int32 Address, int32 Footprint)
{
	const int32 Size = EffectiveFootprint(Footprint);
	if (!InRange(Universe) || Address < 1 || Address + Size - 1 > SlotsPerUniverse)
	{
		return false;
	}

	const int32 Base = (Universe - FirstUniverse) * SlotsPerUniverse;
	for (int32 Offset = 0; Offset < Size; ++Offset)
	{
		Used[Base + Address - 1 + Offset] = 1;
	}
	return true;
}

bool FScenoPatchAllocator::IsFree(int32 Universe, int32 Address, int32 Footprint) const
{
	const int32 Size = EffectiveFootprint(Footprint);
	if (!InRange(Universe) || Address < 1 || Address + Size - 1 > SlotsPerUniverse)
	{
		return false;
	}

	const int32 Base = (Universe - FirstUniverse) * SlotsPerUniverse;
	for (int32 Offset = 0; Offset < Size; ++Offset)
	{
		if (Used[Base + Address - 1 + Offset] != 0)
		{
			return false;
		}
	}
	return true;
}

bool FScenoPatchAllocator::FindFree(int32 Footprint, int32& OutUniverse, int32& OutAddress, bool bOccupy)
{
	const int32 Size = EffectiveFootprint(Footprint);
	for (int32 Universe = FirstUniverse; Universe <= LastUniverse; ++Universe)
	{
		for (int32 Address = 1; Address + Size - 1 <= SlotsPerUniverse; ++Address)
		{
			if (IsFree(Universe, Address, Size))
			{
				OutUniverse = Universe;
				OutAddress = Address;
				if (bOccupy)
				{
					Occupy(Universe, Address, Size);
				}
				return true;
			}
		}
	}
	OutUniverse = 0;
	OutAddress = 0;
	return false;
}

TArray<FScenoPatchAssignment> FScenoPatchAllocator::AutoPatch(const TArray<FScenoPatchSlot>& Requests)
{
	TArray<FScenoPatchAssignment> Assignments;
	Assignments.Reserve(Requests.Num());

	for (const FScenoPatchSlot& Request : Requests)
	{
		FScenoPatchAssignment Assignment;
		Assignment.FixtureId = Request.FixtureId;

		int32 Universe = 0;
		int32 Address = 0;
		if (FindFree(Request.Footprint, Universe, Address, true))
		{
			Assignment.Universe = Universe;
			Assignment.Address = Address;
			Assignment.bAssigned = true;
		}
		else
		{
			Assignment.Reason = FString::Printf(
				TEXT("plus de place pour %d canal(aux) dans les univers %d..%d"),
				EffectiveFootprint(Request.Footprint), FirstUniverse, LastUniverse);
		}
		Assignments.Add(MoveTemp(Assignment));
	}

	return Assignments;
}

bool FScenoPatchAllocator::Overlaps(int32 LeftAddress, int32 LeftFootprint,
	int32 RightAddress, int32 RightFootprint)
{
	const int32 LeftEnd = LeftAddress + EffectiveFootprint(LeftFootprint) - 1;
	const int32 RightEnd = RightAddress + EffectiveFootprint(RightFootprint) - 1;
	return LeftAddress <= RightEnd && RightAddress <= LeftEnd;
}

TArray<FString> FScenoPatchAllocator::Conflicts(const TArray<FScenoPatchSlot>& Fixtures)
{
	// Balayage par univers : un seul passage par canal suffit pour reperer les chevauchements,
	// y compris partiels (deux footprints qui se recouvrent sans partager la meme adresse).
	TMap<int32, TArray<int32>> ByUniverse;
	for (int32 Index = 0; Index < Fixtures.Num(); ++Index)
	{
		ByUniverse.FindOrAdd(Fixtures[Index].Universe).Add(Index);
	}

	TArray<FString> Conflicting;
	for (const TPair<int32, TArray<int32>>& Pair : ByUniverse)
	{
		const TArray<int32>& Indices = Pair.Value;
		for (int32 Left = 0; Left < Indices.Num(); ++Left)
		{
			for (int32 Right = Left + 1; Right < Indices.Num(); ++Right)
			{
				const FScenoPatchSlot& A = Fixtures[Indices[Left]];
				const FScenoPatchSlot& B = Fixtures[Indices[Right]];
				if (Overlaps(A.Address, A.Footprint, B.Address, B.Footprint))
				{
					Conflicting.AddUnique(A.FixtureId);
					Conflicting.AddUnique(B.FixtureId);
				}
			}
		}
	}

	Conflicting.Sort();
	return Conflicting;
}
