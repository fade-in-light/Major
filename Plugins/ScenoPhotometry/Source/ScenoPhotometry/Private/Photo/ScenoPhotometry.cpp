// Copyright Epic Games, Inc. All Rights Reserved.

#include "Photo/ScenoPhotometry.h"
#include "ScenoUnits.h"

namespace
{
	constexpr float MinDistanceM = 1.e-4f;
}

bool ScenoPhotometry::PrepareSource(FScenoPhotoSource& Source, FString& OutError)
{
	if (!Source.Profile.IsValid(OutError))
	{
		return false;
	}

	Source.AimDirection = Source.AimDirection.GetSafeNormal();
	if (Source.AimDirection.IsNearlyZero())
	{
		OutError = FString::Printf(TEXT("source '%s' : axe optique nul"), *Source.Id);
		return false;
	}

	FVector Up = Source.UpDirection.GetSafeNormal();
	if (Up.IsNearlyZero() || FMath::Abs(FVector::DotProduct(Up, Source.AimDirection)) > 0.999f)
	{
		// Reference de roulis de secours : un axe perpendiculaire a l'axe optique.
		const FVector Fallback = FMath::Abs(Source.AimDirection.Z) < 0.9f
			? FVector::UpVector : FVector::ForwardVector;
		Up = (Fallback - Source.AimDirection * FVector::DotProduct(Fallback, Source.AimDirection)).GetSafeNormal();
	}
	Source.UpDirection = Up;

	Source.Dimming = FMath::Clamp(Source.Dimming, 0.f, 1.f);
	Source.FrostTransmission = FMath::Clamp(Source.FrostTransmission, 0.f, 1.f);
	Source.IrisTransmission = FMath::Clamp(Source.IrisTransmission, 0.f, 1.f);
	Source.GoboTransmission = FMath::Clamp(Source.GoboTransmission, 0.f, 1.f);
	return true;
}

FScenoPhotoDirection ScenoPhotometry::ComputeDirection(const FScenoPhotoSource& Source, const FVector& PointCm)
{
	FScenoPhotoDirection Result;

	const FVector Aim = Source.AimDirection.GetSafeNormal();
	const FVector Right = FVector::CrossProduct(Source.UpDirection, Aim).GetSafeNormal();
	const FVector Up = FVector::CrossProduct(Aim, Right).GetSafeNormal();
	if (Aim.IsNearlyZero() || Right.IsNearlyZero() || Up.IsNearlyZero())
	{
		return Result;
	}

	const FVector OffsetCm = PointCm - Source.PositionCm;
	const float DistanceCm = OffsetCm.Size();
	if (DistanceCm < 1.e-2f)
	{
		return Result;
	}

	const FVector Direction = OffsetCm / DistanceCm;
	// DistanceCm vient du monde Unreal ; le metier raisonne en metres.
	Result.DistanceM = ScenoUnits::FromUe(DistanceCm);
	Result.CosTheta = FVector::DotProduct(Direction, Aim);
	Result.bInFront = Result.CosTheta > 0.f;

	const float CosClamped = FMath::Clamp(Result.CosTheta, -1.f, 1.f);
	Result.VerticalDeg = FMath::RadiansToDegrees(FMath::Acos(CosClamped));

	float HorizontalDeg = FMath::RadiansToDegrees(
		FMath::Atan2(FVector::DotProduct(Direction, Right), FVector::DotProduct(Direction, Up)));
	if (HorizontalDeg < 0.f)
	{
		HorizontalDeg += 360.f;
	}
	Result.HorizontalDeg = HorizontalDeg;
	return Result;
}

float ScenoPhotometry::SourceTransmission(const FScenoPhotoSource& Source)
{
	return Source.Dimming * Source.FrostTransmission * Source.IrisTransmission * Source.GoboTransmission;
}

float ScenoPhotometry::IlluminanceLux(const FScenoPhotoSource& Source, const FVector& PointCm,
	float MaintenanceFactor)
{
	if (!Source.bEnabled || MaintenanceFactor <= 0.f || Source.Profile.Candela.Num() == 0)
	{
		return 0.f;
	}
	const FScenoPhotoDirection Direction = ComputeDirection(Source, PointCm);
	if (!Direction.bInFront || Direction.DistanceM < MinDistanceM)
	{
		return 0.f;
	}
	const float Intensity = Source.Profile.CandelaAt(Direction.VerticalDeg, Direction.HorizontalDeg);
	const float DistanceSquared = Direction.DistanceM * Direction.DistanceM;
	return Intensity * Direction.CosTheta / DistanceSquared * SourceTransmission(Source) * MaintenanceFactor;
}

float ScenoPhotometry::SumIlluminanceLux(const TArray<FScenoPhotoSource>& Sources,
	const FVector& PointCm, float MaintenanceFactor)
{
	float Sum = 0.f;
	for (const FScenoPhotoSource& Source : Sources)
	{
		Sum += IlluminanceLux(Source, PointCm, MaintenanceFactor);
	}
	return Sum;
}

float ScenoPhotometry::LuxToFootCandles(float Lux)
{
	return Lux / LuxPerFootCandle;
}

float ScenoPhotometry::FootCandlesToLux(float FootCandles)
{
	return FootCandles * LuxPerFootCandle;
}
