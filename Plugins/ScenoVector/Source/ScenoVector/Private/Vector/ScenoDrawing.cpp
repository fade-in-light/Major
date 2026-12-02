// Copyright Epic Games, Inc. All Rights Reserved.

#include "Vector/ScenoDrawing.h"

#include "Vector/ScenoDimension.h"
#include "Vector/ScenoVectorExport.h"
#include "Vector/ScenoVectorLog.h"

namespace
{
	/** Symbole absent de la bibliotheque : carre de 6 mm + etiquette, pour ne jamais perdre la fixture. */
	void InsertFallbackSymbol(FScenoDrawingView& View, const FScenoProjectedFixture& Fixture)
	{
		constexpr double HalfSizeMm = 3.0;
		FScenoDrawPrimitive& Primitive = View.Primitives.AddDefaulted_GetRef();
		Primitive.Type = EScenoPrimitiveType::Polyline;
		Primitive.Layer = TEXT("symbols");
		Primitive.LineWeightMm = 0.18f;
		Primitive.SymbolId = Fixture.SymbolId;

		const FScenoVec2& Center = Fixture.CenterMm;
		Primitive.Points.Add(FScenoVec2(Center.X - HalfSizeMm, Center.Y - HalfSizeMm));
		Primitive.Points.Add(FScenoVec2(Center.X + HalfSizeMm, Center.Y - HalfSizeMm));
		Primitive.Points.Add(FScenoVec2(Center.X + HalfSizeMm, Center.Y + HalfSizeMm));
		Primitive.Points.Add(FScenoVec2(Center.X - HalfSizeMm, Center.Y + HalfSizeMm));
		Primitive.Points.Add(FScenoVec2(Center.X - HalfSizeMm, Center.Y - HalfSizeMm));

		if (!Fixture.Label.IsEmpty())
		{
			FScenoDrawPrimitive& Text = View.Primitives.AddDefaulted_GetRef();
			Text.Type = EScenoPrimitiveType::Text;
			Text.Layer = TEXT("symbols");
			Text.Text = Fixture.Label;
			Text.TextHeightMm = 2.0f;
			Text.Points.Add(FScenoVec2(Center.X, Center.Y - HalfSizeMm - 2.5));
		}
	}
}

FString FScenoDrawing::MakeCacheKey(const FScenoProjectionSettings& Settings)
{
	return FString::Printf(TEXT("%d|%d|%.3f|%.5f|%.2f|%d|%d"),
		static_cast<int32>(Settings.Type), static_cast<int32>(Settings.Axis), Settings.OffsetCm,
		Settings.Scale, Settings.MarginMm, Settings.bRemoveHiddenLines ? 1 : 0,
		Settings.HiddenLineSamples);
}

void FScenoDrawing::SetScene(const FScenoScene& InScene)
{
	Scene = InScene;
	Cache.Reset();
}

bool FScenoDrawing::LoadSceneFromDatabase(FScenoDatabase& Database, const FString& ProjectId, FString& OutError)
{
	FScenoScene Loaded;
	if (!ScenoLoadSceneFromDatabase(Database, ProjectId, Loaded, OutError))
	{
		return false;
	}
	SetScene(Loaded);
	return true;
}

const FScenoDrawingView* FScenoDrawing::GetView(const FScenoProjectionSettings& Settings, FString& OutError)
{
	OutError.Reset();

	if (Symbols.Num() == 0)
	{
		FString SymbolError;
		if (!Symbols.LoadFromPlugin(SymbolError))
		{
			// La generation reste possible : les fixtures tombent sur le symbole de secours.
			UE_LOG(LogScenoVector, Warning, TEXT("[ScenoVector] Symboles indisponibles : %s"), *SymbolError);
		}
	}

	const FString Key = MakeCacheKey(Settings);
	if (const FScenoDrawingView* Cached = Cache.Find(Key))
	{
		++CacheHits;
		return Cached;
	}

	TArray<FScenoProjectedFixture> ProjectedFixtures;
	FScenoDrawingView View;
	if (!ScenoProjectScene(Scene, Settings, View, ProjectedFixtures, OutError))
	{
		return nullptr;
	}

	for (const FScenoProjectedFixture& Fixture : ProjectedFixtures)
	{
		if (Fixture.SymbolId.IsEmpty())
		{
			continue;
		}

		const FScenoSymbol* Symbol = Symbols.Find(Fixture.SymbolId);
		if (Symbol != nullptr)
		{
			// Sur un plan, le symbole suit l'orientation de la fixture ; en elevation, il est droit.
			const double Rotation = (Settings.Type == EScenoViewType::Plan) ? Fixture.YawDeg : 0.0;
			ScenoInsertSymbol(View, *Symbol, Fixture.CenterMm, Rotation, Fixture.Label);
		}
		else
		{
			InsertFallbackSymbol(View, Fixture);
		}
	}

	ScenoAddAutomaticDimensions(View, Scene, Settings);
	ScenoBuildDimensionPrimitives(View);

	++Builds;
	FScenoDrawingView& Stored = Cache.Add(Key, MoveTemp(View));
	return &Stored;
}

bool FScenoDrawing::ExportSvg(const FScenoProjectionSettings& Settings, const FString& Path, FString& OutError)
{
	const FScenoDrawingView* View = GetView(Settings, OutError);
	return View != nullptr && ScenoVectorExport::WriteSvg(*View, Path, OutError);
}

bool FScenoDrawing::ExportPdf(const FScenoProjectionSettings& Settings, const FString& Path, FString& OutError)
{
	const FScenoDrawingView* View = GetView(Settings, OutError);
	return View != nullptr && ScenoVectorExport::WritePdf(*View, Path, OutError);
}

void FScenoDrawing::Invalidate(const FScenoChangeSet& ChangeSet)
{
	const bool bAffectsGeometry =
		ChangeSet.Kind == EScenoEntityKind::Fixture || ChangeSet.Kind == EScenoEntityKind::Cable;

	if (!bAffectsGeometry)
	{
		return;
	}

	Cache.Reset();
	++Invalidations;
}

void FScenoDrawing::InvalidateAll()
{
	Cache.Reset();
	++Invalidations;
}
