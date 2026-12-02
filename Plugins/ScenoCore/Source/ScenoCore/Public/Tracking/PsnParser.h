// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/** Axe vertical annonce par le systeme emetteur. */
enum class EScenoPsnUpAxis : uint8
{
	YUp,
	ZUp
};

/** Un tracker PSN tel qu'il figure dans un paquet DATA (valeurs brutes du protocole). */
struct FScenoPsnTracker
{
	int32 Id = 0;
	FString Name;
	/** Position en metres, repere source. */
	FVector Position = FVector::ZeroVector;
	/** Vitesse en m/s, repere source. */
	FVector Speed = FVector::ZeroVector;
	/** Acceleration en m/s^2, repere source. */
	FVector Acceleration = FVector::ZeroVector;
	/** Position cible (positionnement absolu), en metres. */
	FVector TargetPosition = FVector::ZeroVector;
	FQuat Orientation = FQuat::Identity;
	TArray<float> Channels;
};

/** Contenu decode d'un paquet PSN (INFO, DATA ou les deux). */
struct FScenoPsnFrame
{
	/** Timestamp du paquet en microsecondes (chunk DATA_TIMESTAMP). */
	uint64 TimestampUsec = 0;
	FString ServerName;
	FString ServerVersion;
	/** Noms de trackers annonces par un paquet INFO. */
	TArray<FString> TrackerNames;
	/** Trackers d'un paquet DATA. */
	TArray<FScenoPsnTracker> Trackers;
	bool bHasData = false;
	bool bHasInfo = false;
};

/**
 * Parseur PosiStageNet (PSN 2.x).
 *
 * En-tete « psn » + version (uint16), puis une chaine de chunks : id (uint16), longueur
 * (uint16), charge utile alignee sur 4 octets. Tous les nombres sont en **gros-boutiste**
 * (ordre reseau). Sous-ensemble implemente : INFO (nom systeme, version, noms de trackers)
 * et DATA (timestamp, position, vitesse, acceleration, position cible, orientation).
 */
class SCENOCORE_API FScenoPsnParser
{
public:
	static constexpr int32 DefaultPort = 56565;
	static constexpr int32 MaxPacketSize = 8192;
	/** Version ecrite par le constructeur de paquets de test (PSN 2.6). */
	static constexpr uint16 PacketVersion = 0x0260;

	/**
	 * Decode un paquet PSN.
	 * @return false si l'en-tete, un chunk ou une longueur sont invalides.
	 */
	static bool Parse(const uint8* Data, int32 Size, FScenoPsnFrame& OutFrame);

	/** Construit un paquet INFO (nom du systeme + noms de trackers). @return taille, 0 si echec. */
	static int32 BuildInfo(uint8* Buffer, int32 Capacity, const FString& SystemName,
		const TArray<FString>& TrackerNames, const FString& SystemVersion = TEXT("ScenoTest"));

	/** Construit un paquet DATA. @return taille, 0 si le tampon est trop petit. */
	static int32 BuildData(uint8* Buffer, int32 Capacity, const TArray<FScenoPsnTracker>& Trackers,
		uint64 TimestampUsec = 0);
};
