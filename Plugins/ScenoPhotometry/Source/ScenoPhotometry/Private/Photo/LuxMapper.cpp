// Copyright Epic Games, Inc. All Rights Reserved.

#include "Photo/LuxMapper.h"

#include "Misc/FileHelper.h"

namespace
{
	constexpr int64 MaxSamples = 4 * 1000 * 1000;
	constexpr float MinLogLux = 1.f;

	FString FormatLux(float Lux)
	{
		return FString::Printf(TEXT("%.3f"), Lux);
	}
}

FVector FScenoLuxGrid::SamplePositionCm(int32 X, int32 Y) const
{
	const FVector AxisX = AxisXCm.GetSafeNormal();
	const FVector AxisY = AxisYCm.GetSafeNormal();
	return OriginCm + AxisX * (static_cast<float>(X) * SpacingCm)
		+ AxisY * (static_cast<float>(Y) * SpacingCm);
}

float FScenoLuxGrid::SampleLux(int32 X, int32 Y) const
{
	if (X < 0 || Y < 0 || X >= CountX || Y >= CountY)
	{
		return 0.f;
	}
	const int32 Index = Y * CountX + X;
	return Lux.IsValidIndex(Index) ? Lux[Index] : 0.f;
}

void FScenoLuxGrid::ResetSamples(int32 InCountX, int32 InCountY, float InSpacingCm)
{
	CountX = FMath::Max(0, InCountX);
	CountY = FMath::Max(0, InCountY);
	SpacingCm = FMath::Max(0.1f, InSpacingCm);
	Lux.Reset();
	Lux.SetNumZeroed(CountX * CountY);
}

bool FScenoLuxMapper::Map(const TArray<FScenoPhotoSource>& Sources, FScenoLuxGrid& InOutGrid,
	const FScenoPhotoOcclusionDelegate& Occlusion, FString& OutError)
{
	OutError.Reset();
	if (InOutGrid.CountX < 1 || InOutGrid.CountY < 1)
	{
		OutError = TEXT("cartographie : grille vide (CountX/CountY doivent etre >= 1)");
		return false;
	}
	const int64 Total = static_cast<int64>(InOutGrid.CountX) * InOutGrid.CountY;
	if (Total > MaxSamples)
	{
		OutError = FString::Printf(
			TEXT("cartographie : %lld echantillons depassent la limite de %lld (reduire la grille)"),
			Total, MaxSamples);
		return false;
	}
	if (Sources.Num() == 0)
	{
		OutError = TEXT("cartographie : aucune source");
		return false;
	}
	if (InOutGrid.AxisXCm.GetSafeNormal().IsNearlyZero() || InOutGrid.AxisYCm.GetSafeNormal().IsNearlyZero())
	{
		OutError = TEXT("cartographie : axes de grille nuls");
		return false;
	}
	if (InOutGrid.Lux.Num() != Total)
	{
		InOutGrid.Lux.SetNumZeroed(Total);
	}

	const float MaintenanceFactor = FMath::Max(0.f, InOutGrid.MaintenanceFactor);
	for (int32 Y = 0; Y < InOutGrid.CountY; ++Y)
	{
		for (int32 X = 0; X < InOutGrid.CountX; ++X)
		{
			const FVector PointCm = InOutGrid.SamplePositionCm(X, Y);
			float Sum = 0.f;
			for (int32 SourceIndex = 0; SourceIndex < Sources.Num(); ++SourceIndex)
			{
				const FScenoPhotoSource& Source = Sources[SourceIndex];
				if (!Source.bEnabled)
				{
					continue;
				}
				float OcclusionTransmission = 1.f;
				if (Occlusion.IsBound())
				{
					if (!Occlusion.Execute(Source.PositionCm, PointCm, SourceIndex, OcclusionTransmission))
					{
						continue;
					}
					OcclusionTransmission = FMath::Clamp(OcclusionTransmission, 0.f, 1.f);
					if (OcclusionTransmission <= 0.f)
					{
						continue;
					}
				}
				// IlluminanceLux inclut deja dimming, gobo, frost, iris et MF : seule
				// l'occlusion (specifique au point) est appliquee ici.
				Sum += ScenoPhotometry::IlluminanceLux(Source, PointCm, MaintenanceFactor)
					* OcclusionTransmission;
			}
			InOutGrid.Lux[Y * InOutGrid.CountX + X] = Sum;
		}
	}
	return true;
}

FScenoLuxStats FScenoLuxMapper::ComputeStats(const FScenoLuxGrid& Grid, const FVector& PointCm)
{
	FScenoLuxStats Stats;
	Stats.SampleCount = Grid.Lux.Num();
	if (Grid.Lux.Num() == 0)
	{
		return Stats;
	}

	float Sum = 0.f;
	float MinValue = TNumericLimits<float>::Max();
	float MaxValue = 0.f;
	for (const float Value : Grid.Lux)
	{
		Sum += Value;
		MinValue = FMath::Min(MinValue, Value);
		MaxValue = FMath::Max(MaxValue, Value);
	}
	Stats.MinLux = MinValue;
	Stats.MaxLux = MaxValue;
	Stats.AverageLux = Sum / static_cast<float>(Grid.Lux.Num());

	int32 X = 0;
	int32 Y = 0;
	if (Grid.CountX > 0 && Grid.CountY > 0)
	{
		const FVector Relative = PointCm - Grid.OriginCm;
		const float Spacing = FMath::Max(0.1f, Grid.SpacingCm);
		X = FMath::Clamp(FMath::RoundToInt(FVector::DotProduct(Relative, Grid.AxisXCm.GetSafeNormal()) / Spacing),
			0, Grid.CountX - 1);
		Y = FMath::Clamp(FMath::RoundToInt(FVector::DotProduct(Relative, Grid.AxisYCm.GetSafeNormal()) / Spacing),
			0, Grid.CountY - 1);
	}
	Stats.LuxAtPoint = Grid.SampleLux(X, Y);
	return Stats;
}

FScenoPhotometryPanel FScenoLuxMapper::BuildPanel(const FScenoLuxGrid& Grid,
	const TArray<FScenoPhotoSource>& Sources, const FString& SelectedSourceId, const FVector& PointCm)
{
	FScenoPhotometryPanel Panel;
	Panel.SelectedSourceId = SelectedSourceId;
	Panel.MaintenanceFactor = Grid.MaintenanceFactor;
	Panel.Stats = ComputeStats(Grid, PointCm);
	BuildLegend(Panel.Stats.MaxLux, Panel.Legend);
	Panel.Assumptions = FString::Printf(
		TEXT("Sources : %d ; MF %.2f ; %d echantillons ; pas d'eclairage indirect ni de diffusion ; ")
		TEXT("occlusion fournie par l'appelant (raycast) ; 1 fc = %.4f lx"),
		Sources.Num(), Grid.MaintenanceFactor, Grid.Lux.Num(), ScenoPhotometry::LuxPerFootCandle);
	return Panel;
}

void FScenoLuxMapper::RescaleMaintenance(FScenoLuxGrid& Grid, float NewMaintenanceFactor)
{
	const float Target = FMath::Max(0.f, NewMaintenanceFactor);
	if (Grid.MaintenanceFactor > 0.f && !FMath::IsNearlyEqual(Grid.MaintenanceFactor, Target))
	{
		const float Ratio = Target / Grid.MaintenanceFactor;
		for (float& Value : Grid.Lux)
		{
			Value *= Ratio;
		}
	}
	Grid.MaintenanceFactor = Target;
}

FLinearColor FScenoLuxMapper::FalseColor(float Lux, float MaxLux)
{
	const FLinearColor Blue(0.05f, 0.10f, 0.70f);
	const FLinearColor Green(0.10f, 0.85f, 0.15f);
	const FLinearColor Red(0.90f, 0.05f, 0.05f);

	const float Denominator = FMath::LogX(10.f, FMath::Max(MaxLux, 10.f));
	const float T = FMath::Clamp(FMath::LogX(10.f, FMath::Max(Lux, MinLogLux)) / Denominator, 0.f, 1.f);
	return T <= 0.5f
		? FMath::Lerp(Blue, Green, T * 2.f)
		: FMath::Lerp(Green, Red, (T - 0.5f) * 2.f);
}

void FScenoLuxMapper::BuildLegend(float MaxLux, TArray<FScenoLuxLegendEntry>& OutLegend)
{
	OutLegend.Reset();
	const float MaxValue = FMath::Max(MaxLux, 10.f);
	const float LogMax = FMath::LogX(10.f, MaxValue);
	constexpr int32 BandCount = 6;
	for (int32 Band = 0; Band < BandCount; ++Band)
	{
		FScenoLuxLegendEntry Entry;
		Entry.MinLux = FMath::Pow(10.f, LogMax * static_cast<float>(Band) / BandCount);
		Entry.MaxLux = FMath::Pow(10.f, LogMax * static_cast<float>(Band + 1) / BandCount);
		Entry.Color = FalseColor(0.5f * (Entry.MinLux + Entry.MaxLux), MaxValue);
		Entry.Label = Entry.MaxLux >= 100.f
			? FString::Printf(TEXT("%.0f - %.0f lx"), Entry.MinLux, Entry.MaxLux)
			: FString::Printf(TEXT("%.1f - %.1f lx"), Entry.MinLux, Entry.MaxLux);
		OutLegend.Add(Entry);
	}
}

FString FScenoLuxMapper::ExportCsv(const FScenoLuxGrid& Grid, const FScenoPhotometryPanel& Panel)
{
	FString Csv;
	Csv.Reserve(Grid.Lux.Num() * 24 + 512);
	Csv += TEXT("\xFEFF");
	Csv += TEXT("# ScenoSuite - cartographie photometrique (etape 16)\n");
	Csv += FString::Printf(
		TEXT("# source=%s; maintenance_factor=%.2f; echantillons=%d; grille=%dx%d; pas_cm=%.1f\n"),
		*Panel.SelectedSourceId, Panel.MaintenanceFactor, Grid.Lux.Num(), Grid.CountX, Grid.CountY,
		Grid.SpacingCm);
	Csv += FString::Printf(TEXT("# hypotheses=%s\n"), *Panel.Assumptions);
	Csv += TEXT("x_cm,y_cm,lux\n");
	for (int32 Y = 0; Y < Grid.CountY; ++Y)
	{
		for (int32 X = 0; X < Grid.CountX; ++X)
		{
			const FVector Position = Grid.SamplePositionCm(X, Y);
			Csv += FString::Printf(TEXT("%.3f,%.3f,%s\n"),
				Position.X, Position.Y, *FormatLux(Grid.SampleLux(X, Y)));
		}
	}
	return Csv;
}

bool FScenoLuxMapper::WriteCsvFile(const FString& FilePath, const FScenoLuxGrid& Grid,
	const FScenoPhotometryPanel& Panel, FString& OutError)
{
	OutError.Reset();
	const FString Csv = ExportCsv(Grid, Panel);
	if (!FFileHelper::SaveStringToFile(Csv, *FilePath,
		FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
	{
		OutError = FString::Printf(TEXT("export CSV : ecriture impossible de '%s'"), *FilePath);
		return false;
	}
	return true;
}
