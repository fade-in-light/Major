// Copyright Epic Games, Inc. All Rights Reserved.

#include "MVR/ScenoMvrExporter.h"

#include "ScenoLogs.h"

#include "Db/ScenoDatabase.h"
#include "MVR/MvrWriter.h"
#include "Repo/ScenoDataTypes.h"
#include "Repo/ScenoFixtureRepo.h"
#include "Repo/ScenoLayerRepo.h"
#include "Repo/ScenoTypeModes.h"

FString FScenoMvrExportResult::Summary() const
{
	if (!bSucceeded)
	{
		return FString::Printf(TEXT("Export MVR refuse : %s"), *Error);
	}
	return FString::Printf(TEXT("%d fixture(s) et %d calque(s) exportes, %d avertissement(s)"),
		Fixtures, Layers, Warnings.Num());
}

FScenoMvrScene FScenoMvrExporter::BuildScene(const FString& ProjectId, TArray<FString>& OutWarnings) const
{
	FScenoMvrScene Scene;

	FScenoLayerRepo LayerRepo(Database);
	FScenoFixtureRepo FixtureRepo(Database);

	// --- calques ------------------------------------------------------------
	TMap<FString, int32> LayerIndexById;
	const TArray<FScenoLayer> Layers = LayerRepo.ListByProject(ProjectId);
	for (const FScenoLayer& Layer : Layers)
	{
		FScenoMvrLayer MvrLayer;
		MvrLayer.Name = FName(*Layer.Name);
		LayerIndexById.Add(Layer.Id, Scene.Layers.Add(MoveTemp(MvrLayer)));
	}

	// --- types : nom de fiche GDTF par identifiant --------------------------
	TArray<FScenoFixtureTypeRow> Types;
	FixtureRepo.ListTypes(Types);
	TMap<FString, FString> SpecByTypeId;
	TMap<FString, int32> FootprintByTypeId;
	TMap<FString, FString> ModesByTypeId;
	for (const FScenoFixtureTypeRow& Type : Types)
	{
		SpecByTypeId.Add(Type.Id, Type.Name);
		FootprintByTypeId.Add(Type.Id, Type.Footprint);
		ModesByTypeId.Add(Type.Id, Type.ModesJson);
	}

	// --- fixtures -----------------------------------------------------------
	TArray<FScenoFixture> Fixtures;
	FixtureRepo.ListByProject(ProjectId, Fixtures);

	FScenoMvrLayer OrphanLayer;
	OrphanLayer.Name = FName(TEXT("(sans calque)"));
	int32 OrphanIndex = INDEX_NONE;

	// Occupation par univers pour signaler un chevauchement (canal -> adresse de fixture).
	TMap<int32, TMap<int32, int32>> Occupancy;

	for (const FScenoFixture& Fixture : Fixtures)
	{
		FScenoMvrLayer* Target = nullptr;
		if (const int32* Index = LayerIndexById.Find(Fixture.LayerId))
		{
			Target = &Scene.Layers[*Index];
		}
		else
		{
			if (OrphanIndex == INDEX_NONE)
			{
				OrphanIndex = Scene.Layers.Add(MoveTemp(OrphanLayer));
				OutWarnings.AddUnique(TEXT("fixtures sans calque regroupees dans « (sans calque) »"));
			}
			Target = &Scene.Layers[OrphanIndex];
		}

		FScenoFixtureInstance Instance;
		Instance.Universe = Fixture.Universe;
		Instance.Address = Fixture.Address;
		Instance.DmxMode = FName(*Fixture.DmxMode);
		// Le modele stocke des centimetres, la scene MVR porte des metres (comme le parseur).
		Instance.Transform.SetLocation(FVector(Fixture.Location) / 100.0);
		Instance.Transform.SetRotation(Fixture.Rotation.Quaternion());
		Instance.Name = FString::Printf(TEXT("Fixture %s"), *Fixture.Id);

		if (const FString* Spec = SpecByTypeId.Find(Fixture.TypeId))
		{
			Instance.GdtfSpec = *Spec;
		}
		else
		{
			Instance.GdtfSpec = FString::Printf(TEXT("(type absent) %s"), *Fixture.TypeId);
			OutWarnings.AddUnique(FString::Printf(
				TEXT("type absent de la bibliotheque : %s"), *Fixture.TypeId));
		}

		// Chevauchement de patch : footprint du mode porte, repli sur celui du type.
		const int32* FootprintPtr = FootprintByTypeId.Find(Fixture.TypeId);
		const int32 TypeFootprint = FootprintPtr != nullptr ? *FootprintPtr : 1;
		const FString* ModesPtr = ModesByTypeId.Find(Fixture.TypeId);
		const int32 Footprint = ScenoTypeModes::ResolveFootprint(
			ModesPtr != nullptr ? *ModesPtr : FString(), Fixture.DmxMode, TypeFootprint);

		TMap<int32, int32>& Channels = Occupancy.FindOrAdd(Fixture.Universe);
		for (int32 Offset = 0; Offset < FMath::Max(1, Footprint); ++Offset)
		{
			const int32 Channel = Fixture.Address + Offset;
			if (!Channels.Contains(Channel))
			{
				Channels.Add(Channel, Fixture.Address);
			}
			else if (Channels[Channel] != Fixture.Address)
			{
				OutWarnings.AddUnique(FString::Printf(
					TEXT("chevauchement de patch : univers %d adresse %d"),
					Fixture.Universe, Fixture.Address));
				break;
			}
		}

		Target->Fixtures.Add(MoveTemp(Instance));
	}

	return Scene;
}

FScenoMvrExportResult FScenoMvrExporter::ExportProject(const FString& ProjectId, const FString& FilePath)
{
	FScenoMvrExportResult Result;

	if (ProjectId.IsEmpty())
	{
		Result.Error = TEXT("projet manquant");
		return Result;
	}

	const FScenoMvrScene Scene = BuildScene(ProjectId, Result.Warnings);
	Result.Layers = Scene.Layers.Num();
	for (const FScenoMvrLayer& Layer : Scene.Layers)
	{
		Result.Fixtures += Layer.Fixtures.Num();
	}

	if (!FMvrWriter::WriteToFile(Scene, FilePath, Result.Error))
	{
		return Result;
	}

	Result.bSucceeded = true;
	UE_LOG(LogScenoImport, Display, TEXT("[ScenoImport] mvr export fixtures=%d layers=%d warnings=%d file=%s"),
		Result.Fixtures, Result.Layers, Result.Warnings.Num(), *FilePath);
	return Result;
}
