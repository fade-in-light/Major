// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Db/ScenoDatabase.h"
#include "HAL/FileManager.h"
#include "Layout/ScenoLayoutExport.h"
#include "Layout/ScenoLegend.h"
#include "Layout/ScenoLabelSheet.h"
#include "Layout/ScenoSheet.h"
#include "Layout/ScenoSheetEditor.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Repo/ScenoCableRepo.h"
#include "Repo/ScenoFixtureRepo.h"
#include "Repo/ScenoInventoryRepo.h"
#include "Repo/ScenoLayerRepo.h"
#include "Repo/ScenoProjectRepo.h"
#include "Repo/ScenoProjectRepo.h"
#include "Vector/ScenoDrawing.h"
#include "Vector/ScenoScene.h"

namespace
{
	FString MakeLayoutTestDirectory(const TCHAR* Name)
	{
		const FString Directory = FPaths::ProjectSavedDir() / TEXT("ScenoLayout/Tests") /
			FString::Printf(TEXT("%s-%s"), Name, *FGuid::NewGuid().ToString(EGuidFormats::Digits));
		IFileManager::Get().MakeDirectory(*Directory, true);
		return Directory;
	}

	/** Projet de test complet : 3 fixtures, 1 cable, 2 types, 1 ligne d'inventaire. */
	bool CreateLayoutFixtureProject(FScenoDatabase& Database, FScenoProject& OutProject, FString& OutError)
	{
		FScenoProjectRepo Projects(Database);
		OutProject.Name = TEXT("Dossier Test");
		if (!Projects.Create(OutProject))
		{
			OutError = TEXT("projet non cree");
			return false;
		}

		FScenoLayerRepo Layers(Database);
		FScenoLayer Layer;
		Layer.ProjectId = OutProject.Id;
		Layer.Name = TEXT("Parc");
		if (!Layers.Create(Layer))
		{
			OutError = TEXT("calque non cree");
			return false;
		}

		FScenoFixtureRepo Fixtures(Database);
		FScenoFixtureTypeRow Par;
		Par.Id = TEXT("type.par");
		Par.Name = TEXT("PAR 64");
		Par.Manufacturer = TEXT("Sceno");
		Par.Category = TEXT("PAR");
		Par.Footprint = 1;
		Par.WidthCm = 25.0;
		Par.HeightCm = 40.0;
		Par.DepthCm = 25.0;
		Par.WeightKg = 3.5;
		Par.PowerWatts = 1000.0;
		FScenoFixtureTypeRow Wash;
		Wash.Id = TEXT("type.wash");
		Wash.Name = TEXT("Wash LED");
		Wash.Manufacturer = TEXT("Sceno");
		Wash.Category = TEXT("Wash");
		Wash.Footprint = 16;
		Wash.WidthCm = 32.0;
		Wash.HeightCm = 41.0;
		Wash.DepthCm = 24.0;
		Wash.WeightKg = 8.5;
		Wash.PowerWatts = 250.0;
		if (!Fixtures.UpsertType(Par) || !Fixtures.UpsertType(Wash))
		{
			OutError = TEXT("types non crees");
			return false;
		}

		TArray<FScenoFixture> Rows;
		for (int32 Index = 0; Index < 3; ++Index)
		{
			FScenoFixture& Fixture = Rows.AddDefaulted_GetRef();
			Fixture.ProjectId = OutProject.Id;
			Fixture.LayerId = Layer.Id;
			Fixture.TypeId = Index == 0 ? TEXT("type.par") : TEXT("type.wash");
			Fixture.DmxMode = TEXT("Basic");
			Fixture.Universe = 1;
			Fixture.Address = 1 + Index * 20;
			Fixture.Location = FVector(100.0 * Index, 0.0, 400.0);
		}

		int32 Inserted = 0;
		if (!Fixtures.InsertBatch(Rows, Inserted) || Inserted != 3)
		{
			OutError = TEXT("fixtures non ecrites");
			return false;
		}

		FScenoCableRepo Cables(Database);
		FScenoCable Cable;
		Cable.ProjectId = OutProject.Id;
		Cable.FromFixture = Rows[0].Id;
		Cable.ToFixture = Rows[1].Id;
		Cable.Connector = TEXT("XLR5");
		Cable.LengthM = 12.5;
		Cable.Notes = TEXT("traverse");
		if (!Cables.Create(Cable))
		{
			OutError = TEXT("cable non cree");
			return false;
		}

		FScenoInventoryRepo Inventory(Database);
		FScenoInventoryItem Item;
		Item.ProjectId = OutProject.Id;
		Item.TypeId = TEXT("type.wash");
		Item.Quantity = 2;
		Item.Owner = TEXT("Prestataire");
		Item.DailyRate = 35.0;
		if (!Inventory.Create(Item))
		{
			OutError = TEXT("inventaire non cree");
			return false;
		}

		return true;
	}

	FScenoScene MakeLayoutScene(int32 Count)
	{
		FScenoScene Scene;
		for (int32 Index = 0; Index < Count; ++Index)
		{
			const double X = (Index % 10) * 250.0;
			const double Y = (Index / 10) * 250.0;
			Scene.AddFixture(FString::Printf(TEXT("fx%03d"), Index), FVector(X, Y, 600.0), 0.0,
				TEXT("projector_par"), FString::Printf(TEXT("1/%03d"), Index + 1));
		}
		Scene.AddStructure(TEXT("pont"), FVector(1000.0, 1000.0, 800.0), FVector(900.0, 40.0, 40.0));
		return Scene;
	}

	FScenoProjectionSettings LayoutView(EScenoViewType Type, EScenoAxis Axis, double OffsetCm, double Scale)
	{
		FScenoProjectionSettings Settings;
		Settings.Type = Type;
		Settings.Axis = Axis;
		Settings.OffsetCm = OffsetCm;
		Settings.Scale = Scale;
		return Settings;
	}

	/** Longueurs des segments « x y m x' y' l » d'un PDF. */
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

	/** Plus petite valeur d'un operateur PDF (poids de trait `w`, taille de texte `Tf`). */
	double MinPdfOperatorValue(const FString& Pdf, const TCHAR* Operator)
	{
		double Minimum = TNumericLimits<double>::Max();
		int32 SearchFrom = 0;
		while (true)
		{
			const int32 Found = Pdf.Find(Operator, ESearchCase::CaseSensitive, ESearchDir::FromStart, SearchFrom);
			if (Found == INDEX_NONE)
			{
				break;
			}

			int32 Start = Found;
			while (Start > 0 && (FChar::IsDigit(Pdf[Start - 1]) || Pdf[Start - 1] == TEXT('.')))
			{
				--Start;
			}
			Minimum = FMath::Min(Minimum, FCString::Atod(*Pdf.Mid(Start, Found - Start)));
			SearchFrom = Found + 1;
		}
		return Minimum;
	}

	int32 CountPdfPages(const FString& Pdf)
	{
		int32 PageObjects = 0;
		int32 SearchFrom = 0;
		while (true)
		{
			const int32 Found = Pdf.Find(TEXT("/Type /Page "), ESearchCase::CaseSensitive, ESearchDir::FromStart, SearchFrom);
			if (Found == INDEX_NONE)
			{
				break;
			}
			++PageObjects;
			SearchFrom = Found + 1;
		}
		return PageObjects;
	}

	FScenoTitleBlock MakeTitleBlock(const FScenoSheet& Sheet)
	{
		FScenoTitleBlock TitleBlock;
		TitleBlock.ProjectName = TEXT("Dossier Test");
		TitleBlock.Client = TEXT("Client");
		TitleBlock.Location = TEXT("Lyon");
		TitleBlock.Author = TEXT("ScenoSuite");
		TitleBlock.Revision = TEXT("R01");
		TitleBlock.ScaleText = TEXT("1:50");
		TitleBlock.RectMinMm = FScenoVec2(Sheet.PaperSizeMm().X - Sheet.MarginMm - 260.0, Sheet.MarginMm);
		TitleBlock.RectSizeMm = FScenoVec2(260.0, 100.0);
		return TitleBlock;
	}
}

/** Formats de papier et libelles de revision. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoLayoutPaperTest,
	"Sceno.Layout.Paper.Formats",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoLayoutPaperTest::RunTest(const FString& Parameters)
{
	const FScenoVec2 A4Portrait = ScenoLayoutPaper::SizeMm(EScenoPaperSize::A4, false);
	const FScenoVec2 A4Landscape = ScenoLayoutPaper::SizeMm(EScenoPaperSize::A4, true);
	const FScenoVec2 A0Portrait = ScenoLayoutPaper::SizeMm(EScenoPaperSize::A0, false);
	const FScenoVec2 A0Landscape = ScenoLayoutPaper::SizeMm(EScenoPaperSize::A0, true);

	TestEqual(TEXT("A4 portrait largeur"), static_cast<int32>(FMath::RoundToInt(A4Portrait.X)), 210);
	TestEqual(TEXT("A4 portrait hauteur"), static_cast<int32>(FMath::RoundToInt(A4Portrait.Y)), 297);
	TestEqual(TEXT("A4 paysage largeur"), static_cast<int32>(FMath::RoundToInt(A4Landscape.X)), 297);
	TestEqual(TEXT("A4 paysage hauteur"), static_cast<int32>(FMath::RoundToInt(A4Landscape.Y)), 210);
	TestEqual(TEXT("A0 portrait largeur"), static_cast<int32>(FMath::RoundToInt(A0Portrait.X)), 841);
	TestEqual(TEXT("A0 portrait hauteur"), static_cast<int32>(FMath::RoundToInt(A0Portrait.Y)), 1189);
	TestEqual(TEXT("A0 paysage largeur"), static_cast<int32>(FMath::RoundToInt(A0Landscape.X)), 1189);
	TestEqual(TEXT("A0 paysage hauteur"), static_cast<int32>(FMath::RoundToInt(A0Landscape.Y)), 841);
	TestEqual(TEXT("nom A3"), ScenoLayoutPaper::Name(EScenoPaperSize::A3), FString(TEXT("A3")));

	TestEqual(TEXT("revision 1"), ScenoLayoutExport::RevisionLabel(1), FString(TEXT("R01")));
	TestEqual(TEXT("revision 12"), ScenoLayoutExport::RevisionLabel(12), FString(TEXT("R12")));

	FScenoSheetDocument Document;
	FScenoSheet* Sheet = Document.AddSheet(TEXT("Plan de feu"), EScenoPaperSize::A3, true);
	TestNotNull(TEXT("feuille creee"), Sheet);
	TestEqual(TEXT("une feuille"), Document.NumSheets(), 1);
	TestNotNull(TEXT("feuille retrouvee"), Document.FindSheet(Sheet->Id));
	TestEqual(TEXT("A3 paysage"), static_cast<int32>(FMath::RoundToInt(Sheet->PaperSizeMm().X)), 420);

	return true;
}

/** Editeur : magnetisme 5 mm, bornes de deplacement/redimensionnement, densite. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoLayoutEditorTest,
	"Sceno.Layout.Editor.Grid",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoLayoutEditorTest::RunTest(const FString& Parameters)
{
	FScenoSheetDocument Document;
	FScenoSheet* Sheet = Document.AddSheet(TEXT("Editeur"), EScenoPaperSize::A3, true);
	if (!TestNotNull(TEXT("feuille"), Sheet))
	{
		return false;
	}

	FScenoViewport Viewport;
	FString Error;
	const bool bAdded = ScenoSheetEditor::AddViewport(*Sheet, FGuid::NewGuid(), TEXT("Plan"),
		FScenoVec2(22.0, 23.0), FScenoVec2(103.0, 77.0), 5.0, Viewport, Error);
	TestTrue(TEXT("viewport ajoute"), bAdded);
	TestEqual(TEXT("position aimantee X"), Viewport.RectMinMm.X, 20.0);
	TestEqual(TEXT("position aimantee Y"), Viewport.RectMinMm.Y, 25.0);
	TestEqual(TEXT("taille aimantee"), Viewport.RectSizeMm.X, 105.0);

	// Deplacement : aimante puis borne dans la zone imprimable.
	TestTrue(TEXT("deplacement"), ScenoSheetEditor::MoveViewport(*Sheet, Viewport.Id,
		FScenoVec2(2000.0, 2000.0), 5.0, Error));
	const FScenoViewport* Moved = Sheet->FindViewport(Viewport.Id);
	TestNotNull(TEXT("viewport deplace"), Moved);
	if (Moved != nullptr)
	{
		TestTrue(TEXT("borne a droite"), Moved->RectMinMm.X <= 420.0 - 10.0 - 105.0 + 0.01);
		TestTrue(TEXT("borne en haut"), Moved->RectMinMm.Y <= 297.0 - 10.0 - 75.0 + 0.01);
	}

	// Redimensionnement : jamais sous la taille minimale.
	TestTrue(TEXT("redimensionnement"), ScenoSheetEditor::ResizeViewport(*Sheet, Viewport.Id,
		FScenoVec2(-500.0, -500.0), 5.0, 10.0, Error));
	const FScenoViewport* Resized = Sheet->FindViewport(Viewport.Id);
	if (TestNotNull(TEXT("viewport redimensionne"), Resized))
	{
		TestEqual(TEXT("taille minimale X"), Resized->RectSizeMm.X, 10.0);
		TestEqual(TEXT("taille minimale Y"), Resized->RectSizeMm.Y, 10.0);
	}

	// Validation : chevauchement du cartouche = bloquant, densite = avertissement.
	Sheet->TitleBlocks.Add(MakeTitleBlock(*Sheet));
	Sheet->Viewports[0].RectMinMm = FScenoVec2(30.0, 120.0);
	Sheet->Viewports[0].RectSizeMm = FScenoVec2(300.0, 150.0);
	TArray<FString> Warnings;
	TestTrue(TEXT("feuille valide"), ScenoSheetEditor::ValidateSheet(*Sheet, Warnings));
	TestEqual(TEXT("aucun avertissement"), Warnings.Num(), 0);

	// Densite : 380 x 250 = 95 000 mm2 sur 400 x 277 = 110 800 mm2 -> 86 % > 60 %.
	Sheet->Viewports[0].RectMinMm = FScenoVec2(30.0, 30.0);
	Sheet->Viewports[0].RectSizeMm = FScenoVec2(380.0, 250.0);
	ScenoSheetEditor::ValidateSheet(*Sheet, Warnings);
	TestTrue(TEXT("avertissement de densite"), Warnings.ContainsByPredicate(
		[](const FString& Warning) { return Warning.Contains(TEXT("densite")); }));

	// Vue 2D : echelle d'adaptation.
	FScenoDrawing Drawing;
	Drawing.SetScene(MakeLayoutScene(4));
	FString DrawError;
	const FScenoDrawingView* View = Drawing.GetView(LayoutView(EScenoViewType::Plan, EScenoAxis::Z, 0.0, 0.02), DrawError);
	if (TestNotNull(TEXT("vue 2D"), View))
	{
		FScenoViewport Half;
		Half.RectSizeMm = FScenoVec2(View->PaperWidthMm * 0.5, View->PaperHeightMm * 0.5);
		TestTrue(TEXT("echelle d'adaptation"), FMath::IsNearlyEqual(ScenoSheetEditor::FitScale(*View, Half), 0.5, 0.001));
	}

	return true;
}

/** Echelle verrouillee : une cote de 10 m reste exacte dans le PDF du dossier. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoLayoutPdfScaleTest,
	"Sceno.Layout.Pdf.ScaleLocked",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoLayoutPdfScaleTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeLayoutTestDirectory(TEXT("scale"));

	// Deux structures (10 cm) dont les centres sont a 10 m l'un de l'autre.
	FScenoScene Scene;
	Scene.AddStructure(TEXT("gauche"), FVector(-500.0, 0.0, 0.0), FVector(10.0, 10.0, 10.0));
	Scene.AddStructure(TEXT("droite"), FVector(500.0, 0.0, 0.0), FVector(10.0, 10.0, 10.0));

	FScenoDrawing Drawing;
	Drawing.SetScene(Scene);
	FString Error;
	const FScenoDrawingView* View = Drawing.GetView(LayoutView(EScenoViewType::Plan, EScenoAxis::Z, 0.0, 0.02), Error);
	if (!TestNotNull(TEXT("vue 2D"), View))
	{
		return false;
	}

	// Viewport exactement a la taille papier de la vue : adaptation 1:1, cote inchangee.
	FScenoSheetDocument Document;
	FScenoSheet* Sheet = Document.AddSheet(TEXT("Plan 1:50"), EScenoPaperSize::A3, true);
	FScenoViewport Viewport;
	TestTrue(TEXT("viewport"), ScenoSheetEditor::AddViewport(*Sheet, FGuid::NewGuid(), TEXT("Plan"),
		FScenoVec2(20.0, 20.0), FScenoVec2(View->PaperWidthMm, View->PaperHeightMm), 0.0, Viewport, Error));
	Sheet->TitleBlocks.Add(MakeTitleBlock(*Sheet));

	TMap<FGuid, FScenoDrawingView> Views;
	Views.Add(Viewport.DrawingViewId, *View);

	// Deuxieme feuille : verifie l'export multi-pages (une page par feuille).
	FScenoSheet* SecondSheet = Document.AddSheet(TEXT("Coupe"), EScenoPaperSize::A3, false);
	FScenoViewport SecondViewport;
	TestTrue(TEXT("viewport 2"), ScenoSheetEditor::AddViewport(*SecondSheet, FGuid::NewGuid(), TEXT("Coupe"),
		FScenoVec2(20.0, 20.0), FScenoVec2(View->PaperWidthMm, View->PaperHeightMm), 0.0, SecondViewport, Error));
	Views.Add(SecondViewport.DrawingViewId, *View);

	const FString PdfPath = Directory / TEXT("scale.pdf");
	const double Start = FPlatformTime::Seconds();
	const bool bWritten = ScenoLayoutExport::WriteDossierPdf(Document,
		[&Views](const FGuid& Id) -> const FScenoDrawingView* { return Views.Find(Id); }, PdfPath, Error);
	const double ExportMs = (FPlatformTime::Seconds() - Start) * 1000.0;
	TestTrue(TEXT("PDF ecrit"), bWritten);
	if (!bWritten)
	{
		AddError(Error);
		return false;
	}

	FString Pdf;
	TestTrue(TEXT("PDF relu"), FFileHelper::LoadFileToString(Pdf, *PdfPath));
	TestEqual(TEXT("deux pages"), CountPdfPages(Pdf), 2);
	TestEqual(TEXT("deux feuilles"), Document.NumSheets(), 2);

	TArray<double> Lengths = ExtractPdfSegmentLengths(Pdf);
	double Longest = 0.0;
	double DimensionSegment = 0.0;
	const double ExpectedPoints = ScenoLayoutExport::MmToPoints(200.0);
	for (const double Length : Lengths)
	{
		Longest = FMath::Max(Longest, Length);
		if (FMath::Abs(Length - ExpectedPoints) <= ScenoLayoutExport::MmToPoints(0.1))
		{
			DimensionSegment = Length;
		}
	}
	AddInfo(FString::Printf(TEXT("Dossier 2 pages : %.2f ms, cote %.4f pt (attendu %.4f pt), cadre %.4f pt"),
		ExportMs, DimensionSegment, ExpectedPoints, Longest));
	TestTrue(TEXT("cote de 10 m exacte dans le dossier PDF"), DimensionSegment > 0.0);
	TestTrue(TEXT("cadre de feuille plus long que la cote"), Longest > ExpectedPoints);

	return true;
}

/** Feuille A0 avec 5 vues : export < 3 s, une page, cartouche lisible. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoLayoutA0Test,
	"Sceno.Layout.Pdf.A0FiveViews",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoLayoutA0Test::RunTest(const FString& Parameters)
{
	const FString Directory = MakeLayoutTestDirectory(TEXT("a0"));

	FScenoDrawing Drawing;
	Drawing.SetScene(MakeLayoutScene(100));

	FString Error;
	TArray<FScenoProjectionSettings> Settings;
	Settings.Add(LayoutView(EScenoViewType::Plan, EScenoAxis::Z, 0.0, 0.02));
	Settings.Add(LayoutView(EScenoViewType::Plan, EScenoAxis::Z, 0.0, 0.04));
	Settings.Add(LayoutView(EScenoViewType::Section, EScenoAxis::X, 1000.0, 0.02));
	Settings.Add(LayoutView(EScenoViewType::Elevation, EScenoAxis::X, 0.0, 0.02));
	Settings.Add(LayoutView(EScenoViewType::Elevation, EScenoAxis::Y, 0.0, 0.02));

	FScenoSheetDocument Document;
	FScenoSheet* Sheet = Document.AddSheet(TEXT("A0 - Plan de feu"), EScenoPaperSize::A0, true);
	if (!TestNotNull(TEXT("feuille A0"), Sheet))
	{
		return false;
	}

	TMap<FGuid, FScenoDrawingView> Views;
	const FScenoVec2 Positions[5] = {
		FScenoVec2(20.0, 20.0), FScenoVec2(360.0, 20.0), FScenoVec2(700.0, 20.0),
		FScenoVec2(20.0, 400.0), FScenoVec2(360.0, 400.0)
	};

	for (int32 Index = 0; Index < 5; ++Index)
	{
		const FScenoDrawingView* View = Drawing.GetView(Settings[Index], Error);
		if (!TestNotNull(FString::Printf(TEXT("vue %d"), Index), View))
		{
			return false;
		}

		FScenoViewport Viewport;
		TestTrue(FString::Printf(TEXT("viewport %d"), Index), ScenoSheetEditor::AddViewport(*Sheet,
			FGuid::NewGuid(), FString::Printf(TEXT("Vue %d"), Index + 1),
			Positions[Index], FScenoVec2(300.0, 330.0), 5.0, Viewport, Error));
		Views.Add(Viewport.DrawingViewId, *View);
	}

	FScenoTitleBlock TitleBlock = MakeTitleBlock(*Sheet);
	TitleBlock.RectMinMm = FScenoVec2(919.0, 700.0);
	TitleBlock.RectSizeMm = FScenoVec2(250.0, 110.0);
	Sheet->TitleBlocks.Add(TitleBlock);

	TArray<FString> Warnings;
	TestTrue(TEXT("feuille valide"), ScenoSheetEditor::ValidateSheet(*Sheet, Warnings));
	TestEqual(TEXT("aucun chevauchement bloquant"), Warnings.Num(), 0);

	const FString PdfPath = Directory / TEXT("dossier-a0.pdf");
	const double Start = FPlatformTime::Seconds();
	const bool bWritten = ScenoLayoutExport::WriteDossierPdf(Document,
		[&Views](const FGuid& Id) -> const FScenoDrawingView* { return Views.Find(Id); }, PdfPath, Error);
	const double ExportMs = (FPlatformTime::Seconds() - Start) * 1000.0;

	TestTrue(TEXT("dossier ecrit"), bWritten);
	if (!bWritten)
	{
		AddError(Error);
		return false;
	}

	const int64 Bytes = IFileManager::Get().FileSize(*PdfPath);
	AddInfo(FString::Printf(TEXT("A0, 5 vues : export %.2f ms (cible < 3000 ms), %lld o"), ExportMs, Bytes));
	TestTrue(TEXT("export sous 3 s"), ExportMs < 3000.0);
	TestTrue(TEXT("PDF non vide"), Bytes > 10000);

	FString Pdf;
	TestTrue(TEXT("PDF relu"), FFileHelper::LoadFileToString(Pdf, *PdfPath));
	TestEqual(TEXT("une page"), CountPdfPages(Pdf), 1);
	TestTrue(TEXT("cartouche present"), Pdf.Contains(TEXT("Dossier Test")));
	TestTrue(TEXT("metadonnees presentes"), Pdf.Contains(TEXT("/Title")));
	const double MinWeightMm = MinPdfOperatorValue(Pdf, TEXT(" w")) / ScenoLayoutExport::MmToPoints(1.0);
	const double MinTextPt_Test = MinPdfOperatorValue(Pdf, TEXT(" Tf"));
	AddInfo(FString::Printf(TEXT("Impression : trait mini %.3f mm (cible >= 0,1), texte mini %.2f pt (cible >= 6)"),
		MinWeightMm, MinTextPt_Test));
	TestTrue(TEXT("traits >= 0,1 mm"), MinWeightMm >= 0.1 - 0.001);
	TestTrue(TEXT("textes >= 6 pt"), MinTextPt_Test >= 6.0 - 0.01);
	const int32 MediaBoxStart = Pdf.Find(TEXT("/MediaBox [0 0 "));
	if (TestTrue(TEXT("MediaBox presente"), MediaBoxStart != INDEX_NONE))
	{
		TArray<FString> MediaTokens;
		Pdf.Mid(MediaBoxStart + 15, 40).ParseIntoArrayWS(MediaTokens);
		const double ExpectedWidth = ScenoLayoutExport::MmToPoints(Sheet->PaperSizeMm().X);
		const double ExpectedHeight = ScenoLayoutExport::MmToPoints(Sheet->PaperSizeMm().Y);
		TestTrue(TEXT("MediaBox A0 paysage"), MediaTokens.Num() >= 2
			&& FMath::Abs(FCString::Atod(*MediaTokens[0]) - ExpectedWidth) < 1.0
			&& FMath::Abs(FCString::Atod(*MediaTokens[1]) - ExpectedHeight) < 1.0);
	}

	return true;
}

/** CSV : BOM UTF-8, entetes conformes, 100 % des fixtures. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoLayoutCsvTest,
	"Sceno.Layout.Csv.Exports",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoLayoutCsvTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeLayoutTestDirectory(TEXT("csv"));

	FScenoDatabase Database;
	FString Error;
	if (!TestTrue(TEXT("base ouverte"), Database.Open(Directory / TEXT("layout.db"), Error)))
	{
		AddError(Error);
		return false;
	}

	// Liste unique des papiers : le combo du panneau affiche ces noms, l'export lit ces enums.
	const TArray<FScenoPaperChoice>& Papers = ScenoLabelSheet::PaperChoices();
	TestEqual(TEXT("cinq formats papier"), Papers.Num(), 5);
	TestEqual(TEXT("premier format A4"), Papers.Num() > 0 ? FString(Papers[0].Name) : FString(), FString(TEXT("A4")));
	TestTrue(TEXT("A4 pointe sur A4"), Papers.Num() > 0 && Papers[0].Size == EScenoPaperSize::A4);
	TestTrue(TEXT("A0 en dernier"), Papers.Num() == 5 && Papers[4].Size == EScenoPaperSize::A0);
	for (int32 Index = 0; Index < Papers.Num(); ++Index)
	{
		for (int32 Other = Index + 1; Other < Papers.Num(); ++Other)
		{
			TestTrue(TEXT("formats distincts"), Papers[Index].Size != Papers[Other].Size);
			TestTrue(TEXT("noms distincts"), FString(Papers[Index].Name) != FString(Papers[Other].Name));
		}
		if (Index > 0)
		{
			TestTrue(TEXT("du plus petit au plus grand"),
				ScenoLayoutPaper::SizeMm(Papers[Index].Size, false).X
					> ScenoLayoutPaper::SizeMm(Papers[Index - 1].Size, false).X);
		}
	}

	FScenoProject Project;
	if (!TestTrue(TEXT("projet cree"), CreateLayoutFixtureProject(Database, Project, Error)))
	{
		AddError(Error);
		Database.Close();
		return false;
	}

	const FString PatchPath = Directory / TEXT("patch.csv");
	const FString InventoryPath = Directory / TEXT("inventaire.csv");
	const FString CablingPath = Directory / TEXT("cablage.csv");

	const double CsvStart = FPlatformTime::Seconds();
	TestTrue(TEXT("patch ecrit"), ScenoLayoutExport::WriteCsvPatch(Database, Project.Id, PatchPath, TEXT(';'), Error));
	TestTrue(TEXT("inventaire ecrit"), ScenoLayoutExport::WriteCsvInventory(Database, Project.Id, InventoryPath, TEXT(';'), Error));
	TestTrue(TEXT("cablage ecrit"), ScenoLayoutExport::WriteCsvCabling(Database, Project.Id, CablingPath, TEXT(';'), Error));
	const double CsvMs = (FPlatformTime::Seconds() - CsvStart) * 1000.0;
	AddInfo(FString::Printf(TEXT("CSV 3 fichiers : %.2f ms, patch %lld o, inventaire %lld o, cablage %lld o"),
		CsvMs, IFileManager::Get().FileSize(*PatchPath), IFileManager::Get().FileSize(*InventoryPath),
		IFileManager::Get().FileSize(*CablingPath)));

	// BOM UTF-8.
	TArray<uint8> PatchBytes;
	TestTrue(TEXT("patch relu"), FFileHelper::LoadFileToArray(PatchBytes, *PatchPath));
	TestTrue(TEXT("BOM UTF-8"), PatchBytes.Num() > 3 && PatchBytes[0] == 0xEF && PatchBytes[1] == 0xBB && PatchBytes[2] == 0xBF);

	FString Patch;
	TestTrue(TEXT("patch texte"), FFileHelper::LoadFileToString(Patch, *PatchPath));
	TArray<FString> PatchLines;
	Patch.ParseIntoArray(PatchLines, TEXT("\r\n"), true);
	TestEqual(TEXT("entete patch"), PatchLines.Num() > 0 ? PatchLines[0] : FString(),
		FString(TEXT("Fixture;Type;Univers;Adresse;Footprint;Calque")));
	TestEqual(TEXT("3 fixtures + entete"), PatchLines.Num(), 4);
	TestTrue(TEXT("type present"), Patch.Contains(TEXT("PAR 64")));
	TestTrue(TEXT("calque present"), Patch.Contains(TEXT("Parc")));
	TestTrue(TEXT("footprint present"), Patch.Contains(TEXT("16")));

	// 100 % des fixtures : une ligne par identifiant de la base.
	FScenoFixtureRepo Fixtures(Database);
	TArray<FScenoFixture> Rows;
	Fixtures.ListByProject(Project.Id, Rows);
	int32 Found = 0;
	for (const FScenoFixture& Fixture : Rows)
	{
		Found += Patch.Contains(Fixture.Id) ? 1 : 0;
	}
	TestEqual(TEXT("100 % des fixtures dans le CSV"), Found, Rows.Num());

	FString Inventory;
	FString Cabling;
	TestTrue(TEXT("inventaire relu"), FFileHelper::LoadFileToString(Inventory, *InventoryPath));
	TestTrue(TEXT("cablage relu"), FFileHelper::LoadFileToString(Cabling, *CablingPath));
	TestTrue(TEXT("entete inventaire"), Inventory.Contains(TEXT("Type;Quantite;Prestataire;TauxJournalier")));
	TestTrue(TEXT("ligne inventaire"), Inventory.Contains(TEXT("type.wash;2;Prestataire;35.00")));
	TestTrue(TEXT("entete cablage"), Cabling.Contains(TEXT("De;Vers;Connecteur;Longueur;Notes")));
	TestTrue(TEXT("ligne cablage"), Cabling.Contains(TEXT("XLR5;12.50;traverse")));

	// Separateur configurable (virgule).
	const FString CommaPath = Directory / TEXT("patch-virgule.csv");
	TestTrue(TEXT("patch virgule"), ScenoLayoutExport::WriteCsvPatch(Database, Project.Id, CommaPath, TEXT(','), Error));
	FString CommaPatch;
	FFileHelper::LoadFileToString(CommaPatch, *CommaPath);
	TestTrue(TEXT("entete virgule"), CommaPatch.Contains(TEXT("Fixture,Type,Univers,Adresse,Footprint,Calque")));

	// Liste de materiel agregee : quantites, puissance totale, poids et inventaire.
	const FString EquipmentPath = Directory / TEXT("materiel.csv");
	TestTrue(TEXT("materiel ecrit"), ScenoLayoutExport::WriteCsvEquipment(Database, Project.Id,
		EquipmentPath, TEXT(';'), Error));
	FString Equipment;
	TestTrue(TEXT("materiel relu"), FFileHelper::LoadFileToString(Equipment, *EquipmentPath));
	TestTrue(TEXT("entete materiel"), Equipment.Contains(TEXT(
		"Type;Fabricant;Categorie;Quantite;PuissanceUnitaireW;PuissanceTotaleW;PoidsKg;LargeurCm;HauteurCm;ProfondeurCm;Prestataire;TauxJournalier")));
	TestTrue(TEXT("wash agrege"), Equipment.Contains(TEXT("Wash LED;Sceno;Wash;2;250.0;500.0;8.50;32.0;41.0;24.0;Prestataire;35.00")));
	TestTrue(TEXT("par agrege"), Equipment.Contains(TEXT("PAR 64;Sceno;PAR;1;1000.0;1000.0;3.50")));

	Database.Close();
	return true;
}

/** Revisions : R01, R02, R03 avec historique et hash distincts. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoLayoutRevisionTest,
	"Sceno.Layout.Revision.History",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoLayoutRevisionTest::RunTest(const FString& Parameters)
{
	FScenoSheetDocument Document;
	Document.AddSheet(TEXT("Feuille 1"), EScenoPaperSize::A3, true);
	Document.AddSheet(TEXT("Feuille 2"), EScenoPaperSize::A3, false);

	TestEqual(TEXT("deux feuilles"), Document.NumSheets(), 2);
	TestEqual(TEXT("prochain numero"), Document.NextRevisionNumber(), 1);

	const FScenoLayoutRevision First = Document.MakeRevision(1, TEXT("Alice"), TEXT("hashA"), TEXT("premier envoi"));
	const FScenoLayoutRevision Second = Document.MakeRevision(2, TEXT("Bob"), TEXT("hashB"), TEXT("ajout coupe"));

	TestEqual(TEXT("premiere revision"), First.Label, FString(TEXT("R01")));
	TestEqual(TEXT("seconde revision"), Second.Label, FString(TEXT("R02")));
	TestEqual(TEXT("historique"), Document.History().Num(), 2);
	TestEqual(TEXT("pages de la seconde"), Second.PageCount, 2);
	TestEqual(TEXT("auteur"), Second.Author, FString(TEXT("Bob")));
	TestTrue(TEXT("hash distinct"), First.Hash != Second.Hash);

	// Comparaison de deux revisions : les listings diffèrent quand les pages changent.
	const bool bSamePages = First.PageCount == Second.PageCount;
	TestFalse(TEXT("revisions comparables"), bSamePages);
	TestEqual(TEXT("prochain numero apres deux exports"), Document.NextRevisionNumber(), 3);

	return true;
}

/** Cartouche lie a la base : le nom du projet suit la base a chaque export. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoLayoutTitleBlockTest,
	"Sceno.Layout.TitleBlock.Database",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoLayoutTitleBlockTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeLayoutTestDirectory(TEXT("cartouche"));

	FScenoDatabase Database;
	FString Error;
	if (!TestTrue(TEXT("base ouverte"), Database.Open(Directory / TEXT("layout.db"), Error)))
	{
		AddError(Error);
		return false;
	}

	FScenoProject Project;
	if (!TestTrue(TEXT("projet cree"), CreateLayoutFixtureProject(Database, Project, Error)))
	{
		AddError(Error);
		Database.Close();
		return false;
	}

	FScenoSheetDocument Document;
	FScenoSheet* Sheet = Document.AddSheet(TEXT("Cartouche"), EScenoPaperSize::A3, true);
	FScenoTitleBlock TitleBlock;
	TitleBlock.RectMinMm = FScenoVec2(150.0, 190.0);
	TitleBlock.RectSizeMm = FScenoVec2(250.0, 90.0);
	Sheet->TitleBlocks.Add(TitleBlock);

	TestTrue(TEXT("cartouche rempli"), ScenoLayoutExport::FillTitleBlock(Database, Project.Id,
		TEXT("R01"), Sheet->TitleBlocks[0], Error));
	TestEqual(TEXT("nom du projet depuis la base"), Sheet->TitleBlocks[0].ProjectName,
		FString(TEXT("Dossier Test")));
	TestEqual(TEXT("revision"), Sheet->TitleBlocks[0].Revision, FString(TEXT("R01")));

	// Renommage en base : le cartouche suit.
	FScenoProjectRepo Projects(Database);
	FScenoProject Renamed;
	TestTrue(TEXT("projet relu"), Projects.GetById(Project.Id, Renamed));
	Renamed.Name = TEXT("Dossier Renomme");
	TestTrue(TEXT("projet renomme"), Projects.Update(Renamed));
	ScenoLayoutExport::FillTitleBlock(Database, Project.Id, TEXT("R02"), Sheet->TitleBlocks[0], Error);
	TestEqual(TEXT("nom mis a jour"), Sheet->TitleBlocks[0].ProjectName, FString(TEXT("Dossier Renomme")));
	TestEqual(TEXT("revision mise a jour"), Sheet->TitleBlocks[0].Revision, FString(TEXT("R02")));

	// L'export porte bien le cartouche lie a la base.
	const FString PdfPath = Directory / TEXT("cartouche.pdf");
	TestTrue(TEXT("dossier ecrit"), ScenoLayoutExport::WriteDossierPdf(Document,
		[](const FGuid&) -> const FScenoDrawingView* { return nullptr; }, PdfPath, Error));

	FString Pdf;
	FFileHelper::LoadFileToString(Pdf, *PdfPath);
	TestTrue(TEXT("nom du projet dans le PDF"), Pdf.Contains(TEXT("Dossier Renomme")));
	TestTrue(TEXT("revision dans le PDF"), Pdf.Contains(TEXT("R02")));

	Database.Close();
	return true;
}

/** Legende automatique : symboles utilises + fixtures (univers, adresse, type) et filtre calque. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoLayoutLegendTest,
	"Sceno.Layout.Legend.Automatic",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoLayoutLegendTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeLayoutTestDirectory(TEXT("legende"));

	FScenoDatabase Database;
	FString Error;
	if (!TestTrue(TEXT("base ouverte"), Database.Open(Directory / TEXT("layout.db"), Error)))
	{
		AddError(Error);
		return false;
	}

	FScenoProject Project;
	if (!TestTrue(TEXT("projet cree"), CreateLayoutFixtureProject(Database, Project, Error)))
	{
		AddError(Error);
		Database.Close();
		return false;
	}

	// Deuxieme calque + une fixture dessus (univers 2, adresse 100).
	FScenoLayerRepo Layers(Database);
	FScenoLayer SecondLayer;
	SecondLayer.ProjectId = Project.Id;
	SecondLayer.Name = TEXT("Scene");
	if (!TestTrue(TEXT("second calque cree"), Layers.Create(SecondLayer)))
	{
		Database.Close();
		return false;
	}

	FScenoFixtureRepo Fixtures(Database);
	FScenoFixture Extra;
	Extra.ProjectId = Project.Id;
	Extra.LayerId = SecondLayer.Id;
	Extra.TypeId = TEXT("type.wash");
	Extra.DmxMode = TEXT("Basic");
	Extra.Universe = 2;
	Extra.Address = 100;
	Extra.Location = FVector(500.0, 0.0, 400.0);
	if (!TestTrue(TEXT("fixture ajoutee"), Fixtures.Insert(Extra)))
	{
		Database.Close();
		return false;
	}

	// Scene dont les identifiants sont ceux de la base (symbole par type).
	TArray<FScenoFixture> Rows;
	Fixtures.ListByProject(Project.Id, Rows);
	FScenoScene Scene;
	for (const FScenoFixture& Fixture : Rows)
	{
		const FString SymbolId = Fixture.TypeId == TEXT("type.par")
			? TEXT("projector_par") : TEXT("projector_wash");
		Scene.AddFixture(Fixture.Id, Fixture.Location, Fixture.Rotation.Yaw, SymbolId,
			FString::Printf(TEXT("%d/%03d"), Fixture.Universe, Fixture.Address));
	}
	Scene.AddStructure(TEXT("pont"), FVector(0.0, 500.0, 800.0), FVector(900.0, 40.0, 40.0));

	// 1. Aucun filtre : 4 fixtures, 2 symboles (la structure n'en est pas un).
	FScenoLegend All;
	const double BuildStart = FPlatformTime::Seconds();
	TestTrue(TEXT("legende construite"), ScenoLegendBuilder::Build(Database, Project.Id, Scene,
		TArray<FString>(), All, Error));
	const double BuildMs = (FPlatformTime::Seconds() - BuildStart) * 1000.0;

	TestEqual(TEXT("4 fixtures"), All.Fixtures.Num(), 4);
	TestEqual(TEXT("2 symboles"), All.Symbols.Num(), 2);
	TestEqual(TEXT("symbole le plus utilise"), All.Symbols[0].SymbolId, FString(TEXT("projector_wash")));
	TestEqual(TEXT("occurrences wash"), All.Symbols[0].Count, 3);
	TestEqual(TEXT("signification wash"), All.Symbols[0].Meaning, FString(TEXT("Projecteur Wash")));
	TestEqual(TEXT("occurrences par"), All.Symbols[1].Count, 1);
	TestEqual(TEXT("signification par"), All.Symbols[1].Meaning, FString(TEXT("Projecteur PAR")));
	TestEqual(TEXT("univers de la fixture ajoutee"), All.Fixtures[3].Universe, 2);
	TestEqual(TEXT("adresse de la fixture ajoutee"), All.Fixtures[3].Address, 100);
	TestEqual(TEXT("type de la fixture ajoutee"), All.Fixtures[3].TypeName, FString(TEXT("Wash LED")));
	TestEqual(TEXT("calque de la fixture ajoutee"), All.Fixtures[3].LayerName, FString(TEXT("Scene")));
	TestEqual(TEXT("footprint du wash"), All.Fixtures[3].Footprint, 16);

	// 2. Filtre par calque : seules les fixtures du calque, symboles recomptes.
	FScenoLegend Filtered;
	TestTrue(TEXT("legende filtree"), ScenoLegendBuilder::Build(Database, Project.Id, Scene,
		{ SecondLayer.Id }, Filtered, Error));
	TestEqual(TEXT("1 fixture sur le calque"), Filtered.Fixtures.Num(), 1);
	TestEqual(TEXT("1 symbole apres filtre"), Filtered.Symbols.Num(), 1);
	TestEqual(TEXT("occurrences apres filtre"), Filtered.Symbols[0].Count, 1);

	// 3. Calque inconnu : refus explicite, pas de legende vide silencieuse.
	FScenoLegend Unknown;
	TestFalse(TEXT("calque inconnu refuse"), ScenoLegendBuilder::Build(Database, Project.Id, Scene,
		{ TEXT("calque.inexistant") }, Unknown, Error));
	TestEqual(TEXT("aucune fixture pour un calque inconnu"), Unknown.Fixtures.Num(), 0);

	// 4. La legende part dans le PDF avec significations, univers et adresses.
	FScenoSheetDocument Document;
	FScenoSheet* Sheet = Document.AddSheet(TEXT("Legende"), EScenoPaperSize::A3, true);
	Sheet->Legend = All;
	Sheet->Legend.RectMinMm = FScenoVec2(10.0, 10.0);
	Sheet->Legend.RectSizeMm = FScenoVec2(380.0, 120.0);
	Sheet->Legend.bEnabled = true;

	const FString PdfPath = Directory / TEXT("legende.pdf");
	const double PdfStart = FPlatformTime::Seconds();
	TestTrue(TEXT("dossier ecrit"), ScenoLayoutExport::WriteDossierPdf(Document,
		[](const FGuid&) -> const FScenoDrawingView* { return nullptr; }, PdfPath, Error));
	const double PdfMs = (FPlatformTime::Seconds() - PdfStart) * 1000.0;

	FString Pdf;
	FFileHelper::LoadFileToString(Pdf, *PdfPath);
	TestTrue(TEXT("titre LEGENDE"), Pdf.Contains(TEXT("LEGENDE")));
	TestTrue(TEXT("signification dans le PDF"), Pdf.Contains(TEXT("Projecteur Wash")));
	TestTrue(TEXT("compteur dans le PDF"), Pdf.Contains(TEXT("x3")));
	TestTrue(TEXT("univers/adresse dans le PDF"), Pdf.Contains(TEXT("U2/100")));
	TestTrue(TEXT("type dans le PDF"), Pdf.Contains(TEXT("Wash LED")));
	TestTrue(TEXT("calque dans le PDF"), Pdf.Contains(TEXT("Scene")));
	TestTrue(TEXT("fixture id dans le PDF"), Pdf.Contains(*Rows[0].Id));

	const int64 PdfBytes = IFileManager::Get().FileSize(*PdfPath);
	AddInfo(FString::Printf(TEXT("Legende : construction %.3f ms, PDF 1 page A3 %.3f ms, %lld o, %d symboles, %d fixtures"),
		BuildMs, PdfMs, PdfBytes, All.Symbols.Num(), All.Fixtures.Num()));

	Database.Close();
	return true;
}

/** Revisions : instantane du listing, hash, et diff des listings entre deux revisions. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoLayoutRevisionDiffTest,
	"Sceno.Layout.Revision.Diff",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoLayoutRevisionDiffTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeLayoutTestDirectory(TEXT("revisions"));

	FScenoDatabase Database;
	FString Error;
	if (!TestTrue(TEXT("base ouverte"), Database.Open(Directory / TEXT("layout.db"), Error)))
	{
		AddError(Error);
		return false;
	}

	FScenoProject Project;
	if (!TestTrue(TEXT("projet cree"), CreateLayoutFixtureProject(Database, Project, Error)))
	{
		AddError(Error);
		Database.Close();
		return false;
	}

	FScenoSheetDocument Document;
	Document.AddSheet(TEXT("Plan"), EScenoPaperSize::A3, true);

	// R01 : 3 fixtures, 1 cable, 1 ligne d'inventaire.
	FScenoLayoutRevision R01;
	const double RecordStart = FPlatformTime::Seconds();
	TestTrue(TEXT("R01 enregistree"), RecordRevision(Document, Database, Project.Id,
		TEXT("Alice"), TEXT("export initial"), R01, Error));
	const double RecordMs = (FPlatformTime::Seconds() - RecordStart) * 1000.0;

	TestEqual(TEXT("libelle R01"), R01.Label, FString(TEXT("R01")));
	TestEqual(TEXT("1 page"), R01.PageCount, 1);
	TestTrue(TEXT("hash calcule"), R01.Hash.Len() == 32);
	// 4 lignes de patch + 2 d'inventaire + 2 de cablage.
	TestEqual(TEXT("listing complet"), R01.Listing.Num(), 8);
	TestTrue(TEXT("ligne de patch"), R01.Listing[0].StartsWith(TEXT("patch | Fixture;")));
	TestTrue(TEXT("ligne d'inventaire"), R01.Listing[4].StartsWith(TEXT("inventaire | Type;")));
	TestTrue(TEXT("ligne de cablage"), R01.Listing[6].StartsWith(TEXT("cablage | De;")));

	// Modification du patch : une fixture ajoutee.
	FScenoFixtureRepo Fixtures(Database);
	FScenoFixture Added;
	Added.ProjectId = Project.Id;
	Added.TypeId = TEXT("type.par");
	Added.DmxMode = TEXT("Basic");
	Added.Universe = 2;
	Added.Address = 50;
	Added.Location = FVector(700.0, 0.0, 400.0);
	TestTrue(TEXT("fixture ajoutee"), Fixtures.Insert(Added));

	FScenoLayoutRevision R02;
	TestTrue(TEXT("R02 enregistree"), RecordRevision(Document, Database, Project.Id,
		TEXT("Alice"), TEXT("ajout fixture"), R02, Error));

	FScenoRevisionDiff Diff = DiffRevisions(R01, R02);
	TestFalse(TEXT("listings differents"), Diff.bIdentical);
	TestEqual(TEXT("1 ligne ajoutee"), Diff.Added.Num(), 1);
	TestEqual(TEXT("aucune ligne retiree"), Diff.Removed.Num(), 0);
	TestEqual(TEXT("total des changements"), Diff.NumChanges(), 1);
	TestTrue(TEXT("ligne ajoutee = la fixture"), Diff.Added[0].Contains(Added.Id));
	TestTrue(TEXT("hashs differents"), R01.Hash != R02.Hash);
	TestEqual(TEXT("pages avant"), Diff.PagesBefore, 1);

	// Deuxieme feuille : le listing ne bouge pas, le nombre de pages si.
	Document.AddSheet(TEXT("Coupe"), EScenoPaperSize::A3, false);
	FScenoLayoutRevision R03;
	TestTrue(TEXT("R03 enregistree"), RecordRevision(Document, Database, Project.Id,
		TEXT("Alice"), TEXT("ajout feuille"), R03, Error));
	TestEqual(TEXT("2 pages"), R03.PageCount, 2);
	TestTrue(TEXT("listing identique"), DiffRevisions(R02, R03).bIdentical);
	TestEqual(TEXT("pages apres"), DiffRevisions(R02, R03).PagesAfter, 2);
	TestEqual(TEXT("hash stable"), R03.Hash, R02.Hash);

	// Une revision comparee a elle-meme est identique.
	TestTrue(TEXT("R01 vs R01 identiques"), DiffRevisions(R01, R01).bIdentical);
	TestEqual(TEXT("historique"), Document.History().Num(), 3);

	AddInfo(FString::Printf(TEXT("Revisions : R01 enregistree en %.3f ms, %d lignes, hash %s ; diff R01->R02 %d ajout / %d retrait"),
		RecordMs, R01.Listing.Num(), *R01.Hash.Left(8), Diff.Added.Num(), Diff.Removed.Num()));

	Database.Close();
	return true;
}

/**
 * Planche d'etiquettes (P1) : une etiquette par cable et par extremite, repere imprime en clair,
 * depart et arrivee resolus, grille qui tient sur la feuille, et cables sans repere signales.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoLayoutLabelSheetTest,
	"Sceno.Layout.Labels.Sheet",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoLayoutLabelSheetTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeLayoutTestDirectory(TEXT("etiquettes"));

	FScenoDatabase Database;
	FString Error;
	if (!TestTrue(TEXT("base ouverte"), Database.Open(Directory / TEXT("layout.db"), Error)))
	{
		AddError(Error);
		return false;
	}

	FScenoProject Project;
	if (!TestTrue(TEXT("projet cree"), CreateLayoutFixtureProject(Database, Project, Error)))
	{
		AddError(Error);
		Database.Close();
		return false;
	}

	// Le cable du montage de test recoit son repere ; un second cable et un cable sans repere suivent.
	FScenoCableRepo Cables(Database);
	TArray<FScenoCable> Rows;
	Cables.ListByProject(Project.Id, Rows);
	if (!TestEqual(TEXT("un cable au depart"), Rows.Num(), 1))
	{
		Database.Close();
		return false;
	}
	Rows[0].Label = TEXT("COU-001");
	TestTrue(TEXT("repere ecrit"), Cables.Update(Rows[0]));

	FScenoFixtureRepo Fixtures(Database);
	TArray<FScenoFixture> FixtureRows;
	Fixtures.ListByProject(Project.Id, FixtureRows);
	if (!TestEqual(TEXT("3 fixtures"), FixtureRows.Num(), 3))
	{
		Database.Close();
		return false;
	}

	FScenoCable Second;
	Second.ProjectId = Project.Id;
	Second.FromFixture = FixtureRows[1].Id;
	Second.ToFixture = FixtureRows[2].Id;
	Second.Connector = TEXT("Schuko");
	Second.LengthM = 4.5;
	Second.Label = TEXT("JAR-001");
	TestTrue(TEXT("second cable ecrit"), Cables.Create(Second));

	FScenoCable Third;
	Third.ProjectId = Project.Id;
	Third.FromFixture = FixtureRows[0].Id;
	Third.ToFixture = FixtureRows[2].Id;
	Third.Connector = TEXT("XLR5");
	Third.LengthM = 7.0;
	TestTrue(TEXT("cable sans repere ecrit"), Cables.Create(Third));

	FScenoLabelSheetOptions Options;
	FScenoLabelSheetSummary Summary;
	TArray<FScenoCableLabel> Labels;
	TestTrue(TEXT("collecte"), ScenoLabelSheet::Collect(Database, Project.Id, Options, Labels, Summary, Error));
	TestEqual(TEXT("3 cables lus"), Summary.CableCount, 3);
	TestEqual(TEXT("2 etiquettes"), Labels.Num(), 2);
	TestEqual(TEXT("1 cable sans repere"), Summary.UnlabeledCount, 1);
	TestEqual(TEXT("un avertissement"), Summary.Warnings.Num(), 1);
	TestEqual(TEXT("tri par repere"), Labels[0].Label, FString(TEXT("COU-001")));
	TestEqual(TEXT("second repere"), Labels[1].Label, FString(TEXT("JAR-001")));
	TestTrue(TEXT("depart resolu"), Labels[0].From.StartsWith(TEXT("PAR 64 ")));
	TestTrue(TEXT("arrivee resolue"), Labels[0].To.StartsWith(TEXT("Wash LED ")));
	TestEqual(TEXT("connecteur du second"), Labels[1].Connector, FString(TEXT("Schuko")));

	// Lignes imprimees dans une cellule : repere, depart, arrivee, connecteur et longueur.
	TArray<FString> Lines;
	ScenoLabelSheet::BuildCellLines(Labels[0], Lines);
	TestEqual(TEXT("4 lignes par etiquette"), Lines.Num(), 4);
	TestEqual(TEXT("repere en premier"), Lines[0], FString(TEXT("COU-001")));
	TestTrue(TEXT("depart en clair"), Lines[1].StartsWith(TEXT("DE ")));
	TestTrue(TEXT("arrivee en clair"), Lines[2].StartsWith(TEXT("VERS ")));
	TestEqual(TEXT("detail du cable"), Lines[3], FString(TEXT("XLR5 - 12.5 m")));
	TestEqual(TEXT("nom d'extremite"), ScenoLabelSheet::EndpointName(TEXT("3f2a1b0c9f1e4a2b8c3d0123456789ab"), TEXT("PAR 64")),
		FString(TEXT("PAR 64 3f2a1b0c")));

	// Metriques Helvetica : un nom trop long ne doit jamais sortir de la cellule.
	TestTrue(TEXT("largeur mesuree"), FMath::IsNearlyEqual(
		ScenoLabelSheet::TextWidthMm(TEXT("COU-001"), 10.0), 42.23, 0.05));
	// Metriques partagees : la collecte et le PDF mesurent avec la meme largeur utile.
	TestTrue(TEXT("largeur utile de la cellule"), FMath::IsNearlyEqual(
		ScenoLabelSheet::UsableWidthMm(87.0), 81.0, 0.01));
	TestTrue(TEXT("marge interieure"), FMath::IsNearlyEqual(
		ScenoLabelSheet::CellMetrics().PaddingMm, 3.0, 0.01));

	const FString LongName = TEXT("DE Moving Head Spot Robe BMFL Blade 1400W Wash Zoom Extended");
	TArray<FString> Wrapped;
	ScenoLabelSheet::WrapText(LongName, 81.0, 2.6, 2, Wrapped);
	TestEqual(TEXT("nom long replie sur deux lignes"), Wrapped.Num(), 2);
	for (const FString& WrappedLine : Wrapped)
	{
		TestTrue(TEXT("ligne repliee dans la cellule"),
			ScenoLabelSheet::TextWidthMm(WrappedLine, 2.6) <= 81.0);
	}
	TestFalse(TEXT("nom replie non tronque"), Wrapped.Last().EndsWith(TEXT("...")));

	// Nom enorme : deux lignes au plus, la derniere tronquee et signalee.
	FString VeryLong;
	for (int32 Word = 0; Word < 60; ++Word)
	{
		VeryLong += TEXT("Ww ");
	}
	VeryLong.TrimEndInline();

	TArray<FString> TooLong;
	ScenoLabelSheet::WrapText(VeryLong, 81.0, 2.6, 2, TooLong);
	TestEqual(TEXT("nom enorme sur deux lignes"), TooLong.Num(), 2);
	TestTrue(TEXT("troncature signalee"), TooLong.Last().EndsWith(TEXT("...")));
	TestTrue(TEXT("ligne tronquee dans la cellule"),
		ScenoLabelSheet::TextWidthMm(TooLong.Last(), 2.6) <= 81.0);
	TestTrue(TEXT("repere retreci jusqu'au plancher"),
		ScenoLabelSheet::FitFontSizeMm(VeryLong, 81.0, 10.0, 5.0) <= 5.0);

	// Grille A4 portrait par defaut : deux colonnes, sept lignes, deux exemplaires par cable.
	int32 Columns = 0;
	int32 RowsPerPage = 0;
	ScenoLabelSheet::ComputeGrid(Options, Columns, RowsPerPage);
	TestEqual(TEXT("2 colonnes"), Columns, 2);
	TestEqual(TEXT("7 lignes"), RowsPerPage, 7);
	TestEqual(TEXT("4 etiquettes"), Summary.LabelCount, 4);
	TestEqual(TEXT("1 page"), Summary.PageCount, 1);
	TestEqual(TEXT("pages pour 30 etiquettes"), ScenoLabelSheet::ComputePageCount(30, Options), 3);
	TestEqual(TEXT("aucune page sans etiquette"), ScenoLabelSheet::ComputePageCount(0, Options), 0);

	// Planche ecrite : chaque repere figure une fois par exemplaire, avec ses extremites.
	const FString PdfPath = Directory / TEXT("etiquettes.pdf");
	TestTrue(TEXT("planche ecrite"), ScenoLayoutExport::WriteLabelSheetPdf(Database, Project.Id,
		PdfPath, Options, Summary, Error));
	FString Pdf;
	TestTrue(TEXT("planche relue"), FFileHelper::LoadFileToString(Pdf, *PdfPath));
	TestTrue(TEXT("titre present"), Pdf.Contains(TEXT("Planche d'etiquettes")));
	TestTrue(TEXT("nom du projet"), Pdf.Contains(TEXT("Dossier Test")));
	TestTrue(TEXT("repere imprime"), Pdf.Contains(TEXT("COU-001")));
	TestTrue(TEXT("second repere imprime"), Pdf.Contains(TEXT("JAR-001")));
	TestTrue(TEXT("depart imprime"), Pdf.Contains(TEXT("DE PAR 64")));
	TestTrue(TEXT("arrivee imprimee"), Pdf.Contains(TEXT("VERS Wash LED")));
	TestTrue(TEXT("detail imprime"), Pdf.Contains(TEXT("Schuko - 4.5 m")));
	TestTrue(TEXT("une page"), Pdf.Contains(TEXT("/Count 1")));

	int32 Occurrences = 0;
	for (int32 Index = Pdf.Find(TEXT("COU-001")); Index != INDEX_NONE;
		Index = Pdf.Find(TEXT("COU-001"), ESearchCase::CaseSensitive, ESearchDir::FromStart, Index + 1))
	{
		++Occurrences;
	}
	TestEqual(TEXT("deux exemplaires par cable"), Occurrences, 2);

	// Le format se regle : une copie par cable suffit quand les deux extremites sont proches.
	FScenoLabelSheetOptions Single = Options;
	Single.CopiesPerCable = 1;
	FScenoLabelSheetSummary SingleSummary;
	TArray<FScenoCableLabel> SingleLabels;
	TestTrue(TEXT("collecte une copie"), ScenoLabelSheet::Collect(Database, Project.Id, Single,
		SingleLabels, SingleSummary, Error));
	TestEqual(TEXT("2 etiquettes une copie"), SingleSummary.LabelCount, 2);

	// Projet sans cable etiquete : refus explicite, jamais un PDF muet.
	FScenoProjectRepo Projects(Database);
	FScenoProject Empty;
	Empty.Name = TEXT("Projet vide");
	TestTrue(TEXT("projet vide cree"), Projects.Create(Empty));
	FScenoLabelSheetSummary EmptySummary;
	TArray<FScenoCableLabel> EmptyLabels;
	TestFalse(TEXT("rien a imprimer"), ScenoLabelSheet::Collect(Database, Empty.Id, Options,
		EmptyLabels, EmptySummary, Error));
	TestTrue(TEXT("erreur explicite"), Error.Contains(TEXT("cable")));
	const FString EmptyPath = Directory / TEXT("vide.pdf");
	TestFalse(TEXT("pas de PDF vide"), ScenoLayoutExport::WriteLabelSheetPdf(Database, Empty.Id,
		EmptyPath, Options, EmptySummary, Error));
	TestFalse(TEXT("aucun fichier ecrit"), IFileManager::Get().FileExists(*EmptyPath));
	TestEqual(TEXT("0 page"), EmptySummary.PageCount, 0);

	AddInfo(FString::Printf(TEXT("Planche d'etiquettes : %d cables, %d etiquettes, %d page(s) %dx%d, %lld o"),
		Summary.CableCount, Summary.LabelCount, Summary.PageCount, Summary.Columns, Summary.Rows,
		IFileManager::Get().FileSize(*PdfPath)));

	Database.Close();
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
