// Copyright Epic Games, Inc. All Rights Reserved.

#include "Photo/ScenoPhotometricProfile.h"

namespace
{
	bool AreAnglesIncreasing(const TArray<float>& Angles)
	{
		for (int32 Index = 1; Index < Angles.Num(); ++Index)
		{
			if (!(Angles[Index] > Angles[Index - 1]))
			{
				return false;
			}
		}
		return true;
	}

	/** Segment [Index, Index+1] contenant Value, borne aux extremites. */
	void FindSegment(const TArray<float>& Angles, float Value, int32& OutLow, float& OutAlpha)
	{
		const int32 Last = Angles.Num() - 1;
		if (Last < 1)
		{
			OutLow = 0;
			OutAlpha = 0.f;
			return;
		}
		if (Value <= Angles[0])
		{
			OutLow = 0;
			OutAlpha = 0.f;
			return;
		}
		if (Value >= Angles[Last])
		{
			OutLow = Last - 1;
			OutAlpha = 1.f;
			return;
		}
		int32 Low = 0;
		while (Low + 1 < Last && Angles[Low + 1] < Value)
		{
			++Low;
		}
		const float Span = Angles[Low + 1] - Angles[Low];
		OutLow = Low;
		OutAlpha = Span > 0.f ? (Value - Angles[Low]) / Span : 0.f;
	}
}

bool FScenoPhotometricProfile::IsValid(FString& OutError) const
{
	const int32 NumV = NumVerticals();
	const int32 NumH = NumHorizontals();
	if (NumV < 2)
	{
		OutError = TEXT("profil photometrique : au moins deux angles verticaux sont necessaires");
		return false;
	}
	if (NumH < 1)
	{
		OutError = TEXT("profil photometrique : aucun plan horizontal");
		return false;
	}
	if (Candela.Num() != NumV * NumH)
	{
		OutError = FString::Printf(
			TEXT("profil photometrique : %d intensites pour %d x %d angles attendus"),
			Candela.Num(), NumH, NumV);
		return false;
	}
	if (!AreAnglesIncreasing(VerticalAnglesDeg) || !AreAnglesIncreasing(HorizontalAnglesDeg))
	{
		OutError = TEXT("profil photometrique : angles non croissants");
		return false;
	}
	if (VerticalAnglesDeg[0] < -0.001f || VerticalAnglesDeg.Last() > 180.001f)
	{
		OutError = TEXT("profil photometrique : angles verticaux hors de [0, 180] degres");
		return false;
	}
	for (int32 Index = 0; Index < Candela.Num(); ++Index)
	{
		if (!FMath::IsFinite(Candela[Index]) || Candela[Index] < 0.f)
		{
			OutError = FString::Printf(TEXT("profil photometrique : intensite %d invalide"), Index);
			return false;
		}
	}
	return true;
}

float FScenoPhotometricProfile::FoldHorizontalAngle(float HorizontalDeg) const
{
	const int32 NumH = NumHorizontals();
	if (NumH <= 1)
	{
		return 0.f;
	}
	float Angle = FMath::Fmod(HorizontalDeg, 360.f);
	if (Angle < 0.f)
	{
		Angle += 360.f;
	}
	switch (Symmetry)
	{
	case EScenoPhotoSymmetry::Rotational:
		return HorizontalAnglesDeg[0];
	case EScenoPhotoSymmetry::PlaneC0C180:
		return Angle <= 180.f ? Angle : 360.f - Angle;
	case EScenoPhotoSymmetry::PlaneC90C270:
	{
		// Ecart signe au plan C90 puis repli : C et 180 - C sont symetriques.
		float Delta = FMath::Fmod(Angle - 90.f + 180.f, 360.f);
		if (Delta < 0.f)
		{
			Delta += 360.f;
		}
		Delta -= 180.f;
		float Folded = 90.f - FMath::Abs(Delta);
		if (Folded < 0.f)
		{
			Folded += 360.f;
		}
		return Folded;
	}
	case EScenoPhotoSymmetry::Quadrant:
		if (Angle <= 90.f)
		{
			return Angle;
		}
		if (Angle <= 180.f)
		{
			return 180.f - Angle;
		}
		if (Angle <= 270.f)
		{
			return Angle - 180.f;
		}
		return 360.f - Angle;
	default:
		return Angle;
	}
}

float FScenoPhotometricProfile::CandelaAt(float VerticalDeg, float HorizontalDeg) const
{
	const int32 NumV = NumVerticals();
	const int32 NumH = NumHorizontals();
	if (NumV < 2 || NumH < 1 || Candela.Num() != NumV * NumH)
	{
		return 0.f;
	}

	const float FoldedH = FoldHorizontalAngle(HorizontalDeg);

	int32 HLow = 0;
	float HAlpha = 0.f;
	const bool bWrap = Symmetry == EScenoPhotoSymmetry::None
		&& HorizontalAnglesDeg.Last() >= 359.f
		&& FoldedH > HorizontalAnglesDeg.Last();
	if (bWrap)
	{
		// Dernier plan (360) replie sur 0 : interpolation entre le dernier et le premier plan.
		const float Span = 360.f - HorizontalAnglesDeg.Last() + HorizontalAnglesDeg[0];
		HLow = NumH - 1;
		HAlpha = Span > 0.f
			? FMath::Clamp((FoldedH - HorizontalAnglesDeg.Last()) / Span, 0.f, 1.f)
			: 0.f;
	}
	else
	{
		FindSegment(HorizontalAnglesDeg, FoldedH, HLow, HAlpha);
	}
	const int32 HHigh = bWrap ? 0 : FMath::Min(HLow + 1, NumH - 1);

	int32 VLow = 0;
	float VAlpha = 0.f;
	FindSegment(VerticalAnglesDeg, VerticalDeg, VLow, VAlpha);
	const int32 VHigh = FMath::Min(VLow + 1, NumV - 1);

	const float I00 = Candela[HLow * NumV + VLow];
	const float I01 = Candela[HLow * NumV + VHigh];
	const float I10 = Candela[HHigh * NumV + VLow];
	const float I11 = Candela[HHigh * NumV + VHigh];
	const float ILow = FMath::Lerp(I00, I01, VAlpha);
	const float IHigh = FMath::Lerp(I10, I11, VAlpha);
	return FMath::Lerp(ILow, IHigh, HAlpha);
}

void FScenoPhotometricProfile::ComputeBeamFieldAngles()
{
	FString Ignored;
	if (!IsValid(Ignored))
	{
		BeamAngleDeg = 0.f;
		FieldAngleDeg = 0.f;
		return;
	}
	const int32 NumV = NumVerticals();
	const int32 NumH = NumHorizontals();

	int32 PeakIndex = 0;
	for (int32 Index = 1; Index < Candela.Num(); ++Index)
	{
		if (Candela[Index] > Candela[PeakIndex])
		{
			PeakIndex = Index;
		}
	}
	const int32 PeakH = PeakIndex / NumV;
	const int32 PeakV = PeakIndex % NumV;
	const float Peak = Candela[PeakIndex];
	if (Peak <= 0.f)
	{
		BeamAngleDeg = 0.f;
		FieldAngleDeg = 0.f;
		return;
	}

	auto CrossingAngle = [this, PeakH, PeakV, Peak, NumV](float Percent) -> float
	{
		const float Level = Peak * Percent;
		// Recherche vers les grands angles, sinon vers l'axe.
		for (int32 V = PeakV; V + 1 < NumV; ++V)
		{
			const float Low = Candela[PeakH * NumV + V];
			const float High = Candela[PeakH * NumV + V + 1];
			if (Low >= Level && High < Level)
			{
				const float Delta = Low - High;
				return VerticalAnglesDeg[V] + (Low - Level) / (Delta > 0.f ? Delta : 1.f)
					* (VerticalAnglesDeg[V + 1] - VerticalAnglesDeg[V]);
			}
		}
		for (int32 V = PeakV; V > 0; --V)
		{
			const float Low = Candela[PeakH * NumV + V - 1];
			const float High = Candela[PeakH * NumV + V];
			if (Low >= Level && High < Level)
			{
				const float Delta = Low - High;
				return VerticalAnglesDeg[V] + (Low - Level) / (Delta > 0.f ? Delta : 1.f)
					* (VerticalAnglesDeg[V] - VerticalAnglesDeg[V - 1]);
			}
		}
		return VerticalAnglesDeg.Last();
	};

	BeamAngleDeg = 2.f * CrossingAngle(0.5f);
	FieldAngleDeg = 2.f * CrossingAngle(0.1f);
}

float FScenoPhotometricProfile::EstimateFluxLm() const
{
	FString Ignored;
	if (!IsValid(Ignored))
	{
		return 0.f;
	}
	const int32 NumV = NumVerticals();
	const int32 NumH = NumHorizontals();
	if (NumH < 2)
	{
		// Symetrie de revolution : integration sur gamma, multipliee par 2 pi.
		float Integral = 0.f;
		for (int32 V = 0; V + 1 < NumV; ++V)
		{
			const float A0 = FMath::DegreesToRadians(VerticalAnglesDeg[V]);
			const float A1 = FMath::DegreesToRadians(VerticalAnglesDeg[V + 1]);
			Integral += 0.5f * (Candela[V] + Candela[V + 1]) * (FMath::Cos(A0) - FMath::Cos(A1));
		}
		return 2.f * PI * Integral;
	}

	float Flux = 0.f;
	for (int32 H = 0; H + 1 < NumH; ++H)
	{
		const float DH = FMath::DegreesToRadians(HorizontalAnglesDeg[H + 1] - HorizontalAnglesDeg[H]);
		for (int32 V = 0; V + 1 < NumV; ++V)
		{
			const float A0 = FMath::DegreesToRadians(VerticalAnglesDeg[V]);
			const float A1 = FMath::DegreesToRadians(VerticalAnglesDeg[V + 1]);
			const float Average = 0.25f * (Candela[H * NumV + V] + Candela[H * NumV + V + 1]
				+ Candela[(H + 1) * NumV + V] + Candela[(H + 1) * NumV + V + 1]);
			Flux += Average * (FMath::Cos(A0) - FMath::Cos(A1)) * DH;
		}
	}
	const float Span = HorizontalAnglesDeg.Last() - HorizontalAnglesDeg[0];
	if (Span > 0.f && Span < 359.f)
	{
		Flux *= 360.f / Span;
	}
	return Flux;
}
