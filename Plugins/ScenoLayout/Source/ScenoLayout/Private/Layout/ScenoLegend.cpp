// Copyright Epic Games, Inc. All Rights Reserved.

#include "Layout/ScenoLegend.h"

#include "Db/ScenoDatabase.h"
#include "Repo/ScenoFixtureRepo.h"
#include "Repo/ScenoLayerRepo.h"

namespace
{
	void SortSymbols(TArray<FScenoLegendSymbol>& Symbols)
	{
		Symbols.Sort([](const FScenoLegendSymbol& A, const FScenoLegendSymbol& B)
		{
			return A.Count != B.Count ? A.Count > B.Count : A.SymbolId < B.SymbolId;
		});
	}
}

FString ScenoLegendBuilder::SymbolMeaning(const FString& SymbolId)
{
	if (SymbolId == TEXT("projector_par"))
	{
		return TEXT("Projecteur PAR");
	}
	if (SymbolId == TEXT("projector_wash"))
	{
		return TEXT("Projecteur Wash");
	}
	if (SymbolId == TEXT("projector_profile"))
	{
		return TEXT("Decoupe (profile)");
	}
	if (SymbolId == TEXT("truss"))
	{
		return TEXT("Structure (truss)");
	}
	if (SymbolId == TEXT("socket"))
	{
		return TEXT("Prise de courant");
	}
	return SymbolId;
}

void ScenoLegendBuilder::BuildSymbols(const FScenoScene& Scene, TArray<FScenoLegendSymbol>& OutSymbols)
{
	TMap<FString, int32> Counts;
	for (const FScenoBoxInstance& Box : Scene.Boxes)
	{
		if (Box.bStructure || Box.SymbolId.IsEmpty())
		{
			continue;
		}
		Counts.FindOrAdd(Box.SymbolId) += 1;
	}

	OutSymbols.Reset();
	for (const TPair<FString, int32>& Pair : Counts)
	{
		FScenoLegendSymbol& Symbol = OutSymbols.AddDefaulted_GetRef();
		Symbol.SymbolId = Pair.Key;
		Symbol.Meaning = SymbolMeaning(Pair.Key);
		Symbol.Count = Pair.Value;
	}
	SortSymbols(OutSymbols);
}

bool ScenoLegendBuilder::BuildFixtures(FScenoDatabase& Database, const FString& ProjectId,
	const TArray<FString>& LayerIds, TArray<FScenoLegendFixture>& OutFixtures, FString& OutError)
{
	OutFixtures.Reset();

	FScenoLayerRepo Layers(Database);
	FScenoFixtureRepo Fixtures(Database);

	TMap<FString, FString> LayerNameById;
	for (const FScenoLayer& Layer : Layers.ListByProject(ProjectId))
	{
		LayerNameById.Add(Layer.Id, Layer.Name);
	}

	TArray<FScenoFixture> Rows;
	Fixtures.ListByProject(ProjectId, Rows);

	TMap<FString, FScenoFixtureTypeRow> TypeById;
	for (const FScenoFixture& Fixture : Rows)
	{
		if (TypeById.Contains(Fixture.TypeId))
		{
			continue;
		}
		FScenoFixtureTypeRow Type;
		Fixtures.GetType(Fixture.TypeId, Type);
		TypeById.Add(Fixture.TypeId, Type);
	}

	for (const FScenoFixture& Fixture : Rows)
	{
		if (LayerIds.Num() > 0 && !LayerIds.Contains(Fixture.LayerId))
		{
			continue;
		}

		const FScenoFixtureTypeRow* Type = TypeById.Find(Fixture.TypeId);
		FScenoLegendFixture& Row = OutFixtures.AddDefaulted_GetRef();
		Row.FixtureId = Fixture.Id;
		Row.TypeName = Type != nullptr ? Type->Name : Fixture.TypeId;
		Row.LayerName = LayerNameById.Contains(Fixture.LayerId)
			? LayerNameById[Fixture.LayerId] : Fixture.LayerId;
		Row.Universe = Fixture.Universe;
		Row.Address = Fixture.Address;
		Row.Footprint = Type != nullptr ? Type->Footprint : 0;
	}

	if (OutFixtures.Num() == 0 && Rows.Num() > 0 && LayerIds.Num() > 0)
	{
		OutError = TEXT("aucune fixture sur les calques demandes");
		return false;
	}
	return true;
}

bool ScenoLegendBuilder::Build(FScenoDatabase& Database, const FString& ProjectId,
	const FScenoScene& Scene, const TArray<FString>& LayerIds, FScenoLegend& OutLegend, FString& OutError)
{
	OutLegend.Symbols.Reset();
	OutLegend.Fixtures.Reset();

	if (!BuildFixtures(Database, ProjectId, LayerIds, OutLegend.Fixtures, OutError))
	{
		return false;
	}

	if (LayerIds.Num() == 0)
	{
		// Pas de filtre : la legende reflete la scene telle qu'elle est dessinee.
		BuildSymbols(Scene, OutLegend.Symbols);
		return true;
	}

	// Filtre de calque : on ne compte que les symboles des fixtures retenues.
	TMap<FString, FString> SymbolByFixture;
	for (const FScenoBoxInstance& Box : Scene.Boxes)
	{
		if (!Box.bStructure && !Box.SymbolId.IsEmpty())
		{
			SymbolByFixture.Add(Box.Id, Box.SymbolId);
		}
	}

	TMap<FString, int32> Counts;
	for (const FScenoLegendFixture& Fixture : OutLegend.Fixtures)
	{
		if (const FString* SymbolId = SymbolByFixture.Find(Fixture.FixtureId))
		{
			Counts.FindOrAdd(*SymbolId) += 1;
		}
	}

	for (const TPair<FString, int32>& Pair : Counts)
	{
		FScenoLegendSymbol& Symbol = OutLegend.Symbols.AddDefaulted_GetRef();
		Symbol.SymbolId = Pair.Key;
		Symbol.Meaning = SymbolMeaning(Pair.Key);
		Symbol.Count = Pair.Value;
	}
	SortSymbols(OutLegend.Symbols);
	return true;
}
