// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/** Une cible RTTrPM (BlackTrax) telle qu'elle figure dans un paquet « trackable ». */
struct FScenoRttrpmTrackable
{
	int32 Id = 0;
	int32 TrackerId = 0;
	bool bHasPosition = false;
	/** Centroide en metres, repere source (Y-up, main droite). */
	FVector Position = FVector::ZeroVector;
	bool bHasRotation = false;
	FQuat Rotation = FQuat::Identity;
};

/** Contenu decode d'un paquet RTTrPM. */
struct FScenoRttrpmFrame
{
	/** Timestamp du module 0x0B, en secondes (0 s'il est absent). */
	double TimestampSeconds = 0.0;
	TArray<FScenoRttrpmTrackable> Trackables;
};

/**
 * Parseur RTTrPM (BlackTrax).
 *
 * En-tete : « RTTrPM » (6 octets) + type de paquet (1, 0x02 = cibles) + taille totale (2,
 * gros-boutiste). Puis une suite de modules : type (1) + taille (2, en-tete compris).
 * Sous-ensemble implemente : Trackable, ExtendedTrackable, Centroid, RotationQuaternion,
 * Timestamp ; les autres modules sont ignores par leur taille (le flux reste lisible).
 */
class SCENOCORE_API FScenoRttrpmParser
{
public:
	static constexpr int32 DefaultPort = 56566;
	static constexpr int32 MaxPacketSize = 8192;

	/** @return false si l'en-tete, un module ou une taille sont invalides. */
	static bool Parse(const uint8* Data, int32 Size, FScenoRttrpmFrame& OutFrame);

	/** Construit un paquet « trackable » (pour les tests et le simulateur). */
	static int32 BuildTrackablePacket(uint8* Buffer, int32 Capacity,
		const TArray<FScenoRttrpmTrackable>& Trackables, double TimestampSeconds = 0.0);
};
