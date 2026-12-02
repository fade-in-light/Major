// Copyright Epic Games, Inc. All Rights Reserved.

#include "Net/ScenoDmxBuffer.h"

uint8 FScenoDmxUniverse::GetSlot(int32 Address1Based) const
{
	if (Address1Based < 1 || Address1Based > NumSlots)
	{
		return 0;
	}
	return Slots[Address1Based - 1];
}

bool FScenoDmxBuffer::Write(int32 Universe, const uint8* Data, int32 Count, uint32 Sequence,
	EScenoDmxProtocol Source, double TimestampSeconds)
{
	if (Universe < 0 || Universe >= MaxUniverses || Data == nullptr || Count <= 0)
	{
		return false;
	}

	FUniverseSlot& Slot = Universes[Universe];

	// Ecriture dans la trame inactive : la trame lue par le rendu n'est jamais touchee.
	const int32 Inactive = 1 - Slot.Active.load(std::memory_order_relaxed);
	FScenoDmxUniverse& Target = Slot.Buffers[Inactive];

	const int32 Clamped = FMath::Min(Count, FScenoDmxUniverse::MaxSlots);
	FMemory::Memzero(Target.Slots, FScenoDmxUniverse::MaxSlots);
	FMemory::Memcpy(Target.Slots, Data, static_cast<SIZE_T>(Clamped));

	Target.NumSlots = Clamped;
	Target.Sequence = Sequence & 0xFF;
	Target.TimestampSeconds = TimestampSeconds;
	Target.Source = Source;
	Target.bValid = true;

	// Perte de sequence : 0 signifie "non renseigne" (Art-Net autorise la desactivation),
	// il remet donc le suivi a zero au lieu de compter un trou.
	const uint32 Current = Sequence & 0xFF;
	if (Current != 0 && Slot.LastSequence != 0)
	{
		const uint32 Missing = (Current - (Slot.LastSequence + 1)) & 0xFF;
		if (Missing != 0)
		{
			LostSequences.fetch_add(Missing, std::memory_order_relaxed);
		}
	}
	Slot.LastSequence = Current;

	Slot.Active.store(Inactive, std::memory_order_release);
	WriteCount.fetch_add(1, std::memory_order_relaxed);
	return true;
}

bool FScenoDmxBuffer::Read(int32 Universe, FScenoDmxUniverse& Out) const
{
	if (Universe < 0 || Universe >= MaxUniverses)
	{
		return false;
	}

	const FUniverseSlot& Slot = Universes[Universe];
	for (int32 Attempt = 0; Attempt < 4; ++Attempt)
	{
		const int32 Index = Slot.Active.load(std::memory_order_acquire);
		Out = Slot.Buffers[Index];

		// L'index n'a pas bouge : la copie porte sur une trame complete.
		if (Slot.Active.load(std::memory_order_acquire) == Index)
		{
			ReadCount.fetch_add(1, std::memory_order_relaxed);
			return Out.bValid;
		}
		TornReadCount.fetch_add(1, std::memory_order_relaxed);
	}

	return false;
}

bool FScenoDmxBuffer::ReadSlot(int32 Universe, int32 Address1Based, uint8& OutValue) const
{
	FScenoDmxUniverse Snapshot;
	if (!Read(Universe, Snapshot))
	{
		return false;
	}
	OutValue = Snapshot.GetSlot(Address1Based);
	return true;
}

bool FScenoDmxBuffer::IsUniverseValid(int32 Universe) const
{
	if (Universe < 0 || Universe >= MaxUniverses)
	{
		return false;
	}
	const FUniverseSlot& Slot = Universes[Universe];
	return Slot.Buffers[Slot.Active.load(std::memory_order_acquire)].bValid;
}

int32 FScenoDmxBuffer::GetValidUniverseCount() const
{
	int32 Count = 0;
	for (int32 Index = 0; Index < MaxUniverses; ++Index)
	{
		if (IsUniverseValid(Index))
		{
			++Count;
		}
	}
	return Count;
}
