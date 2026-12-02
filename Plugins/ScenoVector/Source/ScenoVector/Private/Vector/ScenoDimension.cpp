// Copyright Epic Games, Inc. All Rights Reserved.

#include "Vector/ScenoDimension.h"

#include "ScenoUnits.h"

namespace
{
	const FName DimensionLayer(TEXT("dimensions"));

	bool ComputeContentBounds(const FScenoDrawingView& View, FScenoVec2& OutMin, FScenoVec2& OutMax)
	{
		bool bAny = false;
		for (const FScenoDrawPrimitive& Primitive : View.Primitives)
		{
			// Les cotations et les symboles ne definissent pas l'encombrement : seule la geometrie compte.
			if (Primitive.Layer == DimensionLayer || Primitive.Layer == FName(TEXT("symbols"))
				|| Primitive.Type == EScenoPrimitiveType::Text)
			{
				continue;
			}
			for (const FScenoVec2& Point : Primitive.Points)
			{
				OutMin = bAny ? FScenoVec2(FMath::Min(OutMin.X, Point.X), FMath::Min(OutMin.Y, Point.Y)) : Point;
				OutMax = bAny ? FScenoVec2(FMath::Max(OutMax.X, Point.X), FMath::Max(OutMax.Y, Point.Y)) : Point;
				bAny = true;
			}
		}
		return bAny;
	}

	void AddSegment(FScenoDrawingView& View, const FScenoVec2& A, const FScenoVec2& B)
	{
		FScenoDrawPrimitive& Primitive = View.Primitives.AddDefaulted_GetRef();
		Primitive.Type = EScenoPrimitiveType::Line;
		Primitive.Layer = DimensionLayer;
		Primitive.LineWeightMm = 0.13f;
		Primitive.Points.Add(A);
		Primitive.Points.Add(B);
	}

	void AddText(FScenoDrawingView& View, const FScenoVec2& Position, const FString& Text)
	{
		FScenoDrawPrimitive& Primitive = View.Primitives.AddDefaulted_GetRef();
		Primitive.Type = EScenoPrimitiveType::Text;
		Primitive.Layer = DimensionLayer;
		Primitive.Text = Text;
		Primitive.TextHeightMm = 2.5f;
		Primitive.Points.Add(Position);
	}
}

void ScenoAddManualDimension(FScenoDrawingView& View, const FScenoVec2& Start, const FScenoVec2& End,
	double OffsetMm, const FString& TextOverride)
{
	FScenoDimension& Dimension = View.Dimensions.AddDefaulted_GetRef();
	Dimension.Type = EScenoDimensionType::Linear;
	Dimension.Start = Start;
	Dimension.End = End;
	Dimension.OffsetMm = OffsetMm;
	Dimension.Text = TextOverride;
	Dimension.bManual = true;
}

int32 ScenoAddAutomaticDimensions(FScenoDrawingView& View, const FScenoScene& Scene,
	const FScenoProjectionSettings& Settings)
{
	FScenoVec2 Min;
	FScenoVec2 Max;
	if (!ComputeContentBounds(View, Min, Max))
	{
		return 0;
	}

	int32 Added = 0;

	// Encombrement horizontal (sous le contenu).
	ScenoAddManualDimension(View, FScenoVec2(Min.X, Min.Y), FScenoVec2(Max.X, Min.Y), -14.0);
	++Added;

	// Encombrement vertical (a gauche du contenu).
	ScenoAddManualDimension(View, FScenoVec2(Min.X, Min.Y), FScenoVec2(Min.X, Max.Y), -14.0);
	++Added;

	// Sur un plan : entraxe des deux premiers axes de fixtures distincts.
	if (View.Type == EScenoViewType::Plan && Scene.Boxes.Num() >= 2)
	{
		const double MmPerCm = 10.0 * Settings.Scale;
		TArray<double> Axes;
		for (const FScenoBoxInstance& Box : Scene.Boxes)
		{
			Axes.AddUnique(FMath::RoundToDouble(Box.Center.X * MmPerCm) / MmPerCm);
		}
		Axes.Sort();

		if (Axes.Num() >= 2)
		{
			// L'entraxe se mesure en papier : delta monde x echelle ; seules les extremites comptent.
			const double DeltaCm = Axes[1] - Axes[0];
			if (DeltaCm * MmPerCm > 1.0)
			{
				ScenoAddManualDimension(View, FScenoVec2(Min.X, Min.Y),
					FScenoVec2(Min.X + DeltaCm * MmPerCm, Min.Y), -26.0,
					FString::Printf(TEXT("entraxe %.2f m"), ScenoUnits::FromUe(DeltaCm)));
				++Added;
			}
		}
	}

	return Added;
}

void ScenoBuildDimensionPrimitives(FScenoDrawingView& View)
{
	// Idempotence : on retire les primitives de cote precedentes.
	View.Primitives.RemoveAll([](const FScenoDrawPrimitive& Primitive)
	{
		return Primitive.Layer == DimensionLayer;
	});

	for (const FScenoDimension& Dimension : View.Dimensions)
	{
		if (Dimension.Type == EScenoDimensionType::Radius)
		{
			const double Radius = Dimension.Start.DistanceTo(Dimension.End);
			if (Radius <= KINDA_SMALL_NUMBER)
			{
				continue;
			}

			const FScenoVec2 Direction = (Dimension.End - Dimension.Start) * (1.0 / Radius);
			const FScenoVec2 Normal(-Direction.Y, Direction.X);
			AddSegment(View, Dimension.Start, Dimension.End);
			const FScenoVec2 Arrow = Dimension.End - Direction * 2.0;
			AddSegment(View, Arrow + Normal * 1.0, Dimension.End);
			AddSegment(View, Arrow - Normal * 1.0, Dimension.End);
			AddText(View, Dimension.End + Normal * 2.4,
				Dimension.Text.IsEmpty() ? FString::Printf(TEXT("R %.2f m"), Radius / View.Scale / 1000.0) : Dimension.Text);
			continue;
		}

		if (Dimension.Type == EScenoDimensionType::Angular)
		{
			const FScenoVec2 Ray = Dimension.End - Dimension.Start;
			const double Radius = Ray.Length();
			if (Radius <= KINDA_SMALL_NUMBER)
			{
				continue;
			}

			const double StartAngle = FMath::Atan2(Ray.Y, Ray.X);
			const double Sweep = FMath::DegreesToRadians(Dimension.OffsetMm);
			constexpr int32 Steps = 12;

			FScenoDrawPrimitive& Arc = View.Primitives.AddDefaulted_GetRef();
			Arc.Type = EScenoPrimitiveType::Polyline;
			Arc.Layer = DimensionLayer;
			Arc.LineWeightMm = 0.13f;
			for (int32 Step = 0; Step <= Steps; ++Step)
			{
				const double Angle = StartAngle + Sweep * Step / Steps;
				Arc.Points.Add(Dimension.Start + FScenoVec2(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius));
			}

			AddSegment(View, Dimension.Start, Dimension.End);
			AddSegment(View, Dimension.Start,
				Dimension.Start + FScenoVec2(FMath::Cos(StartAngle + Sweep) * Radius, FMath::Sin(StartAngle + Sweep) * Radius));
			AddText(View, Arc.Points[Steps / 2],
				Dimension.Text.IsEmpty() ? FString::Printf(TEXT("%.1f\u00B0"), Dimension.OffsetMm) : Dimension.Text);
			continue;
		}

		const FScenoVec2 Delta = Dimension.End - Dimension.Start;
		const double Length = Delta.Length();
		if (Length <= KINDA_SMALL_NUMBER)
		{
			continue;
		}

		const FScenoVec2 Direction = Delta * (1.0 / Length);
		const FScenoVec2 Normal(-Direction.Y, Direction.X);
		const FScenoVec2 Offset = Normal * Dimension.OffsetMm;

		const FScenoVec2 A = Dimension.Start + Offset;
		const FScenoVec2 B = Dimension.End + Offset;

		// Lignes d'attache qui depassent la ligne de cote de 2 mm.
		const FScenoVec2 Overshoot = Normal * (Dimension.OffsetMm < 0.0 ? -2.0 : 2.0);
		AddSegment(View, Dimension.Start, A + Overshoot);
		AddSegment(View, Dimension.End, B + Overshoot);

		// Ligne de cote.
		AddSegment(View, A, B);

		// Traits obliques normalises (2 mm, 45 degres).
		const FScenoVec2 Ticks = (Direction * 1.0 + Normal * 1.0) * 1.0;
		AddSegment(View, A - Ticks, A + Ticks);
		AddSegment(View, B - Ticks, B + Ticks);

		const FString Label = Dimension.Text.IsEmpty()
			? FString::Printf(TEXT("%.2f m"), Length / View.Scale / 1000.0)
			: Dimension.Text;

		const FScenoVec2 Midpoint = (A + B) * 0.5;
		const FScenoVec2 TextAnchor = Midpoint + Normal * (Dimension.OffsetMm < 0.0 ? -1.2 : 2.4);
		AddText(View, TextAnchor, Label);
	}
}
