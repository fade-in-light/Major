// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Tickable.h"
#include "Tracking/PsnParser.h"
#include "Tracking/ScenoLiveLinkSource.h"
#include "Tracking/ScenoTrackingSample.h"
#include "Tracking/ScenoUdpReceiver.h"

#include <atomic>

#include "UScenoTrackingSubsystem.generated.h"

class FArchive;

/** Statistiques du tracking spatial. */
USTRUCT(BlueprintType)
struct FScenoTrackingStats
{
	GENERATED_BODY()

	/** Trackers vus depuis le demarrage des recepteurs. */
	UPROPERTY(BlueprintReadOnly, Category = "Sceno|Tracking")
	int32 ActiveTrackers = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Sceno|Tracking")
	int64 PsnPackets = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Sceno|Tracking")
	int64 RttrpmPackets = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Sceno|Tracking")
	int64 MalformedPackets = 0;

	/** Poses ecrites au modele (thread de reception). */
	UPROPERTY(BlueprintReadOnly, Category = "Sceno|Tracking")
	int64 ModelUpdates = 0;

	/** Poses appliquees aux acteurs (game thread). */
	UPROPERTY(BlueprintReadOnly, Category = "Sceno|Tracking")
	int64 SceneUpdates = 0;

	/** Reception -> modele : moyenne / p99 / max (ms). */
	UPROPERTY(BlueprintReadOnly, Category = "Sceno|Tracking")
	float ModelLatencyMeanMs = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Sceno|Tracking")
	float ModelLatencyP99Ms = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Sceno|Tracking")
	float ModelLatencyMaxMs = 0.f;

	/** Reception -> acteur (effet visible) : moyenne / p99 / max (ms). */
	UPROPERTY(BlueprintReadOnly, Category = "Sceno|Tracking")
	float SceneLatencyMeanMs = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Sceno|Tracking")
	float SceneLatencyP99Ms = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Sceno|Tracking")
	float SceneLatencyMaxMs = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Sceno|Tracking")
	int32 BoundTrackers = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Sceno|Tracking")
	bool bRecording = false;

	UPROPERTY(BlueprintReadOnly, Category = "Sceno|Tracking")
	bool bReplaying = false;

	UPROPERTY(BlueprintReadOnly, Category = "Sceno|Tracking")
	int32 RecordedSamples = 0;

	/** Poses appliquees depuis un enregistrement pendant le dernier rejeu. */
	UPROPERTY(BlueprintReadOnly, Category = "Sceno|Tracking")
	int32 ReplayedSamples = 0;

	/** Sujets publies vers Live Link (0 si le plugin Live Link n'est pas charge). */
	UPROPERTY(BlueprintReadOnly, Category = "Sceno|Tracking")
	int32 LiveLinkSubjects = 0;

	/** Poses poussees vers Live Link (game thread). */
	UPROPERTY(BlueprintReadOnly, Category = "Sceno|Tracking")
	int64 LiveLinkFrames = 0;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_TwoParams(FScenoTrackerUpdated, FName, TrackerKey, FTransform, Transform);

/**
 * Tracking spatial : PSN (port 56565) et RTTrPM (port 56566).
 *
 * Comme pour le DMX, la pose est ecrite dans le modele des sa reception, sur le thread de
 * reception : la latence reception -> modele ne depend pas de la cadence d'image. Le game
 * thread ne fait que pousser le modele vers les acteurs (`BindTracker`), avec prediction
 * courte et lissage optionnels.
 *
 * Cles de tracker : « PSN.<id> » et « RTTRPM.<id> ». Un tracker RTTrPM « ExtendedTrackable »
 * utilise « RTTRPM.<trackable>.<tracker> » pour distinguer plusieurs points d'un meme objet.
 */
UCLASS()
class SCENOCORE_API UScenoTrackingSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	static constexpr int32 MaxTrackers = 256;
	static constexpr int32 LatencyRingSize = 4096;

	//~ USubsystem
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	//~ FTickableGameObject
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override;
	virtual ETickableTickType GetTickableTickType() const override { return ETickableTickType::Conditional; }

	/** Ouvre les sockets PSN et RTTrPM et demarre les threads de reception. */
	UFUNCTION(BlueprintCallable, Category = "Sceno|Tracking")
	bool StartReceivers(int32 PsnPort, int32 RttrpmPort);

	UFUNCTION(BlueprintCallable, Category = "Sceno|Tracking")
	void StopReceivers();

	UFUNCTION(BlueprintPure, Category = "Sceno|Tracking")
	bool AreReceiversRunning() const { return bReceiversStarted; }

	/** Associe une cle de tracker a une action de scene (game thread). */
	void BindTracker(FName Key, TFunction<void(const FTransform&)> Callback);

	/** Pose courante d'un tracker, en repere Unreal (prediction appliquee). */
	UFUNCTION(BlueprintPure, Category = "Sceno|Tracking")
	FTransform GetTrackerTransform(FName Key, bool& bOutValid) const;

	UFUNCTION(BlueprintPure, Category = "Sceno|Tracking")
	int32 GetTrackerCount() const;

	/** Cle du premier tracker vu (utile aux bancs de mesure). */
	UFUNCTION(BlueprintPure, Category = "Sceno|Tracking")
	FName GetFirstTrackerKey() const;

	UFUNCTION(BlueprintPure, Category = "Sceno|Tracking")
	FScenoTrackingStats GetStats() const;

	UFUNCTION(BlueprintCallable, Category = "Sceno|Tracking")
	void ResetStats();

	/** Enregistre les poses recues dans un fichier texte (une ligne par pose). */
	UFUNCTION(BlueprintCallable, Category = "Sceno|Tracking")
	bool StartRecording(const FString& Path);

	UFUNCTION(BlueprintCallable, Category = "Sceno|Tracking")
	void StopRecording();

	/** Rejoue un enregistrement a la cadence d'origine. */
	UFUNCTION(BlueprintCallable, Category = "Sceno|Tracking")
	bool StartReplay(const FString& Path);

	UFUNCTION(BlueprintCallable, Category = "Sceno|Tracking")
	void StopReplay();

	/** Axe vertical des flux sources (PSN Y-up par defaut). */
	void SetSourceZUp(bool bInSourceZUp);

	/** Publie chaque pose vers Live Link quand le plugin est charge. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Tracking")
	bool bPublishToLiveLink = true;

	/** Prediction courte : avance la pose de la vitesse mesuree. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Tracking")
	float PredictionMs = 0.f;

	/** Lissage exponentiel de la pose affichee (0 = desactive), en demi-vie de ms. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Tracking")
	float SmoothingHalfLifeMs = 0.f;

	UPROPERTY(BlueprintAssignable, Category = "Sceno|Tracking")
	FScenoTrackerUpdated OnTrackerUpdated;

private:
	/** Pose courante d'un tracker dans le modele. */
	struct FTrackerState
	{
		FScenoTrackedSample Sample;
		bool bValid = false;
	};

	/** Pose prete a etre appliquee sur le game thread. */
	struct FPendingApply
	{
		int32 Slot = INDEX_NONE;
		FScenoTrackedSample Sample;
	};

	struct FReplaySample
	{
		double Time = 0.0;
		FScenoTrackedSample Sample;
	};

	void OnPsnDatagram(const uint8* Data, int32 Size, double ReceiveSeconds);
	void OnRttrpmDatagram(const uint8* Data, int32 Size, double ReceiveSeconds);

	/** Ecrit une pose dans le modele (thread de reception ou rejeu). */
	void StoreSample(const FScenoTrackedSample& Sample, bool bFromReplay);

	int32 FindOrAddSlot(FName Key);

	void ApplyToScene(float DeltaTime);
	void AdvanceReplay();

	/** Ajoute la source Live Link au premier tick utile (client disponible). */
	void EnsureLiveLink();
	void ShutdownLiveLink();

	void PushModelLatency(float Milliseconds);
	void PushSceneLatency(float Milliseconds);

	FScenoTrackingStats GetStatsUnlocked() const;

	TUniquePtr<FScenoUdpReceiver> PsnReceiver;
	TUniquePtr<FScenoUdpReceiver> RttrpmReceiver;

	mutable FCriticalSection DataLock;
	TArray<FTrackerState> Trackers;
	TMap<FName, int32> TrackerSlots;

	/** Axe vertical des flux (lu par les deux threads de reception). */
	std::atomic<bool> bSourceZUp{ false };

	/** Ring de latence modele (thread de reception) et scene (game thread), sous DataLock. */
	float ModelLatency[LatencyRingSize] = {};
	int32 ModelLatencyWrite = 0;
	int32 ModelLatencyCount = 0;
	float SceneLatency[LatencyRingSize] = {};
	int32 SceneLatencyWrite = 0;
	int32 SceneLatencyCount = 0;

	/** Etat de scene (game thread uniquement). */
	FTransform SmoothedTransforms[MaxTrackers];
	bool bSmoothedValid[MaxTrackers] = {};

	TArray<FPendingApply> PendingApplies;

	/** Actions de scene, indexees par slot (game thread uniquement). */
	TArray<TFunction<void(const FTransform&)>> Binders;

	TSharedPtr<FScenoLiveLinkSource> LiveLinkSource;
	int64 LiveLinkFrames = 0;
	/** Dernier horodatage publie par slot : une pose non rafraichie n'est pas republiee. */
	TArray<double> LiveLinkLastSeconds;

	TUniquePtr<FArchive> RecordingFile;
	double RecordingStartSeconds = 0.0;
	int32 RecordedSamples = 0;
	bool bRecording = false;

	TArray<FReplaySample> ReplaySamples;
	int32 ReplayCursor = 0;
	int32 ReplayedSamples = 0;
	double ReplayStartSeconds = 0.0;
	bool bReplaying = false;

	bool bReceiversStarted = false;
	int32 BoundTrackerCount = 0;
	int64 ModelUpdates = 0;
	int64 SceneUpdates = 0;
};
