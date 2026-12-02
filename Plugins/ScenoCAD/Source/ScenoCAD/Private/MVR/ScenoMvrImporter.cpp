// Copyright Epic Games, Inc. All Rights Reserved.

#include "MVR/ScenoMvrImporter.h"

#include "ScenoLogs.h"

#include "Binding/ScenoChangeBus.h"
#include "Binding/ScenoCommand.h"
#include "Binding/ScenoUndoStack.h"
#include "Db/ScenoDatabase.h"
#include "HAL/PlatformTime.h"
#include "Misc/Paths.h"
#include "Misc/SecureHash.h"
#include "Repo/ScenoDataTypes.h"
#include "Repo/ScenoFixtureRepo.h"
#include "Repo/ScenoLayerRepo.h"
#include "Scene/ScenoSceneCommands.h"

namespace
{
	/** Comparaison de noms tolerante : casse, espaces, tirets et soulignes ignores. */
	FString NormalizeName(const FString& Value)
	{
		FString Out;
		Out.Reserve(Value.Len());
		for (const TCHAR Char : Value)
		{
			if (FChar::IsAlnum(Char))
			{
				Out.AppendChar(FChar::ToLower(Char));
			}
		}
		return Out;
	}

	FString StemOf(const FString& Spec)
	{
		return FPaths::GetBaseFilename(Spec);
	}

	/**
	 * Identifiant stable d'une instance MVR : un re-import doit reconnaitre ses fixtures.
	 * Le MVR ne fournit pas d'identifiant stable lisible (le parseur en fabrique un a chaque
	 * lecture), donc on derive l'identifiant de ce qui ne bouge pas : calque, spec, univers,
	 * adresse et rang dans le calque.
	 */
	FString StableFixtureId(const FString& LayerName, const FScenoFixtureInstance& Instance, int32 Index)
	{
		const FString Key = FString::Printf(TEXT("%s|%s|%d|%d|%d"),
			*LayerName, *Instance.GdtfSpec, Instance.Universe, Instance.Address, Index);
		return FString::Printf(TEXT("fixture.mvr.%s"), *FMD5::HashAnsiString(*Key));
	}
}

FString FScenoMvrImportResult::Summary() const
{
	if (!bSucceeded)
	{
		return FString::Printf(TEXT("Import MVR refuse : %s"), *Error);
	}

	return FString::Printf(
		TEXT("%d fixture(s) importee(s), %d deja presente(s), %d type(s) inconnu(s), %d calque(s) cree(s)"),
		Imported, Skipped, UnknownTypes, CreatedLayers.Num());
}

FScenoMvrImporter::FScenoMvrImporter(FScenoDatabase& InDatabase, FScenoChangeBus& InBus)
	: Database(InDatabase)
	, Bus(InBus)
{
}

FScenoMvrImportResult FScenoMvrImporter::ImportFile(const FString& FilePath,
	const FScenoMvrImportOptions& Options)
{
	FScenoMvrImportResult Result;
	const double StartSeconds = FPlatformTime::Seconds();

	FScenoMvrScene Scene;
	FScenoImportReport Report;
	if (!FMvrParser::ImportFromFile(FilePath, Scene, Report))
	{
		Result.Error = FString::Printf(TEXT("lecture MVR impossible : %s"), *FilePath);
		UE_LOG(LogScenoImport, Error, TEXT("[ScenoImport] mvr file=%s error=%s"),
			*FilePath, *Result.Error);
		Result.DurationMs = (FPlatformTime::Seconds() - StartSeconds) * 1000.0;
		return Result;
	}

	Result = ImportScene(Scene, Options);
	Result.DurationMs = (FPlatformTime::Seconds() - StartSeconds) * 1000.0;

	UE_LOG(LogScenoImport, Display,
		TEXT("[ScenoImport] mvr fixtures=%d ok=%d unknown=%d skipped=%d time=%.0fms"),
		Result.FixturesFound, Result.Imported, Result.UnknownTypes, Result.Skipped, Result.DurationMs);
	return Result;
}

FScenoMvrImportResult FScenoMvrImporter::ImportScene(const FScenoMvrScene& Scene,
	const FScenoMvrImportOptions& Options)
{
	FScenoMvrImportResult Result;

	if (Options.ProjectId.IsEmpty())
	{
		Result.Error = TEXT("projet cible manquant");
		return Result;
	}

	FScenoFixtureRepo Fixtures(Database);
	FScenoLayerRepo Layers(Database);
	FScenoSceneCommands SceneCommands(Database, Bus);
	FScenoFixtureCommands FixtureCommands(Database, Bus);

	// Un import complet ne doit s'annuler que d'un geste : calques et fixtures dans la meme
	// entree d'undo.
	if (UndoStack != nullptr)
	{
		UndoStack->BeginComposite();
		SceneCommands.SetUndoStack(UndoStack);
		FixtureCommands.SetUndoStack(UndoStack);
	}

	// --- types disponibles, indexes par nom normalise -----------------------
	TArray<FScenoFixtureTypeRow> Types;
	Fixtures.ListTypes(Types);
	TMap<FString, FString> TypesByName;
	TMap<FString, FString> TypesById;
	for (const FScenoFixtureTypeRow& Type : Types)
	{
		TypesByName.Add(NormalizeName(Type.Name), Type.Id);
		TypesById.Add(NormalizeName(Type.Id), Type.Id);
	}

	FString PlaceholderTypeId;
	auto EnsurePlaceholderType = [&]() -> bool
	{
		if (!PlaceholderTypeId.IsEmpty())
		{
			return true;
		}
		if (!Options.bCreatePlaceholderType)
		{
			return false;
		}
		FScenoFixtureTypeRow Placeholder;
		Placeholder.Id = FScenoMvrImportResult::PlaceholderTypeId();
		Placeholder.Name = TEXT("Type inconnu (MVR)");
		Placeholder.Manufacturer = TEXT("MVR");
		Placeholder.Footprint = 1;
		if (!Fixtures.UpsertType(Placeholder))
		{
			return false;
		}
		PlaceholderTypeId = Placeholder.Id;
		return true;
	};

	// --- calques : reutilisation par nom, creation sinon --------------------
	TMap<FString, FString> LayerIds;
	const TArray<FScenoLayer> ExistingLayers = Layers.ListByProject(Options.ProjectId);
	for (const FScenoLayer& Layer : ExistingLayers)
	{
		LayerIds.Add(NormalizeName(Layer.Name), Layer.Id);
	}

	auto ResolveLayer = [&](const FString& MvrLayerName, FString& OutLayerId) -> bool
	{
		const FString Wanted = MvrLayerName.IsEmpty() ? Options.DefaultLayerName : MvrLayerName;
		const FString Key = NormalizeName(Wanted);
		if (const FString* Found = LayerIds.Find(Key))
		{
			OutLayerId = *Found;
			Result.ReusedLayers.AddUnique(Wanted);
			return true;
		}

		FScenoLayer Layer;
		Layer.ProjectId = Options.ProjectId;
		Layer.Name = Wanted;
		Layer.SortOrder = ExistingLayers.Num() + Result.CreatedLayers.Num();
		if (SceneCommands.CreateLayer(Layer, EScenoChangeOrigin::Import, Result.Error)
			!= EScenoCommandStatus::Applied)
		{
			return false;
		}

		LayerIds.Add(Key, Layer.Id);
		Result.CreatedLayers.Add(Wanted);
		OutLayerId = Layer.Id;
		return true;
	};

	// --- fixtures -----------------------------------------------------------
	TArray<FScenoFixture> ToWrite;
	TArray<FString> SeenIds;

	for (const FScenoMvrLayer& MvrLayer : Scene.Layers)
	{
		Result.FixturesFound += MvrLayer.Fixtures.Num();

		FString LayerId;
		if (!ResolveLayer(MvrLayer.Name.ToString(), LayerId))
		{
			Result.Error = Result.Error.IsEmpty() ? TEXT("calque non cree") : Result.Error;
			if (UndoStack != nullptr)
			{
				UndoStack->EndComposite();
			}
			return Result;
		}

		int32 Index = 0;
		for (const FScenoFixtureInstance& Instance : MvrLayer.Fixtures)
		{
			const int32 InstanceIndex = Index++;

			// Resolution du type : correspondance explicite, puis nom de fichier / nom / id.
			FString TypeId;
			if (const FString* Override = Options.TypeIdOverride.Find(Instance.GdtfSpec))
			{
				TypeId = *Override;
			}
			else
			{
				const FString Stem = NormalizeName(StemOf(Instance.GdtfSpec));
				if (const FString* Found = TypesByName.Find(Stem))
				{
					TypeId = *Found;
				}
				else if (const FString* FoundById = TypesById.Find(Stem))
				{
					TypeId = *FoundById;
				}
			}

			if (TypeId.IsEmpty())
			{
				++Result.UnknownTypes;
				Result.UnknownTypeSpecs.AddUnique(
					Instance.GdtfSpec.IsEmpty() ? FString(TEXT("(sans gdtfSpec)")) : Instance.GdtfSpec);
				if (!EnsurePlaceholderType())
				{
					Result.Error = TEXT("type inconnu et creation du type de remplacement refusee");
					if (UndoStack != nullptr)
					{
						UndoStack->EndComposite();
					}
					return Result;
				}
				TypeId = PlaceholderTypeId;
			}

			const FString FixtureId = StableFixtureId(MvrLayer.Name.ToString(), Instance, InstanceIndex);
			if (SeenIds.Contains(FixtureId))
			{
				continue;
			}
			SeenIds.Add(FixtureId);

			FScenoFixture Existing;
			if (Fixtures.GetById(FixtureId, Existing))
			{
				++Result.Skipped;
				continue;
			}

			FScenoFixture Fixture;
			Fixture.Id = FixtureId;
			Fixture.ProjectId = Options.ProjectId;
			Fixture.LayerId = LayerId;
			Fixture.TypeId = TypeId;
			Fixture.DmxMode = Instance.DmxMode.ToString();
			Fixture.Universe = Instance.Universe;
			Fixture.Address = Instance.Address;
			// Le parseur rend des metres ; le modele memoire travaille en centimetres.
			Fixture.Location = Instance.Transform.GetLocation() * 100.0;
			Fixture.Rotation = Instance.Transform.Rotator();
			ToWrite.Add(MoveTemp(Fixture));
		}
	}

	if (ToWrite.Num() > 0)
	{
		if (FixtureCommands.Import(ToWrite, EScenoChangeOrigin::Import, Result.Error)
			!= EScenoCommandStatus::Applied)
		{
			if (UndoStack != nullptr)
			{
				UndoStack->EndComposite();
			}
			return Result;
		}
		Result.Imported = ToWrite.Num();
	}

	if (UndoStack != nullptr)
	{
		UndoStack->EndComposite();
	}

	Result.bSucceeded = true;
	return Result;
}
