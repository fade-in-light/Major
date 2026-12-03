// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"

/** Nature d'un obstacle ou d'une zone d'une salle. */
enum class EScenoRoomObstacleKind : uint8
{
	Wall,
	Column,
	Stage,
	Riser,
	TechnicalZone,
	Other
};

namespace ScenoRoomKinds
{
	SCENODATA_API const TCHAR* ToString(EScenoRoomObstacleKind Kind);
	SCENODATA_API bool FromString(const FString& Text, EScenoRoomObstacleKind& OutKind);
}

/** Volume ou zone posee dans une salle. Centre et taille en centimetres, repere monde. */
struct SCENODATA_API FScenoRoomObstacle
{
	FString Id;
	FString Name;
	EScenoRoomObstacleKind Kind = EScenoRoomObstacleKind::Other;
	/** Centre du volume, Z compris : un obstacle pose au sol a Center.Z = SizeCm.Z / 2. */
	FVector Center = FVector::ZeroVector;
	FVector SizeCm = FVector(100.0, 100.0, 100.0);
	double RotationYaw = 0.0;
	/** Un obstacle bloquant interdit le placement dans son emprise (information de plan). */
	bool bBlocksPlacement = true;

	/** Boite englobante monde (rotation Y prise en compte). */
	FBox GetBounds() const;
};

/**
 * Salle rectangulaire centree sur l'origine du monde.
 *
 * La salle porte ses dimensions, ses murs/obstacles et ses zones techniques. Elle ne contient
 * aucune geometrie de rendu : le viewport dessine la boite et les obstacles, le format reste
 * lisible par les tests et les exports.
 */
struct SCENODATA_API FScenoRoom
{
	FString Id = TEXT("custom");
	FString Name = TEXT("Salle personnalisee");
	double WidthCm = 1200.0;
	double DepthCm = 800.0;
	double HeightCm = 600.0;
	TArray<FScenoRoomObstacle> Obstacles;

	FBox GetBounds() const;
	/** Vrai si le point est dans l'emprise horizontale (marge positive = retrait). */
	bool ContainsXY(const FVector& Point, double MarginCm = 0.0) const;
	/** Ramene un point dans l'emprise horizontale, en conservant Z. */
	FVector ClampXY(const FVector& Point, double MarginCm = 0.0) const;
	int32 CountObstacles(EScenoRoomObstacleKind Kind) const;
};

/** Bibliotheque de salles types. Les dimensions sont des exemples de travail, pas un releve. */
namespace ScenoRoomLibrary
{
	SCENODATA_API FScenoRoom MakeDefault();
	SCENODATA_API TArray<FScenoRoom> GetTemplates();
	SCENODATA_API bool FindTemplate(const FString& Id, FScenoRoom& OutRoom);
}

/** Validation d'une salle : dimensions, obstacles hors limites et identifiants. */
namespace ScenoRoomValidation
{
	SCENODATA_API bool Validate(const FScenoRoom& Room, TArray<FString>& OutWarnings);
}

/** Serialisation JSON versionnee (`sceno.room` v1), sans dependance a la base. */
namespace ScenoRoomJson
{
	SCENODATA_API bool ToJson(const FScenoRoom& Room, FString& OutJson);
	SCENODATA_API bool FromJson(const FString& Json, FScenoRoom& OutRoom, FString& OutError);
}
