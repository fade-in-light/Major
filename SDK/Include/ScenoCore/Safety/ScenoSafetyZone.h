// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ScenoSafetyZone.generated.h"

UENUM(BlueprintType)
enum class EScenoSafetyZoneType : uint8
{
	/** Volume public (spectateurs) : interdit. */
	Public,
	/** Structure / toiture : interdit. */
	Structure,
	/** Zone technique : autorisee. */
	Technical
};

/**
 * Volume de securite (boite alignee sur les axes, en cm).
 */
USTRUCT(BlueprintType)
struct FScenoSafetyZone
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Safety")
	FString Name;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Safety")
	EScenoSafetyZoneType Type = EScenoSafetyZoneType::Public;

	/** Centre du volume (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Safety")
	FVector Center = FVector::ZeroVector;

	/** Demi-extents (cm). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Safety")
	FVector HalfExtents = FVector(100.f);

	bool Contains(const FVector& Point) const
	{
		return FMath::Abs(Point.X - Center.X) <= HalfExtents.X
			&& FMath::Abs(Point.Y - Center.Y) <= HalfExtents.Y
			&& FMath::Abs(Point.Z - Center.Z) <= HalfExtents.Z;
	}

	/** Intersection approximative d'une sphere (centre, rayon) avec la boite. */
	bool IntersectsSphere(const FVector& SphereCenter, float Radius) const
	{
		const FVector Closest(
			FMath::Clamp(SphereCenter.X, Center.X - HalfExtents.X, Center.X + HalfExtents.X),
			FMath::Clamp(SphereCenter.Y, Center.Y - HalfExtents.Y, Center.Y + HalfExtents.Y),
			FMath::Clamp(SphereCenter.Z, Center.Z - HalfExtents.Z, Center.Z + HalfExtents.Z));
		return FVector::Dist(Closest, SphereCenter) <= Radius;
	}
};

/**
 * Verifie qu'un effet (position + rayon de securite) peut etre declenche
 * sans intersecter une zone interdite.
 */
inline bool ScenoCheckSafetyInterlock(const TArray<FScenoSafetyZone>& Zones,
	const FVector& EffectLocation, float SafetyRadius, FString* OutReason = nullptr)
{
	for (const FScenoSafetyZone& Zone : Zones)
	{
		if (Zone.Type == EScenoSafetyZoneType::Technical)
		{
			continue;
		}
		if (Zone.IntersectsSphere(EffectLocation, SafetyRadius))
		{
			if (OutReason != nullptr)
			{
				*OutReason = FString::Printf(TEXT("Effet bloque : intersection avec la zone '%s' (%s)."),
					*Zone.Name, *UEnum::GetValueAsString(Zone.Type));
			}
			return false;
		}
	}
	return true;
}