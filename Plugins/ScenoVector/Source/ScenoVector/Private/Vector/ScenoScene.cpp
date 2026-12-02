// Copyright Epic Games, Inc. All Rights Reserved.

#include "Vector/ScenoScene.h"

#include "Db/ScenoDatabase.h"
#include "Repo/ScenoCableRepo.h"
#include "Repo/ScenoFixtureRepo.h"

void FScenoScene::AddFixture(const FString& Id, const FVector& Location, double YawDeg,
	const FString& SymbolId, const FString& Label)
{
	FScenoBoxInstance& Box = Boxes.AddDefaulted_GetRef();
	Box.Id = Id;
	Box.Center = Location;
	Box.Extent = FVector(20.0, 20.0, 30.0);
	Box.YawDeg = YawDeg;
	Box.SymbolId = SymbolId;
	Box.Label = Label;
	Box.bStructure = false;
}

void FScenoScene::AddStructure(const FString& Id, const FVector& Center, const FVector& Extent)
{
	FScenoBoxInstance& Box = Boxes.AddDefaulted_GetRef();
	Box.Id = Id;
	Box.Center = Center;
	Box.Extent = Extent;
	Box.SymbolId = TEXT("truss");
	Box.Label = Id;
	Box.bStructure = true;
}

FBox FScenoScene::GetBounds() const
{
	FBox Bounds(ForceInit);
	for (const FScenoBoxInstance& Box : Boxes)
	{
		Bounds += FBox(Box.Center - Box.Extent, Box.Center + Box.Extent);
	}
	return Bounds;
}

bool ScenoLoadSceneFromDatabase(FScenoDatabase& Database, const FString& ProjectId,
	FScenoScene& OutScene, FString& OutError)
{
	if (ProjectId.IsEmpty())
	{
		OutError = TEXT("identifiant de projet vide");
		return false;
	}

	FScenoFixtureRepo Fixtures(Database);
	TArray<FScenoFixture> Rows;
	Fixtures.ListByProject(ProjectId, Rows);

	OutScene.Boxes.Reset();
	OutScene.Cables.Reset();

	TMap<FString, FVector> LocationsById;
	for (const FScenoFixture& Fixture : Rows)
	{
		const FString Label = FString::Printf(TEXT("%d/%03d"), Fixture.Universe, Fixture.Address);
		OutScene.AddFixture(Fixture.Id, Fixture.Location, Fixture.Rotation.Yaw, TEXT("projector_par"), Label);
		LocationsById.Add(Fixture.Id, Fixture.Location);
	}

	FScenoCableRepo Cables(Database);
	TArray<FScenoCable> CablesRows;
	Cables.ListByProject(ProjectId, CablesRows);
	for (const FScenoCable& Cable : CablesRows)
	{
		const FVector* From = LocationsById.Find(Cable.FromFixture);
		const FVector* To = LocationsById.Find(Cable.ToFixture);
		if (From != nullptr && To != nullptr)
		{
			FScenoCableRun& Run = OutScene.Cables.AddDefaulted_GetRef();
			Run.From = *From;
			Run.To = *To;
		}
	}

	if (OutScene.Boxes.Num() == 0)
	{
		OutError = TEXT("aucune fixture dans ce projet");
		return false;
	}
	return true;
}
