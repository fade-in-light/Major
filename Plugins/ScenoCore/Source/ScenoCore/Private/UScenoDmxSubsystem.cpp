// Copyright Epic Games, Inc. All Rights Reserved.

#include "UScenoDmxSubsystem.h"
#include "ScenoLogs.h"

#include "Engine/World.h"
#include "Net/ArtNetReceiver.h"
#include "Net/ScenoDmxLog.h"
#include "Net/SacnReceiver.h"
#include "Stats/Stats.h"

namespace
{
	/** Taille du ring de latence reception -> scene (10 min a 120 Hz). */
	constexpr int32 LatencyRingSize = 65536;
}

void UScenoDmxSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	Buffer = MakeUnique<FScenoDmxBuffer>();
	LatencySamples.SetNumUninitialized(LatencyRingSize);
	HotCounts[0].store(0, std::memory_order_relaxed);
	HotCounts[1].store(0, std::memory_order_relaxed);
	HotActive.store(0, std::memory_order_relaxed);
	for (int32 Index = 0; Index < MaxTargets; ++Index)
	{
		HotValues[Index].store(0, std::memory_order_relaxed);
		HotTimestamps[Index].store(0.0, std::memory_order_relaxed);
	}
	ResetStats();

	UE_LOG(LogScenoPatch, Log, TEXT("[ScenoDmx] Sous-systeme initialise (%d univers max, %d cibles)."),
		FScenoDmxBuffer::MaxUniverses, MaxTargets);
}

void UScenoDmxSubsystem::Deinitialize()
{
	StopReceivers();
	Buffer.Reset();
	Targets.Reset();
	TargetIds.Reset();
	TargetValues.Reset();
	Super::Deinitialize();
}

bool UScenoDmxSubsystem::StartReceivers()
{
	if (bReceiversStarted)
	{
		return true;
	}

	if (!Buffer.IsValid())
	{
		Buffer = MakeUnique<FScenoDmxBuffer>();
	}

	SacnReceiver = MakeUnique<FScenoSacnReceiver>(*Buffer, FirstUniverse, UniverseCount);
	ArtNetReceiver = MakeUnique<FScenoArtNetReceiver>(*Buffer, FirstUniverse, UniverseCount);

	// Application au modele depuis le thread de reception : independante du framerate.
	SacnReceiver->SetFrameCallback([this](int32 BufferIndex, const uint8* Slots, int32 Count, double ReceiveSeconds)
	{
		OnReceivedFrame(BufferIndex, Slots, Count, ReceiveSeconds);
	});
	ArtNetReceiver->SetFrameCallback([this](int32 BufferIndex, const uint8* Slots, int32 Count, double ReceiveSeconds)
	{
		OnReceivedFrame(BufferIndex, Slots, Count, ReceiveSeconds);
	});

	FString Error;
	bool bAnyStarted = false;

	if (SacnReceiver->Start(Error))
	{
		bAnyStarted = true;
	}
	else
	{
		UE_LOG(LogScenoPatch, Error, TEXT("[ScenoDmx] sACN non demarre : %s"), *Error);
	}

	Error.Reset();
	if (ArtNetReceiver->Start(Error))
	{
		bAnyStarted = true;
	}
	else
	{
		UE_LOG(LogScenoPatch, Error, TEXT("[ScenoDmx] Art-Net non demarre : %s"), *Error);
	}

	bReceiversStarted = bAnyStarted;
	if (!bAnyStarted)
	{
		return false;
	}

	UE_LOG(LogScenoPatch, Log,
		TEXT("[ScenoDmx] Reception active : sACN 5568 (%d groupe(s) multicast), Art-Net 6454."),
		SacnReceiver->GetJoinedGroupCount());
	return true;
}

void UScenoDmxSubsystem::StopReceivers()
{
	if (SacnReceiver.IsValid())
	{
		SacnReceiver->Stop();
		SacnReceiver.Reset();
	}
	if (ArtNetReceiver.IsValid())
	{
		ArtNetReceiver->Stop();
		ArtNetReceiver.Reset();
	}
	bReceiversStarted = false;
}

int32 UScenoDmxSubsystem::EnsureTarget(FName Target, int32 Universe, int32 Address)
{
	if (const int32* Found = TargetIds.Find(Target))
	{
		return *Found;
	}

	if (Targets.Num() >= MaxTargets)
	{
		UE_LOG(LogScenoPatch, Error, TEXT("[ScenoDmx] Plus de cible disponible (%d max)."), MaxTargets);
		return INDEX_NONE;
	}

	const int32 Id = Targets.Num();
	FChannelTarget& NewTarget = Targets.AddDefaulted_GetRef();
	NewTarget.Name = Target;
	NewTarget.Universe = Universe;
	NewTarget.Address = Address;

	TargetIds.Add(Target, Id);
	TargetValues.Add(Target, 0);
	return Id;
}

void UScenoDmxSubsystem::MapChannel(int32 Universe, int32 Address, FName Target)
{
	if (Target.IsNone() || Address < 1 || Address > FScenoDmxUniverse::MaxSlots)
	{
		return;
	}

	const int32 TargetId = EnsureTarget(Target, Universe, Address);
	if (TargetId == INDEX_NONE)
	{
		return;
	}

	// Repatch : la meme cible peut etre deplacee vers un autre (univers, adresse).
	Targets[TargetId].Universe = Universe;
	Targets[TargetId].Address = Address;

	PublishPatches();
}

void UScenoDmxSubsystem::BindTarget(FName Target, TFunction<void(uint8)> Callback)
{
	if (Target.IsNone())
	{
		return;
	}

	for (FChannelTarget& Existing : Targets)
	{
		if (Existing.Name == Target)
		{
			Existing.Binder = MoveTemp(Callback);
			return;
		}
	}

	const int32 Id = EnsureTarget(Target, FirstUniverse, 1);
	if (Id != INDEX_NONE)
	{
		Targets[Id].Binder = MoveTemp(Callback);
	}
}

void UScenoDmxSubsystem::PublishPatches()
{
	// Double buffer des patches : le thread de reception ne voit jamais un tableau en cours
	// de reecriture (l'ancien jeu reste actif tant que le nouveau n'est pas complet).
	const int32 Current = HotActive.load(std::memory_order_acquire);
	const int32 Next = 1 - Current;

	const int32 Count = FMath::Min(Targets.Num(), MaxHotPatches);
	for (int32 Index = 0; Index < Count; ++Index)
	{
		FHotPatch& Entry = HotPatches[Next][Index];
		Entry.UniverseIndex = Targets[Index].Universe - FirstUniverse;
		Entry.Address = Targets[Index].Address;
		Entry.TargetId = Index;
	}

	HotCounts[Next].store(Count, std::memory_order_release);
	HotActive.store(Next, std::memory_order_release);
}

void UScenoDmxSubsystem::ClearPatch()
{
	Targets.Reset();
	TargetIds.Reset();
	TargetValues.Reset();

	HotCounts[0].store(0, std::memory_order_relaxed);
	HotCounts[1].store(0, std::memory_order_relaxed);
	HotActive.store(0, std::memory_order_release);

	for (int32 Index = 0; Index < MaxTargets; ++Index)
	{
		HotValues[Index].store(0, std::memory_order_relaxed);
		HotTimestamps[Index].store(0.0, std::memory_order_relaxed);
		SceneValues[Index] = 0;
		bSceneInitialized[Index] = false;
	}
}

void UScenoDmxSubsystem::OnReceivedFrame(int32 BufferIndex, const uint8* Slots, int32 Count, double ReceiveSeconds)
{
	const int32 Active = HotActive.load(std::memory_order_acquire);
	const int32 NumPatches = HotCounts[Active].load(std::memory_order_acquire);

	for (int32 Index = 0; Index < NumPatches; ++Index)
	{
		const FHotPatch& Entry = HotPatches[Active][Index];
		if (Entry.UniverseIndex != BufferIndex || Entry.TargetId == INDEX_NONE)
		{
			continue;
		}

		// Slot non transmis dans cette trame = 0 (comportement DMX).
		const uint8 Value = (Entry.Address >= 1 && Entry.Address <= Count) ? Slots[Entry.Address - 1] : 0;
		HotValues[Entry.TargetId].store(Value, std::memory_order_release);
		HotTimestamps[Entry.TargetId].store(ReceiveSeconds, std::memory_order_release);
	}
}

int64 UScenoDmxSubsystem::GetModelAppliedFrames() const
{
	int64 Total = 0;
	if (SacnReceiver.IsValid())
	{
		Total += static_cast<int64>(SacnReceiver->GetAppliedFrameCount());
	}
	if (ArtNetReceiver.IsValid())
	{
		Total += static_cast<int64>(ArtNetReceiver->GetAppliedFrameCount());
	}
	return Total;
}

uint8 UScenoDmxSubsystem::GetChannelValue(int32 Universe, int32 Address) const
{
	if (!Buffer.IsValid())
	{
		return 0;
	}

	uint8 Value = 0;
	const int32 BufferIndex = Universe - FirstUniverse;
	if (!Buffer->ReadSlot(BufferIndex, Address, Value))
	{
		return 0;
	}
	return Value;
}

uint8 UScenoDmxSubsystem::GetTargetValue(FName Target) const
{
	if (const uint8* Found = TargetValues.Find(Target))
	{
		return *Found;
	}
	return 0;
}

void UScenoDmxSubsystem::ResetStats()
{
	SceneAppliedFrames = 0;
	LastLatencyMs = 0.f;
	MaxLatencyMs = 0.f;
	LatencyWriteIndex = 0;
	LatencySampleCount = 0;
	for (int32 Index = 0; Index < MaxTargets; ++Index)
	{
		bSceneInitialized[Index] = false;
	}
}

void UScenoDmxSubsystem::Tick(float DeltaTime)
{
	// Le tick du sous-systeme tickable ne fait que verifier l'initialisation : on ne fait ici
	// que pousser le modele vers la scene.
	SyncTargets();
}

void UScenoDmxSubsystem::SyncTargets()
{
	if (Targets.Num() == 0)
	{
		return;
	}

	const double Now = FPlatformTime::Seconds();

	for (int32 Id = 0; Id < Targets.Num(); ++Id)
	{
		FChannelTarget& Target = Targets[Id];
		const uint8 Value = HotValues[Id].load(std::memory_order_acquire);

		if (bSceneInitialized[Id] && SceneValues[Id] == Value)
		{
			continue;
		}

		bSceneInitialized[Id] = true;
		SceneValues[Id] = Value;
		TargetValues.FindOrAdd(Target.Name) = Value;

		// Latence reception -> effet visible, mesuree sur les changements reels.
		const double AppliedAt = HotTimestamps[Id].load(std::memory_order_acquire);
		if (AppliedAt > 0.0)
		{
			const float LatencyMs = static_cast<float>((Now - AppliedAt) * 1000.0);
			LastLatencyMs = LatencyMs;
			MaxLatencyMs = FMath::Max(MaxLatencyMs, LatencyMs);
			LatencySamples[LatencyWriteIndex] = LatencyMs;
			LatencyWriteIndex = (LatencyWriteIndex + 1) % LatencyRingSize;
			LatencySampleCount = FMath::Min(LatencySampleCount + 1, LatencyRingSize);
		}

		++SceneAppliedFrames;

		if (Target.Binder)
		{
			Target.Binder(Value);
		}
		OnChannelApplied.Broadcast(Target.Name, Target.Universe, Value);
	}
}

FScenoDmxStats UScenoDmxSubsystem::GetStats() const
{
	FScenoDmxStats Stats;
	if (!Buffer.IsValid())
	{
		return Stats;
	}

	Stats.UniversesWithData = Buffer->GetValidUniverseCount();
	Stats.SceneAppliedFrames = static_cast<int64>(SceneAppliedFrames);
	Stats.LostSequences = static_cast<int32>(Buffer->GetLostSequenceCount());
	Stats.TornReads = static_cast<int64>(Buffer->GetTornReadCount());
	Stats.LastLatencyMs = LastLatencyMs;
	Stats.MaxLatencyMs = MaxLatencyMs;
	Stats.BoundTargets = Targets.Num();

	if (SacnReceiver.IsValid())
	{
		const FScenoDmxReceiver::FStats ReceiverStats = SacnReceiver->GetStats();
		Stats.ReceivedPackets += static_cast<int64>(ReceiverStats.Packets);
		Stats.MalformedPackets += static_cast<int64>(ReceiverStats.MalformedPackets);
		Stats.ModelAppliedFrames += static_cast<int64>(ReceiverStats.AppliedFrames);
		Stats.ReceiverCpuSacn = static_cast<float>(ReceiverStats.CpuFraction);
	}
	if (ArtNetReceiver.IsValid())
	{
		const FScenoDmxReceiver::FStats ReceiverStats = ArtNetReceiver->GetStats();
		Stats.ReceivedPackets += static_cast<int64>(ReceiverStats.Packets);
		Stats.MalformedPackets += static_cast<int64>(ReceiverStats.MalformedPackets);
		Stats.ModelAppliedFrames += static_cast<int64>(ReceiverStats.AppliedFrames);
		Stats.ReceiverCpuArtNet = static_cast<float>(ReceiverStats.CpuFraction);
	}

	// Latence reception -> modele : moyenne et p99 sur les echantillons des deux protocoles
	// reunis (et non un maximum des deux moyennes).
	{
		TArray<float> ModelLatencies;
		if (SacnReceiver.IsValid())
		{
			SacnReceiver->GetApplyLatencySamples(ModelLatencies);
		}
		if (ArtNetReceiver.IsValid())
		{
			ArtNetReceiver->GetApplyLatencySamples(ModelLatencies);
		}

		if (ModelLatencies.Num() > 0)
		{
			double Sum = 0.0;
			for (const float Sample : ModelLatencies)
			{
				Sum += Sample;
			}
			Stats.ModelLatencyMeanMs = static_cast<float>(Sum / ModelLatencies.Num());

			ModelLatencies.Sort();
			const int32 P99Index = FMath::Clamp(
				static_cast<int32>(FMath::CeilToInt(0.99f * ModelLatencies.Num())) - 1, 0, ModelLatencies.Num() - 1);
			Stats.ModelLatencyP99Ms = ModelLatencies[P99Index];
			Stats.ModelLatencyMaxMs = ModelLatencies.Last();
		}
	}

	// Latence reception -> scene : moyenne et p99 sur les echantillons disponibles.
	if (LatencySampleCount > 0)
	{
		TArray<float> Sorted;
		Sorted.Reserve(LatencySampleCount);
		for (int32 Index = 0; Index < LatencySampleCount; ++Index)
		{
			Sorted.Add(LatencySamples[Index]);
		}

		double Sum = 0.0;
		for (const float Sample : Sorted)
		{
			Sum += Sample;
		}
		Stats.MeanLatencyMs = static_cast<float>(Sum / Sorted.Num());

		Sorted.Sort();
		const int32 P99Index = FMath::Clamp(
			static_cast<int32>(FMath::CeilToInt(0.99f * Sorted.Num())) - 1, 0, Sorted.Num() - 1);
		Stats.P99LatencyMs = Sorted[P99Index];
	}

	return Stats;
}

TStatId UScenoDmxSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UScenoDmxSubsystem, STATGROUP_Tickables);
}
