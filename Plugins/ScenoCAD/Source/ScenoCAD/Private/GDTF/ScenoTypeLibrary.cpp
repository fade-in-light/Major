// Copyright Epic Games, Inc. All Rights Reserved.

#include "GDTF/ScenoTypeLibrary.h"

#include "Db/ScenoDatabase.h"
#include "GDTF/GdtfParser.h"
#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Model/ScenoImportReport.h"
#include "Repo/ScenoFixtureRepo.h"
#include "ScenoLogs.h"

namespace
{
	FString StripQuotes(const FString& Text)
	{
		FString Clean = Text.Replace(TEXT("\\"), TEXT("/"));
		Clean.ReplaceInline(TEXT("\""), TEXT("'"));
		Clean.ReplaceInline(TEXT("\r"), TEXT(" "));
		Clean.ReplaceInline(TEXT("\n"), TEXT(" "));
		return Clean;
	}
}

FString FScenoTypeImportSummary::Describe() const
{
	return FString::Printf(TEXT("%d crees, %d mis a jour, %d echec(s)"),
		Created, Updated, Failed);
}

FScenoTypeLibrary::FScenoTypeLibrary(FScenoDatabase& InDatabase)
	: Database(InDatabase)
{
}

FString FScenoTypeLibrary::MakeTypeId(const FString& Manufacturer, const FString& Model)
{
	auto Slug = [](const FString& Text)
	{
		FString Out;
		Out.Reserve(Text.Len());
		for (const TCHAR Char : Text)
		{
			if (FChar::IsAlnum(Char))
			{
				Out.AppendChar(FChar::ToLower(Char));
			}
			else if (!Out.EndsWith(TEXT("-")) && Out.Len() > 0)
			{
				Out.AppendChar(TEXT('-'));
			}
		}
		while (Out.EndsWith(TEXT("-")))
		{
			Out.LeftChopInline(1);
		}
		return Out;
	};

	const FString Left = Slug(Manufacturer);
	const FString Right = Slug(Model);
	if (Left.IsEmpty() && Right.IsEmpty())
	{
		return TEXT("type-inconnu");
	}
	if (Left.IsEmpty())
	{
		return Right;
	}
	if (Right.IsEmpty())
	{
		return Left;
	}
	return Left + TEXT(".") + Right;
}

FString FScenoTypeLibrary::MakeModesJson(const TArray<FScenoDmxMode>& Modes)
{
	FString Json = TEXT("[");
	for (int32 Index = 0; Index < Modes.Num(); ++Index)
	{
		if (Index > 0)
		{
			Json += TEXT(",");
		}
		Json += FString::Printf(TEXT("{\"name\":\"%s\",\"footprint\":%d}"),
			*StripQuotes(Modes[Index].Name.ToString()), Modes[Index].Footprint);
	}
	Json += TEXT("]");
	return Json;
}

int32 FScenoTypeLibrary::DefaultFootprint(const TArray<FScenoDmxMode>& Modes)
{
	return Modes.Num() > 0 ? Modes[0].Footprint : 0;
}

FScenoTypeImportSummary FScenoTypeLibrary::ImportFile(const FString& FilePath)
{
	FScenoTypeImportSummary Summary;
	FScenoTypeImportItem Item;
	Item.File = FilePath;

	FScenoImportReport ParseReport;
	FScenoFixtureType Parsed;
	if (!FGdtfParser::ImportFromFile(FilePath, Parsed, ParseReport))
	{
		Item.bFailed = true;
		Item.Detail = ParseReport.Entries.Num() > 0
			? ParseReport.Entries[0].Message
			: FString(TEXT("import impossible"));
		++Summary.Failed;
		Summary.Items.Add(Item);
		UE_LOG(LogScenoImport, Warning, TEXT("[ScenoImport] type refuse : file=%s raison=%s"),
			*FilePath, *Item.Detail);
		return Summary;
	}

	FScenoFixtureTypeRow Row;
	Row.Manufacturer = Parsed.Manufacturer.TrimStartAndEnd().IsEmpty()
		? FString(TEXT("Inconnu"))
		: Parsed.Manufacturer.TrimStartAndEnd();
	Row.Name = Parsed.Name.TrimStartAndEnd();
	Row.Id = MakeTypeId(Row.Manufacturer, Row.Name);
	Row.Footprint = DefaultFootprint(Parsed.Modes);
	Row.ModesJson = MakeModesJson(Parsed.Modes);

	// Blob : le fichier tel quel, borne pour ne pas gonfler la base sans limite.
	if (FFileHelper::LoadFileToArray(Row.GdtfBlob, *FilePath) && Row.GdtfBlob.Num() > MaxBlobBytes)
	{
		UE_LOG(LogScenoImport, Warning,
			TEXT("[ScenoImport] blob trop gros ignore : file=%s octets=%d"), *FilePath, Row.GdtfBlob.Num());
		Row.GdtfBlob.Reset();
	}

	FScenoFixtureRepo Repo(Database);
	FScenoFixtureTypeRow Existing;

	// Identite fabricant+modele : un re-import met a jour, il ne duplique pas. On cherche
	// aussi par identite metier pour reprendre une ligne creee avec un autre identifiant.
	const bool bFoundById = Repo.GetType(Row.Id, Existing);
	if (bFoundById)
	{
		Item.bUpdated = true;
	}
	else if (Repo.FindTypeByManufacturerModel(Row.Manufacturer, Row.Name, Existing))
	{
		Row.Id = Existing.Id;
		Item.bUpdated = true;
	}
	else
	{
		Item.bCreated = true;
	}

	// Le GDTF ne porte pas encore ces donnees : un re-import ne doit pas effacer une fiche
	// technique saisie a la main (T3). Seuls les champs issus du fichier sont rafraichis.
	if (Item.bUpdated)
	{
		Row.Category = Existing.Category;
		Row.WidthCm = Existing.WidthCm;
		Row.HeightCm = Existing.HeightCm;
		Row.DepthCm = Existing.DepthCm;
		Row.WeightKg = Existing.WeightKg;
		Row.PowerWatts = Existing.PowerWatts;
		Row.Connectors = Existing.Connectors;
	}

	if (!Repo.UpsertType(Row))
	{
		Item.bFailed = true;
		Item.Detail = TEXT("ecriture en base impossible");
		++Summary.Failed;
		Summary.Items.Add(Item);
		return Summary;
	}

	Item.TypeId = Row.Id;
	Item.Name = Row.Name;
	Item.Manufacturer = Row.Manufacturer;
	Item.Detail = FString::Printf(TEXT("footprint=%d modes=%d"), Row.Footprint, Parsed.Modes.Num());

	if (Item.bCreated)
	{
		++Summary.Created;
	}
	else
	{
		++Summary.Updated;
	}
	Summary.Items.Add(Item);

	UE_LOG(LogScenoImport, Display,
		TEXT("[ScenoImport] type %s id=%s fabricant=%s modele=%s footprint=%d modes=%d"),
		Item.bCreated ? TEXT("cree") : TEXT("mis a jour"), *Row.Id, *Row.Manufacturer,
		*Row.Name, Row.Footprint, Parsed.Modes.Num());
	return Summary;
}

FScenoTypeImportSummary FScenoTypeLibrary::ImportDirectory(const FString& Directory, bool bRecursive)
{
	FScenoTypeImportSummary Summary;

	TArray<FString> Files;
	if (bRecursive)
	{
		// `FindFilesRecursive` parcourt toujours les sous-dossiers ; ses deux derniers
		// parametres sont `Directories` (ici faux) et `bClearFileNames`, pas une profondeur.
		IFileManager::Get().FindFilesRecursive(Files, *Directory, TEXT("*.gdtf"), true, false, true);
	}
	else
	{
		// `FindFiles` ne lit que le dossier demande : c'est le sens de « a plat ». Attention,
		// il rend des noms de fichiers, pas des chemins : il faut recomposer le chemin.
		IFileManager::Get().FindFiles(Files, *Directory, TEXT("*.gdtf"));
		for (FString& File : Files)
		{
			File = Directory / File;
		}
	}
	Files.Sort();

	for (const FString& File : Files)
	{
		const FScenoTypeImportSummary One = ImportFile(File);
		Summary.Items.Append(One.Items);
		Summary.Created += One.Created;
		Summary.Updated += One.Updated;
		Summary.Failed += One.Failed;
	}

	UE_LOG(LogScenoImport, Display, TEXT("[ScenoImport] dossier %s : %s"),
		*Directory, *Summary.Describe());
	return Summary;
}

int32 FScenoTypeLibrary::List(TArray<FScenoFixtureTypeRow>& OutTypes)
{
	FScenoFixtureRepo Repo(Database);
	return Repo.ListTypes(OutTypes);
}

bool FScenoTypeLibrary::Find(const FString& Id, FScenoFixtureTypeRow& OutType)
{
	FScenoFixtureRepo Repo(Database);
	return Repo.GetType(Id, OutType);
}

bool FScenoTypeLibrary::FindByManufacturerModel(const FString& Manufacturer, const FString& Model,
	FScenoFixtureTypeRow& OutType)
{
	FScenoFixtureRepo Repo(Database);
	return Repo.FindTypeByManufacturerModel(Manufacturer, Model, OutType);
}

bool FScenoTypeLibrary::Remove(const FString& Id)
{
	FScenoFixtureRepo Repo(Database);
	return Repo.DeleteType(Id);
}

int32 FScenoTypeLibrary::Count()
{
	FScenoFixtureRepo Repo(Database);
	return Repo.CountTypes();
}
