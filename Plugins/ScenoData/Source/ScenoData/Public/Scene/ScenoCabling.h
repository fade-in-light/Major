// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Repo/ScenoDataTypes.h"

/** Nature d'une liaison, deduite du connecteur. */
enum class EScenoConnectorKind : uint8
{
	Unknown,
	Dmx,
	Power,
	Network
};

/**
 * Chaine DMX logique (daisy-chain) : fixtures dans l'ordre du signal, une seule univers.
 * Une chaine coupee par un changement d'univers ou une boucle est signalee, jamais corrigee
 * en silence : c'est au plan de cablage de le dire.
 */
struct SCENODATA_API FScenoDmxChain
{
	int32 Universe = 0;
	TArray<FString> Fixtures;
	int32 ChannelFootprint = 0;
	bool bHasBreak = false;
	FString BreakReason;
	bool bHasLoop = false;
	/** Une chaine DMX depasse rarement 32 appareils : au-dela, un splitter est necessaire. */
	bool bTooLong = false;
};

namespace ScenoCabling
{
	/** 32 appareils : limite d'usage d'un univers DMX derriere un seul pilote. */
	constexpr int32 MaxDevicesPerChain = 32;

	SCENODATA_API EScenoConnectorKind ConnectorKind(const FString& Connector);
	SCENODATA_API bool IsDmxConnector(const FString& Connector);
	SCENODATA_API bool IsPowerConnector(const FString& Connector);

	/** Longueur de cable entre deux positions, en metres, arrondie au decimetre. */
	SCENODATA_API double LengthBetween(const FVector& FromCm, const FVector& ToCm);

	/**
	 * Chaines DMX construites a partir des seuls cables DMX. Les fixtures sans cable ne
	 * forment pas de chaine. Les boucles sont coupees a la premiere repetition.
	 */
	SCENODATA_API void BuildDmxChains(const TArray<FScenoCable>& Cables,
		const TArray<FScenoFixture>& Fixtures, TArray<FScenoDmxChain>& OutChains);
}
