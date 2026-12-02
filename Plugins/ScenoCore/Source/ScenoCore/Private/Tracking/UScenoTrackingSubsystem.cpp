// Copyright Epic Games, Inc. All Rights Reserved.

#include "Tracking/UScenoTrackingSubsystem.h"

#include "HAL/FileManager.h"
#include "ILiveLinkClient.h"
#include "Misc/FileHelper.h"
#include "Serialization/Archive.h"
#include "Tracking/RttrpmParser.h"
#include "Tracking/ScenoTrackingLog.h"
#include "Tracking/ScenoUdpReceiver.h"

namespace
{
	/** Calcule moyenne / p99 / max d'un ring de latence. */
	void SummarizeRing(const float* Samples, int32 Count, float& OutMean, float& OutP99, float& OutMax)
	{
		OutMean = 0.f;
		OutP99 = 0.f;
		OutMax = 0.f;
		if (Count <= 0)
		{
			return;
		}

		double Sum = 0.0;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			Sum += Samples[Index];
		}
		OutMean = static_cast<float>(Sum / Count);

		TArray<float> Sorted;
		Sorted.Append(Samples, Count);
		Sorted.Sort();
		const int32 P99Index = FMath::Clamp(static_cast<int32>(FMath::CeilToInt(0.99f * Count)) - 1, 0, Count - 1);
		OutP99 = Sorted[P99Index];
		OutMax = Sorted.Last();
	}

	/** Cle d'un tracker : « PSN.3 », « RTTRPM.2 », « RTTRPM.2.1 » (trackable + tracker). */
	FName MakeTrackerKey(const TCHAR* Prefix, int32 Id, int32 SubId = INDEX_NONE)
	{
		return SubId == INDEX_NONE
			? FName(*FString::Printf(TEXT("%s.%d"), Prefix, Id))
			: FName(*FString::Printf(TEXT("%s.%d.%d"), Prefix, Id, SubId));
	}
}

void UScenoTrackingSubsystem::Initialize(FSubsystemCollectionBase& Collection)
{
	Super::Initialize(Collection);

	Trackers.Reserve(MaxTrackers);
	Binders.SetNum(MaxTrackers);
	PendingApplies.Reserve(MaxTrackers);
	LiveLinkLastSeconds.Init(-1.0, MaxTrackers);

	UE_LOG(LogScenoTracking, Log, TEXT("[ScenoTracking] Sous-systeme initialise (%d trackers max, PSN %d, RTTrPM %d)."),
		MaxTrackers, FScenoPsnParser::DefaultPort, FScenoRttrpmParser::DefaultPort);
}

void UScenoTrackingSubsystem::Deinitialize()
{
	StopRecording();
	StopReplay();
	StopReceivers();
	ShutdownLiveLink();

	Super::Deinitialize();
}

bool UScenoTrackingSubsystem::IsTickable() const
{
	return IsInitialized() && (bReceiversStarted || bReplaying || BoundTrackerCount > 0);
}

TStatId UScenoTrackingSubsystem::GetStatId() const
{
	RETURN_QUICK_DECLARE_CYCLE_STAT(UScenoTrackingSubsystem, STATGROUP_Tickables);
}

bool UScenoTrackingSubsystem::StartReceivers(int32 PsnPort, int32 RttrpmPort)
{
	if (bReceiversStarted)
	{
		return true;
	}

	FString Error;

	PsnReceiver = MakeUnique<FScenoUdpReceiver>(TEXT("Psn"), PsnPort > 0 ? PsnPort : FScenoPsnParser::DefaultPort);
	PsnReceiver->SetDatagramCallback(
		[this](const uint8* Data, int32 Size, double ReceiveSeconds)
		{
			OnPsnDatagram(Data, Size, ReceiveSeconds);
		});
	if (!PsnReceiver->Start(Error))
	{
		UE_LOG(LogScenoTracking, Warning, TEXT("[ScenoTracking] PSN : %s"), *Error);
		PsnReceiver.Reset();
	}

	RttrpmReceiver = MakeUnique<FScenoUdpReceiver>(TEXT("Rttrpm"), RttrpmPort > 0 ? RttrpmPort : FScenoRttrpmParser::DefaultPort);
	RttrpmReceiver->SetDatagramCallback(
		[this](const uint8* Data, int32 Size, double ReceiveSeconds)
		{
			OnRttrpmDatagram(Data, Size, ReceiveSeconds);
		});
	if (!RttrpmReceiver->Start(Error))
	{
		UE_LOG(LogScenoTracking, Warning, TEXT("[ScenoTracking] RTTrPM : %s"), *Error);
		RttrpmReceiver.Reset();
	}

	bReceiversStarted = PsnReceiver.IsValid() || RttrpmReceiver.IsValid();
	UE_LOG(LogScenoTracking, Log, TEXT("[ScenoTracking] Recepteurs : PSN=%s (%d), RTTrPM=%s (%d)."),
		PsnReceiver.IsValid() ? TEXT("ouvert") : TEXT("inactif"),
		PsnReceiver.IsValid() ? PsnReceiver->GetPort() : 0,
		RttrpmReceiver.IsValid() ? TEXT("ouvert") : TEXT("inactif"),
		RttrpmReceiver.IsValid() ? RttrpmReceiver->GetPort() : 0);
	return bReceiversStarted;
}

void UScenoTrackingSubsystem::StopReceivers()
{
	if (PsnReceiver.IsValid())
	{
		PsnReceiver->Stop();
		PsnReceiver.Reset();
	}
	if (RttrpmReceiver.IsValid())
	{
		RttrpmReceiver->Stop();
		RttrpmReceiver.Reset();
	}
	bReceiversStarted = false;
}

void UScenoTrackingSubsystem::SetSourceZUp(bool bInSourceZUp)
{
	bSourceZUp.store(bInSourceZUp, std::memory_order_relaxed);
}

void UScenoTrackingSubsystem::BindTracker(FName Key, TFunction<void(const FTransform&)> Callback)
{
	const int32 Slot = FindOrAddSlot(Key);
	if (!Binders.IsValidIndex(Slot))
	{
		return;
	}

	const bool bWasBound = Binders[Slot] != nullptr;
	const bool bWillBeBound = Callback != nullptr;
	if (!bWasBound && bWillBeBound)
	{
		++BoundTrackerCount;
	}
	else if (bWasBound && !bWillBeBound)
	{
		--BoundTrackerCount;
	}
	Binders[Slot] = MoveTemp(Callback);

	// La pose deja connue est appliquee immediatement : pas d'attente du prochain paquet.
	if (!Binders[Slot])
	{
		return;
	}

	FScopeLock Lock(&DataLock);
	if (Trackers.IsValidIndex(Slot) && Trackers[Slot].bValid)
	{
		Binders[Slot](Trackers[Slot].Sample.ToTransform());
	}
}

int32 UScenoTrackingSubsystem::FindOrAddSlot(FName Key)
{
	FScopeLock Lock(&DataLock);

	if (const int32* Found = TrackerSlots.Find(Key))
	{
		return *Found;
	}

	if (Trackers.Num() >= MaxTrackers)
	{
		return INDEX_NONE;
	}

	const int32 Slot = Trackers.AddDefaulted();
	Trackers[Slot].Sample.Key = Key;
	TrackerSlots.Add(Key, Slot);
	return Slot;
}

void UScenoTrackingSubsystem::OnPsnDatagram(const uint8* Data, int32 Size, double ReceiveSeconds)
{
	FScenoPsnFrame Frame;
	if (!FScenoPsnParser::Parse(Data, Size, Frame))
	{
		if (PsnReceiver.IsValid())
		{
			PsnReceiver->NoteMalformed();
		}
		return;
	}

	if (!Frame.bHasData)
	{
		return;
	}

	const bool bZUp = bSourceZUp.load(std::memory_order_relaxed);

	for (const FScenoPsnTracker& Tracker : Frame.Trackers)
	{
		FScenoTrackedSample Sample;
		Sample.Key = MakeTrackerKey(TEXT("PSN"), Tracker.Id);
		Sample.Name = Tracker.Name;
		Sample.PositionCm = ScenoTracking::PositionToUnreal(Tracker.Position, bZUp);
		Sample.Rotation = ScenoTracking::RotationToUnreal(Tracker.Orientation, bZUp);
		Sample.VelocityCmPerSecond = ScenoTracking::PositionToUnreal(Tracker.Speed, bZUp);
		Sample.ReceiveSeconds = ReceiveSeconds;
		Sample.SourceSeconds = static_cast<double>(Frame.TimestampUsec) / 1000000.0;
		StoreSample(Sample, false);
	}
}

void UScenoTrackingSubsystem::OnRttrpmDatagram(const uint8* Data, int32 Size, double ReceiveSeconds)
{
	FScenoRttrpmFrame Frame;
	if (!FScenoRttrpmParser::Parse(Data, Size, Frame))
	{
		if (RttrpmReceiver.IsValid())
		{
			RttrpmReceiver->NoteMalformed();
		}
		return;
	}

	const bool bZUp = bSourceZUp.load(std::memory_order_relaxed);

	for (const FScenoRttrpmTrackable& Trackable : Frame.Trackables)
	{
		if (!Trackable.bHasPosition)
		{
			continue;
		}

		FScenoTrackedSample Sample;
		Sample.Key = MakeTrackerKey(TEXT("RTTRPM"), Trackable.Id,
			Trackable.TrackerId > 0 ? Trackable.TrackerId : INDEX_NONE);
		Sample.PositionCm = ScenoTracking::PositionToUnreal(Trackable.Position, bZUp);
		Sample.Rotation = Trackable.bHasRotation
			? ScenoTracking::RotationToUnreal(Trackable.Rotation, bZUp)
			: FQuat::Identity;
		Sample.ReceiveSeconds = ReceiveSeconds;
		Sample.SourceSeconds = Frame.TimestampSeconds;
		StoreSample(Sample, false);
	}
}

void UScenoTrackingSubsystem::StoreSample(const FScenoTrackedSample& Sample, bool bFromReplay)
{
	FScopeLock Lock(&DataLock);

	int32 Slot = INDEX_NONE;
	if (const int32* Found = TrackerSlots.Find(Sample.Key))
	{
		Slot = *Found;
	}
	else if (Trackers.Num() < MaxTrackers)
	{
		Slot = Trackers.AddDefaulted();
		TrackerSlots.Add(Sample.Key, Slot);
	}
	else
	{
		return;
	}

	FTrackerState& State = Trackers[Slot];
	State.Sample = Sample;
	State.bValid = true;
	++ModelUpdates;

	if (!bFromReplay)
	{
		PushModelLatency(static_cast<float>((FPlatformTime::Seconds() - Sample.ReceiveSeconds) * 1000.0));
	}

	if (bRecording && RecordingFile.IsValid() && !bFromReplay)
	{
		const FString Line = FString::Printf(
			TEXT("%.6f\t%s\t%.4f\t%.4f\t%.4f\t%.7f\t%.7f\t%.7f\t%.7f\n"),
			Sample.ReceiveSeconds - RecordingStartSeconds, *Sample.Key.ToString(),
			Sample.PositionCm.X, Sample.PositionCm.Y, Sample.PositionCm.Z,
			Sample.Rotation.X, Sample.Rotation.Y, Sample.Rotation.Z, Sample.Rotation.W);
		FTCHARToUTF8 Utf8(*Line);
		RecordingFile->Serialize(const_cast<uint8*>(reinterpret_cast<const uint8*>(Utf8.Get())), Utf8.Length());
		++RecordedSamples;
	}
}

void UScenoTrackingSubsystem::Tick(float DeltaTime)
{
	if (bReplaying)
	{
		AdvanceReplay();
	}

	ApplyToScene(DeltaTime);
}

void UScenoTrackingSubsystem::ApplyToScene(float DeltaTime)
{
	PendingApplies.Reset();
	{
		FScopeLock Lock(&DataLock);
		for (int32 Slot = 0; Slot < Trackers.Num(); ++Slot)
		{
			const FTrackerState& State = Trackers[Slot];
			if (State.bValid)
			{
				FPendingApply& Pending = PendingApplies.AddDefaulted_GetRef();
				Pending.Slot = Slot;
				Pending.Sample = State.Sample;
			}
		}
	}

	if (PendingApplies.Num() == 0)
	{
		return;
	}

	EnsureLiveLink();

	const double Now = FPlatformTime::Seconds();
	const bool bSmooth = SmoothingHalfLifeMs > 0.f;
	const float SmoothAlpha = bSmooth
		? 1.f - FMath::Exp(-DeltaTime * (0.6931472f * 1000.f / SmoothingHalfLifeMs))
		: 1.f;

	for (const FPendingApply& Pending : PendingApplies)
	{
		FVector Position = Pending.Sample.PositionCm;
		if (PredictionMs > 0.f)
		{
			Position += Pending.Sample.VelocityCmPerSecond * (PredictionMs / 1000.f);
		}
		FQuat Rotation = Pending.Sample.Rotation;

		if (bSmooth)
		{
			FTransform& Smoothed = SmoothedTransforms[Pending.Slot];
			if (bSmoothedValid[Pending.Slot])
			{
				Smoothed.SetLocation(FMath::Lerp(Smoothed.GetLocation(), Position, SmoothAlpha));
				Smoothed.SetRotation(FQuat::Slerp(Smoothed.GetRotation(), Rotation, SmoothAlpha).GetNormalized());
			}
			else
			{
				Smoothed = FTransform(Rotation, Position);
				bSmoothedValid[Pending.Slot] = true;
			}
			Position = Smoothed.GetLocation();
			Rotation = Smoothed.GetRotation();
		}
		else
		{
			bSmoothedValid[Pending.Slot] = false;
		}

		const FTransform Transform(Rotation, Position);

		// Statistiques de scene et diffusion : seuls les trackers lies a une action.
		if (Binders.IsValidIndex(Pending.Slot) && Binders[Pending.Slot])
		{
			Binders[Pending.Slot](Transform);
			++SceneUpdates;
			PushSceneLatency(static_cast<float>((Now - Pending.Sample.ReceiveSeconds) * 1000.0));
			OnTrackerUpdated.Broadcast(Pending.Sample.Key, Transform);
		}

		// Une pose non rafraichie n'est pas republiee : une frame Live Link par nouvelle pose.
		if (LiveLinkSource.IsValid()
			&& LiveLinkLastSeconds.IsValidIndex(Pending.Slot)
			&& LiveLinkLastSeconds[Pending.Slot] != Pending.Sample.ReceiveSeconds)
		{
			// Horodatage de reception : le consommateur Live Link voit la latence du flux.
			LiveLinkSource->PublishTransform(Pending.Sample.Key, Transform, Pending.Sample.ReceiveSeconds);
			LiveLinkLastSeconds[Pending.Slot] = Pending.Sample.ReceiveSeconds;
			++LiveLinkFrames;
		}
	}
}

void UScenoTrackingSubsystem::EnsureLiveLink()
{
	if (!bPublishToLiveLink || LiveLinkSource.IsValid())
	{
		return;
	}

	ILiveLinkClient* Client = FScenoLiveLinkSource::GetLiveLinkClient();
	if (Client == nullptr)
	{
		return;
	}

	LiveLinkSource = MakeShared<FScenoLiveLinkSource>();
	Client->AddSource(LiveLinkSource);
	UE_LOG(LogScenoTracking, Log, TEXT("[ScenoTracking] Source Live Link ajoutee."));
}

void UScenoTrackingSubsystem::ShutdownLiveLink()
{
	if (!LiveLinkSource.IsValid())
	{
		return;
	}

	if (ILiveLinkClient* Client = FScenoLiveLinkSource::GetLiveLinkClient())
	{
		Client->RemoveSource(LiveLinkSource.ToSharedRef());
	}
	LiveLinkSource.Reset();
}

void UScenoTrackingSubsystem::PushModelLatency(float Milliseconds)
{
	ModelLatency[ModelLatencyWrite] = Milliseconds;
	ModelLatencyWrite = (ModelLatencyWrite + 1) % LatencyRingSize;
	ModelLatencyCount = FMath::Min(ModelLatencyCount + 1, LatencyRingSize);
}

void UScenoTrackingSubsystem::PushSceneLatency(float Milliseconds)
{
	SceneLatency[SceneLatencyWrite] = Milliseconds;
	SceneLatencyWrite = (SceneLatencyWrite + 1) % LatencyRingSize;
	SceneLatencyCount = FMath::Min(SceneLatencyCount + 1, LatencyRingSize);
}

FTransform UScenoTrackingSubsystem::GetTrackerTransform(FName Key, bool& bOutValid) const
{
	FScopeLock Lock(&DataLock);

	bOutValid = false;
	if (const int32* Found = TrackerSlots.Find(Key))
	{
		if (Trackers.IsValidIndex(*Found) && Trackers[*Found].bValid)
		{
			bOutValid = true;
			return Trackers[*Found].Sample.ToTransform();
		}
	}
	return FTransform::Identity;
}

int32 UScenoTrackingSubsystem::GetTrackerCount() const
{
	FScopeLock Lock(&DataLock);

	int32 Count = 0;
	for (const FTrackerState& State : Trackers)
	{
		Count += State.bValid ? 1 : 0;
	}
	return Count;
}

FName UScenoTrackingSubsystem::GetFirstTrackerKey() const
{
	FScopeLock Lock(&DataLock);

	for (const FTrackerState& State : Trackers)
	{
		if (State.bValid)
		{
			return State.Sample.Key;
		}
	}
	return NAME_None;
}

FScenoTrackingStats UScenoTrackingSubsystem::GetStats() const
{
	FScopeLock Lock(&DataLock);
	return GetStatsUnlocked();
}

FScenoTrackingStats UScenoTrackingSubsystem::GetStatsUnlocked() const
{
	FScenoTrackingStats Stats;
	Stats.ActiveTrackers = 0;
	for (const FTrackerState& State : Trackers)
	{
		Stats.ActiveTrackers += State.bValid ? 1 : 0;
	}

	Stats.PsnPackets = PsnReceiver.IsValid() ? static_cast<int64>(PsnReceiver->GetPackets()) : 0;
	Stats.RttrpmPackets = RttrpmReceiver.IsValid() ? static_cast<int64>(RttrpmReceiver->GetPackets()) : 0;
	Stats.MalformedPackets = (PsnReceiver.IsValid() ? static_cast<int64>(PsnReceiver->GetMalformedPackets()) : 0)
		+ (RttrpmReceiver.IsValid() ? static_cast<int64>(RttrpmReceiver->GetMalformedPackets()) : 0);
	Stats.ModelUpdates = ModelUpdates;
	Stats.SceneUpdates = SceneUpdates;
	Stats.BoundTrackers = BoundTrackerCount;
	Stats.bRecording = bRecording;
	Stats.bReplaying = bReplaying;
	Stats.RecordedSamples = RecordedSamples;
	Stats.ReplayedSamples = ReplayedSamples;
	Stats.LiveLinkSubjects = LiveLinkSource.IsValid() ? LiveLinkSource->GetPublishedSubjectCount() : 0;
	Stats.LiveLinkFrames = LiveLinkFrames;

	SummarizeRing(ModelLatency, ModelLatencyCount, Stats.ModelLatencyMeanMs, Stats.ModelLatencyP99Ms, Stats.ModelLatencyMaxMs);
	SummarizeRing(SceneLatency, SceneLatencyCount, Stats.SceneLatencyMeanMs, Stats.SceneLatencyP99Ms, Stats.SceneLatencyMaxMs);
	return Stats;
}

void UScenoTrackingSubsystem::ResetStats()
{
	FScopeLock Lock(&DataLock);

	ModelLatencyWrite = 0;
	ModelLatencyCount = 0;
	SceneLatencyWrite = 0;
	SceneLatencyCount = 0;
	ModelUpdates = 0;
	SceneUpdates = 0;
	RecordedSamples = 0;
	LiveLinkFrames = 0;
}

bool UScenoTrackingSubsystem::StartRecording(const FString& Path)
{
	StopRecording();

	const FString Directory = FPaths::GetPath(Path);
	if (!Directory.IsEmpty())
	{
		IFileManager::Get().MakeDirectory(*Directory, true);
	}

	RecordingFile.Reset(IFileManager::Get().CreateFileWriter(*Path));
	if (!RecordingFile.IsValid())
	{
		UE_LOG(LogScenoTracking, Warning, TEXT("[ScenoTracking] Enregistrement impossible : %s"), *Path);
		return false;
	}

	FScopeLock Lock(&DataLock);
	RecordingStartSeconds = FPlatformTime::Seconds();
	RecordedSamples = 0;
	bRecording = true;
	UE_LOG(LogScenoTracking, Log, TEXT("[ScenoTracking] Enregistrement demarre : %s"), *Path);
	return true;
}

void UScenoTrackingSubsystem::StopRecording()
{
	{
		FScopeLock Lock(&DataLock);
		if (!bRecording)
		{
			return;
		}
		bRecording = false;
		if (RecordingFile.IsValid())
		{
			RecordingFile->Flush();
			RecordingFile.Reset();
		}
	}

	UE_LOG(LogScenoTracking, Log, TEXT("[ScenoTracking] Enregistrement arrete."));
}

bool UScenoTrackingSubsystem::StartReplay(const FString& Path)
{
	StopReplay();

	TArray<FString> Lines;
	if (!FFileHelper::LoadFileToStringArray(Lines, *Path))
	{
		UE_LOG(LogScenoTracking, Warning, TEXT("[ScenoTracking] Rejeu impossible (fichier absent) : %s"), *Path);
		return false;
	}

	ReplaySamples.Reset();
	for (const FString& Line : Lines)
	{
		TArray<FString> Fields;
		Line.ParseIntoArray(Fields, TEXT("\t"), true);
		if (Fields.Num() < 9)
		{
			continue;
		}

		FReplaySample Entry;
		Entry.Time = FCString::Atod(*Fields[0]);
		Entry.Sample.Key = FName(*Fields[1]);
		Entry.Sample.PositionCm = FVector(FCString::Atod(*Fields[2]), FCString::Atod(*Fields[3]), FCString::Atod(*Fields[4]));
		Entry.Sample.Rotation = FQuat(FCString::Atod(*Fields[5]), FCString::Atod(*Fields[6]),
			FCString::Atod(*Fields[7]), FCString::Atod(*Fields[8])).GetNormalized();
		ReplaySamples.Add(MoveTemp(Entry));
	}

	if (ReplaySamples.Num() == 0)
	{
		UE_LOG(LogScenoTracking, Warning, TEXT("[ScenoTracking] Rejeu : aucune pose dans %s"), *Path);
		return false;
	}

	ReplaySamples.Sort([](const FReplaySample& A, const FReplaySample& B) { return A.Time < B.Time; });

	ReplayCursor = 0;
	ReplayedSamples = 0;
	ReplayStartSeconds = FPlatformTime::Seconds();
	bReplaying = true;
	UE_LOG(LogScenoTracking, Log, TEXT("[ScenoTracking] Rejeu de %d poses (%.2f s) : %s"),
		ReplaySamples.Num(), ReplaySamples.Last().Time, *Path);
	return true;
}

void UScenoTrackingSubsystem::StopReplay()
{
	if (!bReplaying)
	{
		return;
	}

	bReplaying = false;
	ReplaySamples.Reset();
	ReplayCursor = 0;
	UE_LOG(LogScenoTracking, Log, TEXT("[ScenoTracking] Rejeu arrete."));
}

void UScenoTrackingSubsystem::AdvanceReplay()
{
	const double Now = FPlatformTime::Seconds();
	const double Elapsed = Now - ReplayStartSeconds;

	while (ReplayCursor < ReplaySamples.Num() && ReplaySamples[ReplayCursor].Time <= Elapsed)
	{
		FScenoTrackedSample Sample = ReplaySamples[ReplayCursor].Sample;
		Sample.ReceiveSeconds = Now;
		Sample.SourceSeconds = ReplaySamples[ReplayCursor].Time;
		StoreSample(Sample, true);
		++ReplayCursor;
		++ReplayedSamples;
	}

	if (ReplayCursor >= ReplaySamples.Num())
	{
		StopReplay();
	}
}
