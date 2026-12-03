// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Db/ScenoDatabase.h"
#include "Export/ScenoWorkspaceExport.h"
#include "HAL/FileManager.h"
#include "Layout/ScenoSheet.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "Repo/ScenoCableRepo.h"
#include "Repo/ScenoFixtureRepo.h"
#include "Repo/ScenoLayerRepo.h"
#include "Repo/ScenoProjectRepo.h"

namespace
{
	FString MakeExportTestDirectory(const TCHAR* Name)
	{
		const FString Directory = FPaths::ProjectSavedDir() / TEXT("ScenoUI/Tests") /
			FString::Printf(TEXT("%s-%s"), Name, *FGuid::NewGuid().ToString(EGuidFormats::Digits));
		IFileManager::Get().MakeDirectory(*Directory, true);
		return Directory;
	}

	/** Projet minimal : 2 fixtures, 1 cable. Le repere n'est pose que si demande. */
	bool CreateExportProject(FScenoDatabase& Database, FScenoProject& OutProject, bool bLabelCable,
		FString& OutError)
	{
		FScenoProjectRepo Projects(Database);
		OutProject.Name = TEXT("Export Test");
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
		FScenoFixtureTypeRow Type;
		Type.Id = TEXT("type.wash");
		Type.Name = TEXT("Wash LED");
		Type.Manufacturer = TEXT("Sceno");
		Type.Category = TEXT("Wash");
		Type.Footprint = 16;
		Type.WidthCm = 32.0;
		Type.HeightCm = 41.0;
		Type.DepthCm = 24.0;
		Type.WeightKg = 8.5;
		Type.PowerWatts = 250.0;
		if (!Fixtures.UpsertType(Type))
		{
			OutError = TEXT("type non cree");
			return false;
		}

		TArray<FScenoFixture> Rows;
		for (int32 Index = 0; Index < 2; ++Index)
		{
			FScenoFixture& Fixture = Rows.AddDefaulted_GetRef();
			Fixture.ProjectId = OutProject.Id;
			Fixture.LayerId = Layer.Id;
			Fixture.TypeId = TEXT("type.wash");
			Fixture.DmxMode = TEXT("Basic");
			Fixture.Universe = 1;
			Fixture.Address = 1 + Index * 20;
			Fixture.Location = FVector(100.0 * Index, 0.0, 400.0);
		}

		int32 Inserted = 0;
		if (!Fixtures.InsertBatch(Rows, Inserted) || Inserted != 2)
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
		Cable.Label = bLabelCable ? TEXT("COU-001") : FString();
		if (!Cables.Create(Cable))
		{
			OutError = TEXT("cable non cree");
			return false;
		}

		return true;
	}

	int32 CountOccurrences(const FString& Haystack, const FString& Needle)
	{
		if (Needle.IsEmpty())
		{
			return 0;
		}

		int32 Count = 0;
		int32 From = 0;
		while (true)
		{
			const int32 Found = Haystack.Find(Needle, ESearchCase::CaseSensitive, ESearchDir::FromStart, From);
			if (Found == INDEX_NONE)
			{
				return Count;
			}
			++Count;
			From = Found + Needle.Len();
		}
	}
}

/**
 * Chemin d'export du panneau : la demande que construit l'onglet Export, pas seulement
 * `ScenoLayoutExport`. Fichiers ecrits, planche parametree (papier, exemplaires, traits de
 * coupe), projet sans repere signale en avertissement, dossier impossible signale en echec.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoWorkspaceExportTest,
	"Sceno.Workspace.Export",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoWorkspaceExportTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeExportTestDirectory(TEXT("export"));

	FScenoDatabase Database;
	FString Error;
	if (!TestTrue(TEXT("base ouverte"), Database.Open(Directory / TEXT("export.db"), Error)))
	{
		AddError(Error);
		return false;
	}

	FScenoProject Project;
	if (!TestTrue(TEXT("projet cree"), CreateExportProject(Database, Project, true, Error)))
	{
		AddError(Error);
		Database.Close();
		return false;
	}

	// 1. Tous les formats, planche A3, un exemplaire par cable, sans traits de coupe.
	const FString FullDirectory = Directory / TEXT("complet");
	FScenoExportRequest Request;
	Request.Directory = FullDirectory;
	Request.Separator = TEXT(';');
	Request.bPdf = true;
	Request.bJson = true;
	Request.bEquipment = true;
	Request.bPatch = true;
	Request.bCabling = true;
	Request.bLabels = true;
	Request.LabelOptions.Paper = EScenoPaperSize::A3;
	Request.LabelOptions.CopiesPerCable = 1;
	Request.LabelOptions.bCutMarks = false;

	FScenoExportResult Result;
	FString OutError;
	if (!TestTrue(TEXT("export execute"), ScenoWorkspaceExport::Run(Database, Project.Id,
		FScenoSheetDocument(), Request, Result, OutError)))
	{
		AddError(OutError);
		Database.Close();
		return false;
	}

	TestEqual(TEXT("aucun echec"), Result.Errors.Num(), 0);
	TestEqual(TEXT("aucun avertissement"), Result.Warnings.Num(), 0);
	TestEqual(TEXT("6 fichiers ecrits"), Result.Written.Num(), 6);
	TestEqual(TEXT("dossier resolu"), Result.Directory, FPaths::ConvertRelativePathToFull(FullDirectory));

	const TCHAR* const Files[] = { TEXT("plan.pdf"), TEXT("scene.json"), TEXT("materiel.csv"),
		TEXT("patch.csv"), TEXT("cablage.csv"), TEXT("etiquettes.pdf") };
	for (const TCHAR* File : Files)
	{
		TestTrue(FString::Printf(TEXT("fichier %s"), File),
			IFileManager::Get().FileExists(*(FullDirectory / File)));
	}

	FString LabelPdf;
	TestTrue(TEXT("planche relue"), FFileHelper::LoadFileToString(LabelPdf,
		*(FullDirectory / TEXT("etiquettes.pdf"))));
	TestEqual(TEXT("un exemplaire : repere imprime une fois"), CountOccurrences(LabelPdf, TEXT("COU-001")), 1);
	TestTrue(TEXT("feuille A3 (297 x 420 mm)"), LabelPdf.Contains(TEXT("/MediaBox [0 0 841.890 1190.551]")));
	TestFalse(TEXT("sans traits de coupe"), LabelPdf.Contains(TEXT("[1.2 1.2] 0 d")));

	// 2. Reglages par defaut du panneau : A4, deux exemplaires, traits de coupe actifs.
	const FString DefaultDirectory = Directory / TEXT("defaut");
	FScenoExportRequest DefaultRequest;
	DefaultRequest.Directory = DefaultDirectory;
	DefaultRequest.bPdf = false;
	DefaultRequest.bLabels = true;

	FScenoExportResult DefaultResult;
	if (!TestTrue(TEXT("export par defaut"), ScenoWorkspaceExport::Run(Database, Project.Id,
		FScenoSheetDocument(), DefaultRequest, DefaultResult, OutError)))
	{
		AddError(OutError);
		Database.Close();
		return false;
	}
	TestEqual(TEXT("un seul fichier"), DefaultResult.Written.Num(), 1);

	FString DefaultPdf;
	TestTrue(TEXT("planche par defaut relue"), FFileHelper::LoadFileToString(DefaultPdf,
		*(DefaultDirectory / TEXT("etiquettes.pdf"))));
	TestEqual(TEXT("deux exemplaires : repere imprime deux fois"),
		CountOccurrences(DefaultPdf, TEXT("COU-001")), 2);
	TestTrue(TEXT("feuille A4 (210 x 297 mm)"),
		DefaultPdf.Contains(TEXT("/MediaBox [0 0 595.276 841.890]")));
	TestTrue(TEXT("traits de coupe actifs"), DefaultPdf.Contains(TEXT("[1.2 1.2] 0 d")));

	// 3. Projet sans repere : avertissement, pas d'echec, pas de PDF muet.
	FScenoProject Bare;
	if (TestTrue(TEXT("projet sans repere cree"), CreateExportProject(Database, Bare, false, Error)))
	{
		const FString BareDirectory = Directory / TEXT("sans-repere");
		FScenoExportRequest BareRequest;
		BareRequest.Directory = BareDirectory;
		BareRequest.bPdf = false;
		BareRequest.bLabels = true;

		FScenoExportResult BareResult;
		TestTrue(TEXT("export sans repere execute"), ScenoWorkspaceExport::Run(Database, Bare.Id,
			FScenoSheetDocument(), BareRequest, BareResult, OutError));
		TestEqual(TEXT("aucun echec sans repere"), BareResult.Errors.Num(), 0);
		TestEqual(TEXT("un avertissement sans repere"), BareResult.Warnings.Num(), 1);
		TestTrue(TEXT("avertissement motive"), BareResult.Warnings.Num() > 0 &&
			BareResult.Warnings[0].Contains(TEXT("etiquettes")));
		TestFalse(TEXT("aucune planche muette"),
			IFileManager::Get().FileExists(*(BareDirectory / TEXT("etiquettes.pdf"))));
	}
	else
	{
		AddError(Error);
	}

	// 4. Dossier impossible (un fichier occupe le chemin) : echec explicite, rien d'ecrit.
	const FString Blocked = Directory / TEXT("bloque");
	FFileHelper::SaveStringToFile(TEXT("occupe"), *Blocked);
	FScenoExportRequest BlockedRequest;
	BlockedRequest.Directory = Blocked;
	BlockedRequest.bCabling = true;

	FScenoExportResult BlockedResult;
	TestFalse(TEXT("dossier impossible refuse"), ScenoWorkspaceExport::Run(Database, Project.Id,
		FScenoSheetDocument(), BlockedRequest, BlockedResult, OutError));
	TestTrue(TEXT("motif du refus"), OutError.Contains(TEXT("Export impossible")));
	TestEqual(TEXT("rien d'ecrit quand le dossier echoue"), BlockedResult.Written.Num(), 0);

	AddInfo(FString::Printf(TEXT("Export : %d fichier(s) sur le chemin complet, planche %d x %d, 1 puis 2 exemplaires"),
		Result.Written.Num(), 1, 2));

	Database.Close();
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
