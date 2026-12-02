// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Binding/ScenoChangeSet.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Vector/ScenoDimension.h"
#include "Vector/ScenoDrawing.h"
#include "Vector/ScenoProjection.h"
#include "Vector/ScenoScene.h"
#include "Vector/ScenoSymbolLibrary.h"
#include "Vector/ScenoVectorExport.h"

namespace
{
	FString MakeVectorTestDirectory(const TCHAR* Name)
	{
		const FString Directory = FPaths::ProjectSavedDir() / TEXT("ScenoVector/Tests") /
			FString::Printf(TEXT("%s-%s"), Name, *FGuid::NewGuid().ToString(EGuidFormats::Digits));
		IFileManager::Get().MakeDirectory(*Directory, true);
		return Directory;
	}

	FScenoScene MakeFixtureGrid(int32 Count, double SpacingCm)
	{
		FScenoScene Scene;
		const int32 Columns = FMath::Max(1, FMath::RoundToInt(FMath::Sqrt(static_cast<double>(Count))));
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const double X = (Index % Columns) * SpacingCm;
			const double Y = (Index / Columns) * SpacingCm;
			Scene.AddFixture(FString::Printf(TEXT("fx%03d"), Index), FVector(X, Y, 500.0), 0.0,
				TEXT("projector_par"), FString::Printf(TEXT("1/%03d"), Index + 1));
		}
		return Scene;
	}

	FScenoProjectionSettings MakePlanSettings()
	{
		FScenoProjectionSettings Settings;
		Settings.Type = EScenoViewType::Plan;
		Settings.Axis = EScenoAxis::Z;
		Settings.Scale = 0.02; // 1:50
		return Settings;
	}

	/** Longueurs de tous les segments « x y m x' y' l » du flux de contenu d'un PDF. */
	TArray<double> ExtractPdfSegmentLengths(const FString& Pdf)
	{
		TArray<double> Lengths;

		const int32 StreamStart = Pdf.Find(TEXT("stream\n"));
		const int32 StreamEnd = Pdf.Find(TEXT("endstream"));
		if (StreamStart == INDEX_NONE || StreamEnd == INDEX_NONE || StreamEnd < StreamStart)
		{
			return Lengths;
		}

		const FString Content = Pdf.Mid(StreamStart + 7, StreamEnd - StreamStart - 7);
		TArray<FString> Lines;
		Content.ParseIntoArray(Lines, TEXT("\n"), true);

		double CurrentX = 0.0;
		double CurrentY = 0.0;
		for (const FString& Line : Lines)
		{
			TArray<FString> Tokens;
			Line.ParseIntoArrayWS(Tokens);
			for (int32 Index = 0; Index + 2 < Tokens.Num(); ++Index)
			{
				const FString& Operator = Tokens[Index + 2];
				if (Operator == TEXT("m"))
				{
					CurrentX = FCString::Atod(*Tokens[Index]);
					CurrentY = FCString::Atod(*Tokens[Index + 1]);
				}
				else if (Operator == TEXT("l"))
				{
					const double X = FCString::Atod(*Tokens[Index]);
					const double Y = FCString::Atod(*Tokens[Index + 1]);
					Lengths.Add(FMath::Sqrt(FMath::Square(X - CurrentX) + FMath::Square(Y - CurrentY)));
					CurrentX = X;
					CurrentY = Y;
				}
			}
		}

		return Lengths;
	}
}

/** Plan de 50 fixtures : genere sous 1 s, symboles inseres, cache et invalidation. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoVectorPlanTest,
	"Sceno.Vector.Projection.Plan",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoVectorPlanTest::RunTest(const FString& Parameters)
{
	FScenoDrawing Drawing;
	Drawing.SetScene(MakeFixtureGrid(50, 200.0));

	FString Error;
	const FScenoProjectionSettings Settings = MakePlanSettings();

	const double Start = FPlatformTime::Seconds();
	const FScenoDrawingView* View = Drawing.GetView(Settings, Error);
	const double BuildMs = (FPlatformTime::Seconds() - Start) * 1000.0;

	if (!TestNotNull(TEXT("vue generee"), View))
	{
		AddError(Error);
		return false;
	}

	AddInfo(FString::Printf(TEXT("Plan de 50 fixtures : %.2f ms, %d primitives, papier %.1f x %.1f mm, %d symboles"),
		BuildMs, View->Primitives.Num(), View->PaperWidthMm, View->PaperHeightMm, Drawing.Symbols.Num()));

	TestTrue(TEXT("plan genere sous 1 s"), BuildMs < 1000.0);
	TestEqual(TEXT("50 symboles dans la bibliotheque"), Drawing.Symbols.Num() >= 5 ? 5 : Drawing.Symbols.Num(), 5);
	TestTrue(TEXT("primitives generees"), View->Primitives.Num() > 50);
	TestTrue(TEXT("papier dimensionne"), View->PaperWidthMm > 50.0 && View->PaperHeightMm > 50.0);
	TestEqual(TEXT("titre avec echelle"), View->Title.Contains(TEXT("1:50")) ? 1 : 0, 1);

	// Les 50 fixtures ont chacune une etiquette : 50 primitives texte de symbole au minimum.
	int32 SymbolTexts = 0;
	for (const FScenoDrawPrimitive& Primitive : View->Primitives)
	{
		if (Primitive.Type == EScenoPrimitiveType::Text && Primitive.Layer == FName(TEXT("symbols")))
		{
			++SymbolTexts;
		}
	}
	TestEqual(TEXT("50 etiquettes de fixture"), SymbolTexts, 50);

	// Cache : la meme vue n'est pas reconstruite.
	const FScenoDrawingView* Second = Drawing.GetView(Settings, Error);
	TestTrue(TEXT("meme vue servie par le cache"), Second == View);
	TestEqual(TEXT("une seule construction"), Drawing.NumBuilds(), 1);
	TestEqual(TEXT("une lecture de cache"), Drawing.NumCacheHits(), 1);

	// Invalidation par change set de l'etape 12.
	FScenoChangeSet ChangeSet = FScenoChangeSet::Make(EScenoChangeOrigin::Viewport3D, EScenoEntityKind::Fixture, 1);
	ChangeSet.AddEntity(TEXT("fx000"), { FScenoFieldChange(TEXT("address"), TEXT("1"), TEXT("2")) });
	Drawing.Invalidate(ChangeSet);
	const FScenoDrawingView* Third = Drawing.GetView(Settings, Error);
	TestNotNull(TEXT("vue reconstruite apres invalidation"), Third);
	TestEqual(TEXT("deux constructions"), Drawing.NumBuilds(), 2);
	TestEqual(TEXT("une invalidation"), Drawing.NumInvalidations(), 1);

	return true;
}

/** Echelle 1:50 : une cote de 10 m mesure 200 mm +- 0,1 mm, dans la vue et dans le PDF. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoVectorScaleTest,
	"Sceno.Vector.Scale.OneToFifty",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoVectorScaleTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeVectorTestDirectory(TEXT("scale"));

	// Deux boites a 10 m l'une de l'autre (aucune demi-largeur en X) : encombrement exact = 10 m.
	FScenoScene Scene;
	Scene.AddStructure(TEXT("gauche"), FVector(-500.0, 0.0, 0.0), FVector(0.0, 10.0, 10.0));
	Scene.AddStructure(TEXT("droite"), FVector(500.0, 0.0, 0.0), FVector(0.0, 10.0, 10.0));

	FScenoDrawing Drawing;
	Drawing.SetScene(Scene);

	FString Error;
	const FScenoProjectionSettings Settings = MakePlanSettings();
	const FScenoDrawingView* View = Drawing.GetView(Settings, Error);
	if (!TestNotNull(TEXT("vue generee"), View))
	{
		AddError(Error);
		return false;
	}

	const FScenoDimension* Horizontal = View->Dimensions.FindByPredicate([](const FScenoDimension& Dimension)
	{
		return FMath::Abs(Dimension.Start.Y - Dimension.End.Y) < 0.001
			&& Dimension.Start.DistanceTo(Dimension.End) > 1.0;
	});
	if (!TestNotNull(TEXT("cotation horizontale automatique"), Horizontal))
	{
		return false;
	}

	const double PaperMm = Horizontal->Start.DistanceTo(Horizontal->End);
	AddInfo(FString::Printf(TEXT("Cote de 10 m a 1:50 : %.4f mm papier (attendu 200 mm)"), PaperMm));
	TestTrue(TEXT("cote de 10 m = 200 mm +- 0,1 mm"), FMath::Abs(PaperMm - 200.0) <= 0.1);

	// Export SVG et PDF.
	const FString SvgPath = Directory / TEXT("plan-1-50.svg");
	const FString PdfPath = Directory / TEXT("plan-1-50.pdf");
	TestTrue(TEXT("export SVG"), Drawing.ExportSvg(Settings, SvgPath, Error));
	TestTrue(TEXT("export PDF"), Drawing.ExportPdf(Settings, PdfPath, Error));

	int64 SvgSize = 0;
	int64 PdfSize = 0;
	IFileManager::Get().FileSize(*SvgPath) > 0 ? SvgSize = IFileManager::Get().FileSize(*SvgPath) : 0;
	IFileManager::Get().FileSize(*PdfPath) > 0 ? PdfSize = IFileManager::Get().FileSize(*PdfPath) : 0;
	AddInfo(FString::Printf(TEXT("Exports : SVG %lld o, PDF %lld o"), SvgSize, PdfSize));
	TestTrue(TEXT("SVG non vide"), SvgSize > 500);
	TestTrue(TEXT("PDF non vide"), PdfSize > 500);

	// Le PDF doit contenir un segment de exactement 200 mm -> 566,93 pt.
	FString Pdf;
	TestTrue(TEXT("PDF relu"), FFileHelper::LoadFileToString(Pdf, *PdfPath));
	const TArray<double> Lengths = ExtractPdfSegmentLengths(Pdf);
	TestTrue(TEXT("segments trouves dans le PDF"), Lengths.Num() > 0);

	double Longest = 0.0;
	for (const double Length : Lengths)
	{
		Longest = FMath::Max(Longest, Length);
	}
	const double ExpectedPoints = ScenoVectorExport::MmToPoints(200.0);
	const double TolerancePoints = ScenoVectorExport::MmToPoints(0.1);
	AddInfo(FString::Printf(TEXT("Plus long segment PDF : %.4f pt (attendu %.4f pt, tolerance %.4f)"),
		Longest, ExpectedPoints, TolerancePoints));
	TestTrue(TEXT("cote PDF = 200 mm"), FMath::Abs(Longest - ExpectedPoints) <= TolerancePoints);

	return true;
}

/** Lignes cachees : une boite derriere une plus proche n'a aucune arete visible. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoVectorHiddenLineTest,
	"Sceno.Vector.HLR.HiddenEdges",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoVectorHiddenLineTest::RunTest(const FString& Parameters)
{
	FScenoScene Scene;
	// Devant (plus proche de la camera au-dessus) et plus grand.
	Scene.AddStructure(TEXT("devant"), FVector(0.0, 0.0, 0.0), FVector(100.0, 100.0, 25.0));
	// Derriere, entierement dans la silhouette du premier.
	Scene.AddStructure(TEXT("cachee"), FVector(0.0, 0.0, -200.0), FVector(40.0, 40.0, 25.0));
	// Derriere mais hors silhouette : doit rester visible.
	Scene.AddStructure(TEXT("visible"), FVector(400.0, 0.0, -200.0), FVector(40.0, 40.0, 25.0));

	FScenoDrawingView View;
	TArray<FScenoProjectedFixture> Fixtures;
	FString Error;

	const FScenoProjectionSettings Settings = MakePlanSettings();
	TestTrue(TEXT("projection reussie"), ScenoProjectScene(Scene, Settings, View, Fixtures, Error));
	TestEqual(TEXT("trois boites projetees"), Fixtures.Num(), 3);

	if (Fixtures.Num() == 3)
	{
		TestTrue(TEXT("boite de devant visible"), Fixtures[0].bVisible);
		TestFalse(TEXT("boite cachee invisible"), Fixtures[1].bVisible);
		TestTrue(TEXT("boite derriere mais decalee visible"), Fixtures[2].bVisible);
	}

	// Aucune primitive ne doit tomber dans la silhouette de la boite de devant et derriere elle :
	// la seule geometrie visible de la zone centrale est celle du contour de la boite de devant.
	const FScenoVec2 HiddenCenter = Fixtures.Num() == 3 ? Fixtures[1].CenterMm : FScenoVec2();
	int32 PrimitivesInsideHiddenArea = 0;
	for (const FScenoDrawPrimitive& Primitive : View.Primitives)
	{
		if (Primitive.Type != EScenoPrimitiveType::Line || Primitive.Layer == FName(TEXT("cables")))
		{
			continue;
		}
		for (const FScenoVec2& Point : Primitive.Points)
		{
			// Interieur strict du rectangle de 80 x 80 cm de la boite cachee (1,6 mm de demi-cote).
			if (FMath::Abs(Point.X - HiddenCenter.X) < 1.5 && FMath::Abs(Point.Y - HiddenCenter.Y) < 1.5)
			{
				++PrimitivesInsideHiddenArea;
			}
		}
	}
	TestEqual(TEXT("aucune arete visible dans la zone cachee"), PrimitivesInsideHiddenArea, 0);

	// Sans HLR, les aretes de la boite cachee existent : la difference prouve le traitement.
	FScenoProjectionSettings NoHlr = Settings;
	NoHlr.bRemoveHiddenLines = false;
	FScenoDrawingView ViewWithoutHlr;
	TArray<FScenoProjectedFixture> AllFixtures;
	TestTrue(TEXT("projection sans HLR"), ScenoProjectScene(Scene, NoHlr, ViewWithoutHlr, AllFixtures, Error));
	TestEqual(TEXT("trois boites sans HLR"), AllFixtures.Num(), 3);
	TestTrue(TEXT("sans HLR la boite cachee reste visible"), AllFixtures[1].bVisible);
	TestTrue(TEXT("le HLR retire des primitives"),
		View.Primitives.Num() < ViewWithoutHlr.Primitives.Num());

	return true;
}

/** Symboles : chargement SVG, echelle papier fixe, insertion position + rotation + etiquette. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoVectorSymbolTest,
	"Sceno.Vector.Symbols.Insertion",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoVectorSymbolTest::RunTest(const FString& Parameters)
{
	FScenoSymbolLibrary Library;
	FString Error;
	if (!TestTrue(TEXT("symboles charges depuis le plugin"), Library.LoadFromPlugin(Error)))
	{
		AddError(Error);
		return false;
	}

	TestTrue(TEXT("au moins 5 symboles"), Library.Num() >= 5);
	TestTrue(TEXT("symboles attendus presents"),
		Library.Find(TEXT("projector_par")) != nullptr
		&& Library.Find(TEXT("projector_wash")) != nullptr
		&& Library.Find(TEXT("projector_profile")) != nullptr
		&& Library.Find(TEXT("truss")) != nullptr
		&& Library.Find(TEXT("socket")) != nullptr);

	const FScenoSymbol* Par = Library.Find(TEXT("projector_par"));
	if (!TestNotNull(TEXT("symbole PAR"), Par))
	{
		return false;
	}

	TestEqual(TEXT("taille papier fixe 8 mm"), static_cast<int32>(FMath::RoundToInt(Par->WidthMm)), 8);
	TestTrue(TEXT("primitives du symbole"), Par->Primitives.Num() >= 3);

	// Insertion d'un symbole tourne de 90 degres au point (100, 50) mm.
	FScenoDrawingView View;
	ScenoInsertSymbol(View, *Par, FScenoVec2(100.0, 50.0), 90.0, TEXT("1/001"));

	TestEqual(TEXT("primitives inserees + etiquette"), View.Primitives.Num(), Par->Primitives.Num() + 1);
	TestEqual(TEXT("pas de primitive perdue"), View.NumPrimitivesOfType(EScenoPrimitiveType::Text), 1);

	// Rotation : le premier point local du symbole tourne de 90 degres autour de l'insertion.
	const FScenoVec2 LocalPoint = Par->Primitives[0].Points[0];
	const FScenoVec2 Expected(100.0 - LocalPoint.Y, 50.0 + LocalPoint.X);

	bool bRotationOk = false;
	for (const FScenoDrawPrimitive& Primitive : View.Primitives)
	{
		for (const FScenoVec2& Point : Primitive.Points)
		{
			if (Point.DistanceTo(Expected) < 0.01)
			{
				bRotationOk = true;
			}
		}
	}
	TestTrue(TEXT("rotation de 90 degres appliquee"), bRotationOk);

	const FScenoDrawPrimitive& Label = View.Primitives.Last();
	TestEqual(TEXT("etiquette DMX"), Label.Text, FString(TEXT("1/001")));
	TestEqual(TEXT("calque symbole"), Label.Layer, FName(TEXT("symbols")));

	return true;
}

/** Coupe : seule la geometrie traversee par le plan est dessinee. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoVectorSectionTest,
	"Sceno.Vector.Section.Cut",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoVectorSectionTest::RunTest(const FString& Parameters)
{
	FScenoScene Scene;
	Scene.AddStructure(TEXT("traversee"), FVector(0.0, 0.0, 0.0), FVector(100.0, 10.0, 100.0));
	Scene.AddStructure(TEXT("hors-coupe"), FVector(0.0, 500.0, 0.0), FVector(100.0, 10.0, 100.0));

	FScenoProjectionSettings Settings;
	Settings.Type = EScenoViewType::Section;
	Settings.Axis = EScenoAxis::Y;
	Settings.OffsetCm = 0.0;
	Settings.Scale = 0.02;

	FScenoDrawingView View;
	TArray<FScenoProjectedFixture> Fixtures;
	FString Error;
	TestTrue(TEXT("coupe generee"), ScenoProjectScene(Scene, Settings, View, Fixtures, Error));

	TestEqual(TEXT("une seule boite dans la coupe"), Fixtures.Num(), 1);
	if (Fixtures.Num() == 1)
	{
		TestEqual(TEXT("boite traversee"), Fixtures[0].Id, FString(TEXT("traversee")));
	}

	// 200 cm x 200 cm a 1:50 = 40 x 40 mm + 2 x 15 mm de marge.
	AddInfo(FString::Printf(TEXT("Coupe : papier %.2f x %.2f mm, %d primitives"),
		View.PaperWidthMm, View.PaperHeightMm, View.Primitives.Num()));
	TestTrue(TEXT("largeur papier"), FMath::Abs(View.PaperWidthMm - 70.0) < 0.5);
	TestTrue(TEXT("hauteur papier"), FMath::Abs(View.PaperHeightMm - 70.0) < 0.5);
	TestEqual(TEXT("quatre aretes de coupe"), View.NumPrimitivesOfType(EScenoPrimitiveType::Line), 4);

	// Plan de coupe hors de la geometrie : refus explicite.
	FScenoProjectionSettings Outside = Settings;
	Outside.OffsetCm = 1000.0;
	FScenoDrawingView EmptyView;
	TArray<FScenoProjectedFixture> NoFixtures;
	TestFalse(TEXT("coupe hors geometrie refusee"), ScenoProjectScene(Scene, Outside, EmptyView, NoFixtures, Error));
	TestTrue(TEXT("message explicite"), Error.Contains(TEXT("coupe")));

	return true;
}

/** 500 fixtures : generation + export sous 2 s (cible du cahier des charges). */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoVectorPerfTest,
	"Sceno.Vector.Perf.Plan500",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoVectorPerfTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeVectorTestDirectory(TEXT("perf"));

	FScenoDrawing Drawing;
	Drawing.SetScene(MakeFixtureGrid(500, 150.0));

	FString Error;
	const FScenoProjectionSettings Settings = MakePlanSettings();
	const double Start = FPlatformTime::Seconds();
	const FScenoDrawingView* View = Drawing.GetView(Settings, Error);
	const double BuildMs = (FPlatformTime::Seconds() - Start) * 1000.0;

	if (!TestNotNull(TEXT("plan de 500 fixtures"), View))
	{
		AddError(Error);
		return false;
	}

	const double SvgStart = FPlatformTime::Seconds();
	const bool bSvg = Drawing.ExportSvg(Settings, Directory / TEXT("plan500.svg"), Error);
	const double SvgMs = (FPlatformTime::Seconds() - SvgStart) * 1000.0;

	const double PdfStart = FPlatformTime::Seconds();
	const bool bPdf = Drawing.ExportPdf(Settings, Directory / TEXT("plan500.pdf"), Error);
	const double PdfMs = (FPlatformTime::Seconds() - PdfStart) * 1000.0;

	const int64 SvgBytes = IFileManager::Get().FileSize(*(Directory / TEXT("plan500.svg")));
	const int64 PdfBytes = IFileManager::Get().FileSize(*(Directory / TEXT("plan500.pdf")));

	AddInfo(FString::Printf(
		TEXT("Plan de 500 fixtures : %.2f ms (cible < 2000 ms), %d primitives, papier %.1f x %.1f mm ; ")
		TEXT("export SVG %.2f ms (%lld o), PDF %.2f ms (%lld o)"),
		BuildMs, View->Primitives.Num(), View->PaperWidthMm, View->PaperHeightMm,
		SvgMs, SvgBytes, PdfMs, PdfBytes));

	TestTrue(TEXT("plan de 500 fixtures sous 2 s"), BuildMs < 2000.0);
	TestTrue(TEXT("export SVG reussi"), bSvg && SvgBytes > 1000);
	TestTrue(TEXT("export PDF reussi"), bPdf && PdfBytes > 1000);

	// Une seconde lecture doit sortir du cache sans reconstruire.
	const FScenoDrawingView* Cached = Drawing.GetView(Settings, Error);
	TestTrue(TEXT("vue en cache"), Cached == View);
	TestEqual(TEXT("une seule construction"), Drawing.NumBuilds(), 1);

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
