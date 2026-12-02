// Copyright Epic Games, Inc. All Rights Reserved.

#include "Calc/ScenoRiggingOverlay.h"

bool ScenoRiggingOverlayBuilder::Build(const FScenoStructure& Structure, const FScenoStructureResult& Result,
	FScenoRiggingOverlay& OutOverlay, FString& OutError, double Exaggeration, int32 Samples)
{
	OutOverlay = FScenoRiggingOverlay();

	if (Result.Spans.Num() == 0 && Result.Hoists.Num() == 0)
	{
		OutError = TEXT("aucun resultat : lancer le calcul avant de construire l'overlay");
		return false;
	}

	OutOverlay.NumCritical = Result.NumCritical;
	OutOverlay.NumWarnings = Result.NumWarnings;
	Exaggeration = FMath::Max(1.0, Exaggeration);
	Samples = FMath::Clamp(Samples, 2, 513);

	// Un compteur par etat, indexe par la valeur de l'enum (Unknown, Ok, Warning, Critical).
	int32 StatusCounts[4] = { 0, 0, 0, 0 };

	for (const FScenoSpanResult& SpanResult : Result.Spans)
	{
		const FScenoTrussSpan* Span = Structure.Spans.FindByPredicate(
			[&SpanResult](const FScenoTrussSpan& Candidate) { return Candidate.Id == SpanResult.SpanId; });
		if (Span == nullptr)
		{
			OutError = FString::Printf(TEXT("travee '%s' absente de la structure"), *SpanResult.SpanId);
			return false;
		}

		FScenoRiggingSpanVisual Visual;
		Visual.SpanId = SpanResult.SpanId;
		Visual.Status = SpanResult.Status;
		Visual.Color = ScenoSafetyFactors::StatusColor(SpanResult.Status);
		Visual.Utilization = SpanResult.Utilization;
		Visual.MaxDeflectionMm = SpanResult.MaxDeflectionMm;
		Visual.Exaggeration = Exaggeration;

		const FScenoHoistPoint* HoistA = Span->HoistAId.IsEmpty() ? nullptr : Structure.FindHoist(Span->HoistAId);
		const FScenoHoistPoint* HoistB = Span->HoistBId.IsEmpty() ? nullptr : Structure.FindHoist(Span->HoistBId);
		if (HoistA != nullptr && HoistB != nullptr)
		{
			Visual.AxisPoints.Add(HoistA->Position);
			Visual.AxisPoints.Add(HoistB->Position);

			const FScenoTrussSection* Section = Structure.FindSection(Span->SectionId);
			if (Section != nullptr)
			{
				// Fleche en cm dans la scene, exageree (x100 par defaut) et dirigee vers le bas.
				const double ToCentimeters = Exaggeration / 10.0;
				Visual.DeflectionPoints.Reserve(Samples);
				for (int32 Index = 0; Index < Samples; ++Index)
				{
					const double T = static_cast<double>(Index) / static_cast<double>(Samples - 1);
					FVector Point = FMath::Lerp(HoistA->Position, HoistB->Position, T);
					const double DeflectionMm = ScenoTrussSolver::DeflectionAtMm(*Span, *Section,
						T * Span->LengthM);
					Point.Z -= DeflectionMm * ToCentimeters;
					Visual.DeflectionPoints.Add(Point);
				}
			}
		}

		Visual.Label = FString::Printf(TEXT("%s %.0f %% - f %.1f mm (x%.0f)"),
			*Visual.SpanId, SpanResult.Utilization * 100.0, SpanResult.MaxDeflectionMm, Exaggeration);

				++StatusCounts[static_cast<int32>(Visual.Status)];
		OutOverlay.Spans.Add(MoveTemp(Visual));
	}

	for (const FScenoHoistResult& HoistResult : Result.Hoists)
	{
		const FScenoHoistPoint* Hoist = Structure.FindHoist(HoistResult.HoistId);

		FScenoRiggingHoistVisual Visual;
		Visual.HoistId = HoistResult.HoistId;
		Visual.Position = Hoist != nullptr ? Hoist->Position : FVector::ZeroVector;
		Visual.LoadKg = HoistResult.LoadKg;
		Visual.CapacityKg = HoistResult.CapacityKg;
		Visual.SafetyFactor = HoistResult.SafetyFactor;
		Visual.Status = HoistResult.Status;
		Visual.Color = ScenoSafetyFactors::StatusColor(HoistResult.Status);
		Visual.Label = FString::Printf(TEXT("%s %.0f/%.0f kg (%.2f:1)"),
			*(HoistResult.Name.IsEmpty() ? HoistResult.HoistId : HoistResult.Name),
			HoistResult.LoadKg, HoistResult.CapacityKg, HoistResult.SafetyFactor);

		++StatusCounts[static_cast<int32>(Visual.Status)];
		OutOverlay.Hoists.Add(MoveTemp(Visual));
	}

	for (int32 StatusIndex = 0; StatusIndex < UE_ARRAY_COUNT(StatusCounts); ++StatusIndex)
	{
		if (StatusCounts[StatusIndex] <= 0)
		{
			continue;
		}
		const EScenoRiggingStatus Status = static_cast<EScenoRiggingStatus>(StatusIndex);
		FScenoRiggingLegendEntry Entry;
		Entry.Status = Status;
		Entry.Color = ScenoSafetyFactors::StatusColor(Status);
		Entry.Label = ScenoSafetyFactors::StatusLabel(Status);
		Entry.Count = StatusCounts[StatusIndex];
		OutOverlay.Legend.Add(Entry);
	}

	return true;
}
