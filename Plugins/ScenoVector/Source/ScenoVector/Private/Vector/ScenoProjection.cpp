// Copyright Epic Games, Inc. All Rights Reserved.

#include "Vector/ScenoProjection.h"

#include "ScenoUnits.h"
#include "Vector/HiddenLineRemoval.h"
#include "Vector/ScenoVectorLog.h"

namespace
{
	struct FBasis
	{
		FVector U;
		FVector V;
		FVector W;
	};

	FBasis MakeBasis(EScenoAxis Axis)
	{
		switch (Axis)
		{
		case EScenoAxis::X:
			return { FVector(0.0, 1.0, 0.0), FVector(0.0, 0.0, 1.0), FVector(1.0, 0.0, 0.0) };
		case EScenoAxis::Y:
			return { FVector(1.0, 0.0, 0.0), FVector(0.0, 0.0, 1.0), FVector(0.0, 1.0, 0.0) };
		case EScenoAxis::Z:
		default:
			return { FVector(1.0, 0.0, 0.0), FVector(0.0, 1.0, 0.0), FVector(0.0, 0.0, 1.0) };
		}
	}

	double HalfExtentAlong(const FVector& Extent, const FVector& Axis)
	{
		return FMath::Abs(Extent.X * Axis.X) + FMath::Abs(Extent.Y * Axis.Y) + FMath::Abs(Extent.Z * Axis.Z);
	}

	FScenoProjectedRect ProjectBox(const FScenoBoxInstance& Box, const FBasis& Basis)
	{
		const double CenterU = Box.Center | Basis.U;
		const double CenterV = Box.Center | Basis.V;
		const double HalfU = HalfExtentAlong(Box.Extent, Basis.U);
		const double HalfV = HalfExtentAlong(Box.Extent, Basis.V);

		FScenoProjectedRect Rect;
		Rect.MinU = CenterU - HalfU;
		Rect.MaxU = CenterU + HalfU;
		Rect.MinV = CenterV - HalfV;
		Rect.MaxV = CenterV + HalfV;
		Rect.Depth = Box.Center | Basis.W;
		return Rect;
	}

	void EmitSegments(const TArray<TPair<FScenoVec2, FScenoVec2>>& Segments,
		TFunctionRef<FScenoVec2(const FScenoVec2&)> ToPaper, double MinPaperLengthMm,
		const FName& Layer, float WeightMm, FScenoDrawingView& View)
	{
		for (const TPair<FScenoVec2, FScenoVec2>& Segment : Segments)
		{
			const FScenoVec2 A = ToPaper(Segment.Key);
			const FScenoVec2 B = ToPaper(Segment.Value);
			if (A.DistanceTo(B) < MinPaperLengthMm)
			{
				continue;
			}

			FScenoDrawPrimitive& Primitive = View.Primitives.AddDefaulted_GetRef();
			Primitive.Type = EScenoPrimitiveType::Line;
			Primitive.Layer = Layer;
			Primitive.LineWeightMm = WeightMm;
			Primitive.Points.Add(A);
			Primitive.Points.Add(B);
		}
	}
}

FString ScenoScaleText(double Scale)
{
	if (Scale <= 0.0)
	{
		return TEXT("1:?");
	}

	return FString::Printf(TEXT("1:%d"), FMath::RoundToInt(1.0 / Scale));
}

FString ScenoViewTitle(const FScenoProjectionSettings& Settings)
{
	switch (Settings.Type)
	{
	case EScenoViewType::Section:
	{
		const TCHAR* AxisName = Settings.Axis == EScenoAxis::X ? TEXT("X")
			: Settings.Axis == EScenoAxis::Y ? TEXT("Y") : TEXT("Z");
		return FString::Printf(TEXT("Coupe %s=%.2f m  %s"),
			AxisName, ScenoUnits::FromUe(Settings.OffsetCm), *ScenoScaleText(Settings.Scale));
	}
	case EScenoViewType::Elevation:
		return FString::Printf(TEXT("Elevation  %s"), *ScenoScaleText(Settings.Scale));
	case EScenoViewType::Plan:
	default:
		return FString::Printf(TEXT("Plan  %s"), *ScenoScaleText(Settings.Scale));
	}
}

bool ScenoProjectScene(const FScenoScene& Scene, const FScenoProjectionSettings& Settings,
	FScenoDrawingView& OutView, TArray<FScenoProjectedFixture>& OutFixtures, FString& OutError)
{
	OutFixtures.Reset();
	OutError.Reset();

	if (Settings.Scale <= 0.0)
	{
		OutError = TEXT("echelle invalide");
		return false;
	}
	if (Scene.Boxes.Num() == 0)
	{
		OutError = TEXT("scene vide : rien a projeter");
		return false;
	}

	const FBasis Basis = MakeBasis(Settings.Axis);
	const bool bSection = Settings.Type == EScenoViewType::Section;

	// 1. Selection : une coupe ne garde que la geometrie traversee par le plan.
	TArray<const FScenoBoxInstance*> Selected;
	TArray<FScenoProjectedRect> Rects;
	for (const FScenoBoxInstance& Box : Scene.Boxes)
	{
		const FScenoProjectedRect Rect = ProjectBox(Box, Basis);
		if (bSection)
		{
			const double HalfDepth = HalfExtentAlong(Box.Extent, Basis.W);
			if (FMath::Abs(Rect.Depth - Settings.OffsetCm) > HalfDepth)
			{
				continue;
			}
		}
		Selected.Add(&Box);
		Rects.Add(Rect);
	}

	if (Selected.Num() == 0)
	{
		OutError = TEXT("le plan de coupe ne traverse aucune geometrie");
		return false;
	}

	// 2. Cadrage papier.
	double MinU = TNumericLimits<double>::Max();
	double MaxU = TNumericLimits<double>::Lowest();
	double MinV = TNumericLimits<double>::Max();
	double MaxV = TNumericLimits<double>::Lowest();
	for (const FScenoProjectedRect& Rect : Rects)
	{
		MinU = FMath::Min(MinU, Rect.MinU);
		MaxU = FMath::Max(MaxU, Rect.MaxU);
		MinV = FMath::Min(MinV, Rect.MinV);
		MaxV = FMath::Max(MaxV, Rect.MaxV);
	}

	const double MmPerCm = 10.0 * Settings.Scale;
	const double Margin = FMath::Max(0.0, Settings.MarginMm);

	OutView = FScenoDrawingView();
	OutView.Type = Settings.Type;
	OutView.Scale = Settings.Scale;
	OutView.Title = ScenoViewTitle(Settings);
	OutView.PaperWidthMm = FMath::Max(20.0, (MaxU - MinU) * MmPerCm + 2.0 * Margin);
	OutView.PaperHeightMm = FMath::Max(20.0, (MaxV - MinV) * MmPerCm + 2.0 * Margin);

	const auto ToPaper = [MinU, MinV, MmPerCm, Margin](const FScenoVec2& World)
	{
		return FScenoVec2((World.X - MinU) * MmPerCm + Margin, (World.Y - MinV) * MmPerCm + Margin);
	};

	// 3. Aretes visibles, symboles et cables.
	for (int32 Index = 0; Index < Selected.Num(); ++Index)
	{
		const FScenoBoxInstance& Box = *Selected[Index];
		const FScenoProjectedRect& Rect = Rects[Index];
		const FName Layer = Box.bStructure ? FName(TEXT("structures")) : FName(TEXT("fixtures"));
		const float Weight = Box.bStructure ? 0.35f : 0.25f;

		TArray<TPair<FScenoVec2, FScenoVec2>> Segments;
		if (bSection || !Settings.bRemoveHiddenLines)
		{
			ScenoHiddenLine::AddRectEdges(Rect, Segments);
		}
		else
		{
			ScenoHiddenLine::AddVisibleEdges(Rect, Rects, Settings.HiddenLineSamples, Segments);
		}

		EmitSegments(Segments, ToPaper, Settings.SimplifyToleranceMm, Layer, Weight, OutView);

		FScenoProjectedFixture Fixture;
		Fixture.Id = Box.Id;
		Fixture.CenterMm = ToPaper(Rect.Center());
		Fixture.YawDeg = Box.YawDeg;
		Fixture.SymbolId = Box.SymbolId;
		Fixture.Label = Box.Label;
		Fixture.bVisible = Segments.Num() > 0;
		Fixture.bStructure = Box.bStructure;
		OutFixtures.Add(Fixture);
	}

	// Les cables ne se tracent que sur le plan (ils n'ont pas de sens en elevation).
	if (Settings.Type == EScenoViewType::Plan)
	{
		for (const FScenoCableRun& Cable : Scene.Cables)
		{
			FScenoDrawPrimitive& Primitive = OutView.Primitives.AddDefaulted_GetRef();
			Primitive.Type = EScenoPrimitiveType::Line;
			Primitive.Layer = TEXT("cables");
			Primitive.LineWeightMm = 0.13f;
			Primitive.Color = FLinearColor(0.45f, 0.45f, 0.45f, 1.0f);
			Primitive.Points.Add(ToPaper(FScenoVec2(Cable.From.X, Cable.From.Y)));
			Primitive.Points.Add(ToPaper(FScenoVec2(Cable.To.X, Cable.To.Y)));
		}
	}

	UE_LOG(LogScenoVector, Verbose, TEXT("[ScenoVector] %s : %d boites, %d primitives, papier %.1f x %.1f mm"),
		*OutView.Title, Selected.Num(), OutView.Primitives.Num(), OutView.PaperWidthMm, OutView.PaperHeightMm);

	return true;
}
