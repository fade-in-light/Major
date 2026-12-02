// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Subsystems/WorldSubsystem.h"
#include "Tickable.h"
#include "Net/ArtNetReceiver.h"
#include "Net/ScenoDmxBuffer.h"
#include "Net/SacnReceiver.h"

#include <atomic>

#include "UScenoDmxSubsystem.generated.h"

/**
 * Statistiques DMX.
 *
 * Deux latences differentes sont mesurees :
 *  - modele : reception -> application du canal dans le modele (thread de reception),
 *    independante de la cadence d'image ;
 *  - scene  : reception -> effet visible (acteur/lampe), applique sur le game thread.
 */
USTRUCT(BlueprintType)
struct FScenoDmxStats
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Sceno|DMX")
	int32 UniversesWithData = 0;

	/** Trames appliquees au modele (thread de reception). */
	UPROPERTY(BlueprintReadOnly, Category = "Sceno|DMX")
	int64 ModelAppliedFrames = 0;

	/** Synchronisations du modele vers la scene (game thread). */
	UPROPERTY(BlueprintReadOnly, Category = "Sceno|DMX")
	int64 SceneAppliedFrames = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Sceno|DMX")
	int64 ReceivedPackets = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Sceno|DMX")
	int64 MalformedPackets = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Sceno|DMX")
	int32 LostSequences = 0;

	UPROPERTY(BlueprintReadOnly, Category = "Sceno|DMX")
	int64 TornReads = 0;

	/** Reception -> modele : moyenne / p99 / max (ms). */
	UPROPERTY(BlueprintReadOnly, Category = "Sceno|DMX")
	float ModelLatencyMeanMs = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Sceno|DMX")
	float ModelLatencyP99Ms = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Sceno|DMX")
	float ModelLatencyMaxMs = 0.f;

	/** Reception -> scene (effet visible) : dernier / moyenne / p99 / max (ms). */
	UPROPERTY(BlueprintReadOnly, Category = "Sceno|DMX")
	float LastLatencyMs = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Sceno|DMX")
	float MaxLatencyMs = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Sceno|DMX")
	float P99LatencyMs = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Sceno|DMX")
	float MeanLatencyMs = 0.f;

	/** Fraction du temps passe dans la boucle de reception (0..1). */
	UPROPERTY(BlueprintReadOnly, Category = "Sceno|DMX")
	float ReceiverCpuSacn = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Sceno|DMX")
	float ReceiverCpuArtNet = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Sceno|DMX")
	int32 BoundTargets = 0;
};

DECLARE_DYNAMIC_MULTICAST_DELEGATE_ThreeParams(FScenoDmxChannelApplied, FName, Target, int32, Universe, uint8, Value);

/**
 * Application des trames DMX a la scene.
 *
 * Le thread de reception publie la trame dans le double buffer PUIS applique immediatement les
 * canaux patches dans le modele (`HotValues`) : l'application ne depend donc pas de la cadence
 * d'image. Le game thread ne fait plus que synchroniser le modele vers les acteurs/lampe
 * (`BindTarget`), ce qui reste borne par le framerate mais ne conditionne plus la valeur appliquee.
 */
UCLASS()
class SCENOCORE_API UScenoDmxSubsystem : public UTickableWorldSubsystem
{
	GENERATED_BODY()

public:
	/** Nombre maximal de canaux patches lus par le thread de reception. */
	static constexpr int32 MaxHotPatches = 1024;
	/** Nombre maximal de cibles applicatives distinctes. */
	static constexpr int32 MaxTargets = 256;

	//~ USubsystem
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	//~ FTickableGameObject
	virtual void Tick(float DeltaTime) override;
	virtual TStatId GetStatId() const override;
	virtual bool IsTickable() const override { return IsInitialized() && (bReceiversStarted || Targets.Num() > 0); }
	virtual ETickableTickType GetTickableTickType() const override { return ETickableTickType::Conditional; }

	/** Ouvre les sockets sACN (5568) et Art-Net (6454) et demarre les threads. */
	UFUNCTION(BlueprintCallable, Category = "Sceno|DMX")
	bool StartReceivers();

	UFUNCTION(BlueprintCallable, Category = "Sceno|DMX")
	void StopReceivers();

	UFUNCTION(BlueprintPure, Category = "Sceno|DMX")
	bool AreReceiversRunning() const { return bReceiversStarted; }

	/** Associe (univers, adresse) a une cible applicative. */
	UFUNCTION(BlueprintCallable, Category = "Sceno|DMX")
	void MapChannel(int32 Universe, int32 Address, FName Target);

	/**
	 * Associe une action (game thread) a une cible : acteur, lampe, parametre de composant.
	 * Appelee a chaque changement de valeur appliquee.
	 */
	void BindTarget(FName Target, TFunction<void(uint8)> Callback);

	UFUNCTION(BlueprintCallable, Category = "Sceno|DMX")
	void ClearPatch();

	/** Valeur brute d'un slot (lecture du snapshot, sans effet de bord). */
	UFUNCTION(BlueprintPure, Category = "Sceno|DMX")
	uint8 GetChannelValue(int32 Universe, int32 Address) const;

	/** Derniere valeur appliquee (modele) pour une cible. */
	UFUNCTION(BlueprintPure, Category = "Sceno|DMX")
	uint8 GetTargetValue(FName Target) const;

	/** Nombre de trames appliquees au modele (thread de reception). */
	UFUNCTION(BlueprintPure, Category = "Sceno|DMX")
	int64 GetModelAppliedFrames() const;

	UFUNCTION(BlueprintPure, Category = "Sceno|DMX")
	FScenoDmxStats GetStats() const;

	/** Remet a zero les statistiques de latence et d'application. */
	UFUNCTION(BlueprintCallable, Category = "Sceno|DMX")
	void ResetStats();

	/** Evenement poste sur le game thread a chaque canal applique. */
	UPROPERTY(BlueprintAssignable, Category = "Sceno|DMX")
	FScenoDmxChannelApplied OnChannelApplied;

	const FScenoDmxBuffer& GetBuffer() const { return *Buffer; }
	FScenoDmxBuffer& GetBuffer() { return *Buffer; }

	/** Reglages de reception (univers DMX de base). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|DMX")
	int32 FirstUniverse = 1;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|DMX")
	int32 UniverseCount = 32;

private:
	/** Entree de patch lue par le thread de reception (lecture seule une fois publiee). */
	struct FHotPatch
	{
		int32 UniverseIndex = INDEX_NONE;
		int32 Address = 1;
		int32 TargetId = INDEX_NONE;
	};

	/** Cible applicative et son action (game thread uniquement). */
	struct FChannelTarget
	{
		FName Name;
		int32 Universe = 1;
		int32 Address = 1;
		TFunction<void(uint8)> Binder;
	};

	/** Appele depuis le thread de reception : ecrit la valeur dans le modele. */
	void OnReceivedFrame(int32 BufferIndex, const uint8* Slots, int32 Count, double ReceiveSeconds);

	/** Game thread : pousse les valeurs du modele vers les cibles (acteurs, lampes...). */
	void SyncTargets();

	/** Republie les patches pour le thread de reception (double buffer + index atomique). */
	void PublishPatches();

	int32 EnsureTarget(FName Target, int32 Universe, int32 Address);

	TUniquePtr<FScenoDmxBuffer> Buffer;
	TUniquePtr<FScenoSacnReceiver> SacnReceiver;
	TUniquePtr<FScenoArtNetReceiver> ArtNetReceiver;

	/** Cibles : le patch (univers, adresse -> cible) est porte directement par cette table. */
	TArray<FChannelTarget> Targets;
	TMap<FName, int32> TargetIds;
	TMap<FName, uint8> TargetValues;

	/** Patches publies au thread de reception (lecture sans verrou). */
	FHotPatch HotPatches[2][MaxHotPatches];
	std::atomic<int32> HotCounts[2];
	std::atomic<int32> HotActive{ 0 };

	/** Modele de canaux : valeur + horodatage de reception, par cible. */
	mutable std::atomic<uint8> HotValues[MaxTargets];
	mutable std::atomic<double> HotTimestamps[MaxTargets];

	/** Derniere valeur vue par le game thread (pour ne toucher la scene qu'au changement). */
	uint8 SceneValues[MaxTargets] = {};
	bool bSceneInitialized[MaxTargets] = {};

	/** Echantillons de latence reception -> scene (ring prealloue). */
	TArray<float> LatencySamples;
	int32 LatencyWriteIndex = 0;
	int32 LatencySampleCount = 0;

	bool bReceiversStarted = false;
	uint64 SceneAppliedFrames = 0;
	float LastLatencyMs = 0.f;
	float MaxLatencyMs = 0.f;
};
