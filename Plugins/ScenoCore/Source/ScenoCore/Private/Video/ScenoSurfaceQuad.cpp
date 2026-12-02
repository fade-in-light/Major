// Copyright Epic Games, Inc. All Rights Reserved.

#include "Video/ScenoSurfaceQuad.h"

void FScenoSurfaceQuad::SetCorner(int32 Index, const FVector& Point)
{
	if (Index >= 0 && Index < NumCorners)
	{
		Corners[Index] = Point;
	}
}

FVector FScenoSurfaceQuad::GetCorner(int32 Index) const
{
	return (Index >= 0 && Index < NumCorners) ? Corners[Index] : FVector::ZeroVector;
}

bool FScenoSurfaceQuad::IsValid() const
{
	const FVector Edge1 = Corners[1] - Corners[0];
	const FVector Edge2 = Corners[3] - Corners[0];
	return FVector::CrossProduct(Edge1, Edge2).SizeSquared() > 1.0;
}

FVector FScenoSurfaceQuad::UVToPoint(const FVector2D& UV) const
{
	const FVector Top = FMath::Lerp(Corners[0], Corners[1], UV.X);
	const FVector Bottom = FMath::Lerp(Corners[3], Corners[2], UV.X);
	return FMath::Lerp(Top, Bottom, UV.Y);
}

bool FScenoSurfaceQuad::PointToUV(const FVector& Point, FVector2D& OutUV) const
{
	if (!IsValid())
	{
		return false;
	}

	// Projection sur le plan du quadrilatere (les surfaces sceniques sont planes).
	const FVector Origin = Corners[0];
	FVector Normal = FVector::CrossProduct(Corners[1] - Origin, Corners[3] - Origin).GetSafeNormal();
	if (Normal.IsNearlyZero())
	{
		return false;
	}
	const FVector Projected = Point - Normal * FVector::DotProduct(Point - Origin, Normal);

	// Interpolation bilineaire : P = A + s*E + t*F + s*t*G, resolue par Newton.
	const FVector E = Corners[1] - Corners[0];
	const FVector F = Corners[3] - Corners[0];
	const FVector G = Corners[0] - Corners[1] + Corners[2] - Corners[3];

	FVector2D ST(
		FVector::DotProduct(Projected - Origin, E) / FMath::Max(1.0, E.SizeSquared()),
		FVector::DotProduct(Projected - Origin, F) / FMath::Max(1.0, F.SizeSquared()));
	ST.X = FMath::Clamp(ST.X, -0.5, 1.5);
	ST.Y = FMath::Clamp(ST.Y, -0.5, 1.5);

	for (int32 Iteration = 0; Iteration < 8; ++Iteration)
	{
		const FVector Current = Origin + E * ST.X + F * ST.Y + G * (ST.X * ST.Y);
		const FVector Residual = Projected - Current;
		if (Residual.SizeSquared() < 0.0001)
		{
			OutUV = ST;
			return true;
		}

		// Jacobienne [dP/ds, dP/dt].
		const FVector ByS = E + G * ST.Y;
		const FVector ByT = F + G * ST.X;

		// Resolution dans le plan : la paire d'axes la moins degeneree est choisie.
		double DeltaS = 0.0;
		double DeltaT = 0.0;
		bool bSolved = false;
		for (int32 Axis = 0; Axis < 3 && !bSolved; ++Axis)
		{
			const int32 AxisA = Axis;
			const int32 AxisB = (Axis + 1) % 3;
			const double Det = ByS[AxisA] * ByT[AxisB] - ByS[AxisB] * ByT[AxisA];
			if (FMath::Abs(Det) < 1e-6)
			{
				continue;
			}
			DeltaS = (Residual[AxisA] * ByT[AxisB] - Residual[AxisB] * ByT[AxisA]) / Det;
			DeltaT = (ByS[AxisA] * Residual[AxisB] - ByS[AxisB] * Residual[AxisA]) / Det;
			bSolved = true;
		}

		if (!bSolved)
		{
			return false;
		}

		ST.X += DeltaS;
		ST.Y += DeltaT;
	}

	OutUV = ST;
	const FVector Check = UVToPoint(ST);
	return FVector::DistSquared(Check, Projected) < 1.0;
}

float FScenoSurfaceQuad::GetRoundTripErrorCm() const
{
	float MaxError = 0.f;
	for (int32 Index = 0; Index < NumCorners; ++Index)
	{
		const FVector2D ExpectedUV(
			(Index == 1 || Index == 2) ? 1.0 : 0.0,
			(Index >= 2) ? 1.0 : 0.0);

		FVector2D UV;
		if (!PointToUV(Corners[Index], UV))
		{
			return BIG_NUMBER;
		}
		MaxError = FMath::Max(MaxError, static_cast<float>(FVector::Dist(UVToPoint(UV), Corners[Index])));

		// Ecart en UV converti en centimetres (1 unite UV = la largeur du quad au minimum).
		const double UVError = FMath::Sqrt(FMath::Square(UV.X - ExpectedUV.X) + FMath::Square(UV.Y - ExpectedUV.Y));
		const double QuadSize = FMath::Max(1.0, FVector::Dist(Corners[0], Corners[2]));
		MaxError = FMath::Max(MaxError, static_cast<float>(UVError * QuadSize));
	}
	return MaxError;
}

float FScenoSurfaceQuad::GetMaxCornerDistance(const FScenoSurfaceQuad& Other) const
{
	float MaxDistance = 0.f;
	for (int32 Index = 0; Index < NumCorners; ++Index)
	{
		MaxDistance = FMath::Max(MaxDistance, static_cast<float>(FVector::Dist(Corners[Index], Other.Corners[Index])));
	}
	return MaxDistance;
}

FString FScenoSurfaceQuad::Serialize() const
{
	FString Result;
	for (int32 Index = 0; Index < NumCorners; ++Index)
	{
		if (Index > 0)
		{
			Result.AppendChar(TCHAR(';'));
		}
		Result.Append(FString::Printf(TEXT("%.3f,%.3f,%.3f"), Corners[Index].X, Corners[Index].Y, Corners[Index].Z));
	}
	return Result;
}

bool FScenoSurfaceQuad::Deserialize(const FString& Value, FScenoSurfaceQuad& OutQuad)
{
	TArray<FString> Corners2;
	Value.ParseIntoArray(Corners2, TEXT(";"), true);
	if (Corners2.Num() != NumCorners)
	{
		return false;
	}

	FScenoSurfaceQuad Parsed;
	for (int32 Index = 0; Index < NumCorners; ++Index)
	{
		TArray<FString> Components;
		Corners2[Index].ParseIntoArray(Components, TEXT(","), true);
		if (Components.Num() != 3)
		{
			return false;
		}
		Parsed.Corners[Index] = FVector(FCString::Atod(*Components[0]), FCString::Atod(*Components[1]), FCString::Atod(*Components[2]));
	}

	if (!Parsed.IsValid())
	{
		return false;
	}

	OutQuad = Parsed;
	return true;
}
