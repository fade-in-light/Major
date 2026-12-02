// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Layout/ScenoLegend.h"
#include "Layout/ScenoViewport.h"
#include "Vector/ScenoVecTypes.h"
#include "ScenoSheet.generated.h"

class FScenoSheetDocument;

/** Formats de papier (mm, portrait). */
UENUM()
enum class EScenoPaperSize : uint8
{
	A4,
	A3,
	A2,
	A1,
	A0,
};

namespace ScenoLayoutPaper
{
	SCENOLAYOUT_API FScenoVec2 SizeMm(EScenoPaperSize Size, bool bLandscape);
	SCENOLAYOUT_API FString Name(EScenoPaperSize Size);
}

/** Cartouche d'une feuille : champs lies a la base, mis a jour a l'export. */
USTRUCT()
struct SCENOLAYOUT_API FScenoTitleBlock
{
	GENERATED_BODY()

	UPROPERTY()
	FString ProjectName;

	UPROPERTY()
	FString Client;

	UPROPERTY()
	FString Location;

	UPROPERTY()
	FString Author;

	UPROPERTY()
	FString Revision = TEXT("R01");

	UPROPERTY()
	FString ScaleText = TEXT("1:50");

	UPROPERTY()
	FDateTime Date = FDateTime::Now();

	UPROPERTY()
	FScenoVec2 RectMinMm;

	UPROPERTY()
	FScenoVec2 RectSizeMm = FScenoVec2(180.0, 50.0);

	bool IsValid() const { return RectSizeMm.X > 0.0 && RectSizeMm.Y > 0.0; }
};

/** Une feuille de mise en page. */
USTRUCT()
struct SCENOLAYOUT_API FScenoSheet
{
	GENERATED_BODY()

	UPROPERTY()
	FGuid Id;

	UPROPERTY()
	FString Name = TEXT("Feuille");

	UPROPERTY()
	EScenoPaperSize Paper = EScenoPaperSize::A3;

	UPROPERTY()
	bool bLandscape = true;

	UPROPERTY()
	double MarginMm = 10.0;

	UPROPERTY()
	TArray<FScenoViewport> Viewports;

	UPROPERTY()
	TArray<FScenoTitleBlock> TitleBlocks;

	/** Legende automatique dessinee dans le dossier quand `bEnabled` est vrai. */
	UPROPERTY()
	FScenoLegend Legend;

	FScenoVec2 PaperSizeMm() const { return ScenoLayoutPaper::SizeMm(Paper, bLandscape); }

	FScenoViewport* FindViewport(const FGuid& ViewportId)
	{
		return Viewports.FindByPredicate([&](const FScenoViewport& Viewport) { return Viewport.Id == ViewportId; });
	}
};

/** Revision d'un export (historique, comparaison). */
USTRUCT()
struct SCENOLAYOUT_API FScenoLayoutRevision
{
	GENERATED_BODY()

	UPROPERTY()
	FString Label = TEXT("R01");

	UPROPERTY()
	FDateTime Date = FDateTime::Now();

	UPROPERTY()
	FString Author = TEXT("ScenoSuite");

	UPROPERTY()
	int32 PageCount = 0;

	UPROPERTY()
	FString Hash;

	UPROPERTY()
	FString Notes;

	/** Instantane du listing (patch, inventaire, cablage) servant au diff entre revisions. */
	UPROPERTY()
	TArray<FString> Listing;
};

/** Difference entre deux revisions : lignes de listing apparues et disparues. */
USTRUCT()
struct SCENOLAYOUT_API FScenoRevisionDiff
{
	GENERATED_BODY()

	UPROPERTY()
	TArray<FString> Added;

	UPROPERTY()
	TArray<FString> Removed;

	UPROPERTY()
	int32 PagesBefore = 0;

	UPROPERTY()
	int32 PagesAfter = 0;

	UPROPERTY()
	bool bIdentical = true;

	int32 NumChanges() const { return Added.Num() + Removed.Num(); }
};

/** Diff des listings : lignes presentes dans `After` et pas dans `Before`, et inversement. */
SCENOLAYOUT_API FScenoRevisionDiff DiffRevisions(const FScenoLayoutRevision& Before,
	const FScenoLayoutRevision& After);

/**
 * Enregistre une revision complete : listing lu en base, hash du listing, feuilles du document.
 * @return false si le listing est vide (base injoignable ou projet sans donnee).
 */
SCENOLAYOUT_API bool RecordRevision(FScenoSheetDocument& Document, FScenoDatabase& Database,
	const FString& ProjectId, const FString& Author, const FString& Notes,
	FScenoLayoutRevision& OutRevision, FString& OutError);

/** Document de mises en page : feuilles + historique des exports. */
class SCENOLAYOUT_API FScenoSheetDocument
{
public:
	FScenoSheetDocument() = default;

	TArray<FScenoSheet>& Sheets() { return SheetsData; }
	const TArray<FScenoSheet>& Sheets() const { return SheetsData; }

	FScenoSheet* AddSheet(const FString& Name, EScenoPaperSize Paper, bool bLandscape);
	FScenoSheet* FindSheet(const FGuid& SheetId);

	int32 NumSheets() const { return SheetsData.Num(); }

	TArray<FScenoLayoutRevision>& History() { return HistoryData; }
	const TArray<FScenoLayoutRevision>& History() const { return HistoryData; }

	/** Cree la prochaine revision (R01, R02, ...) et l'ajoute a l'historique. */
	FScenoLayoutRevision MakeRevision(int32 PageCount, const FString& Author, const FString& Hash, const FString& Notes);

	int32 NextRevisionNumber() const { return HistoryData.Num() + 1; }

private:
	TArray<FScenoSheet> SheetsData;
	TArray<FScenoLayoutRevision> HistoryData;
};
