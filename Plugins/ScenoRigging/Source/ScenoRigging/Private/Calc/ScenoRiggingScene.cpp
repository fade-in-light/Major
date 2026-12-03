// Copyright Epic Games, Inc. All Rights Reserved.

#include "Calc/ScenoRiggingScene.h"

#include "Db/ScenoDatabase.h"
#include "Repo/ScenoDataTypes.h"
#include "Repo/ScenoFixtureRepo.h"
#include "Repo/ScenoLayerRepo.h"

namespace
{
	constexpr double MinSpanLengthM = 0.5;
	constexpr double TransverseWarningCm = 25.0;

	FString ShortIdentifier(const FString& Id)
	{
		return Id.IsEmpty() ? FString(TEXT("sans-calque")) : Id.Left(8);
	}
}

FScenoTrussSection ScenoRiggingScene::MakeExampleSection()
{
	FScenoTrussSection Section;
	Section.Id = TEXT("section.sx30-exemple");
	Section.Name = TEXT("Pont exemple 30 (donnees d'exemple)");
	Section.YoungModulusMPa = 70000.0;
	Section.InertiaCm4 = 1150.0;
	Section.SectionModulusCm3 = 235.0;
	Section.AllowableStressMPa = 120.0;
	Section.SelfWeightKgPerM = 8.5;
	Section.DeflectionLimitRatio = 200.0;
	return Section;
}

bool ScenoRiggingScene::BuildFromProject(FScenoDatabase& Database, const FString& ProjectId,
	const FScenoRiggingSceneSettings& Settings, FScenoStructure& OutStructure,
	TArray<FString>& OutWarnings, FString& OutError)
{
	OutStructure = FScenoStructure();
	OutWarnings.Reset();
	OutError.Empty();

	if (ProjectId.IsEmpty())
	{
		OutError = TEXT("projet vide");
		return false;
	}
	if (!Settings.Section.IsComplete())
	{
		OutError = TEXT("section incomplete : renseigner E, I, W, contrainte admissible et poids propre");
		return false;
	}
	if (Settings.HoistCapacityKg <= 0.0)
	{
		OutError = TEXT("capacite de palan nulle ou negative");
		return false;
	}

	FScenoFixtureRepo FixtureRepo(Database);
	TArray<FScenoFixture> Fixtures;
	if (FixtureRepo.ListByProject(ProjectId, Fixtures) <= 0)
	{
		OutError = TEXT("aucune fixture dans le projet");
		return false;
	}

	// Le poids doit etre connu pour chaque fixture : une valeur manquante ferait sous-estimer
	// la charge, donc elle est refusee au lieu d'etre remplacee par un defaut.
	TMap<FString, FScenoFixtureTypeRow> Types;
	for (const FScenoFixture& Fixture : Fixtures)
	{
		FScenoFixtureTypeRow* Type = Types.Find(Fixture.TypeId);
		if (Type == nullptr)
		{
			FScenoFixtureTypeRow Loaded;
			if (!FixtureRepo.GetType(Fixture.TypeId, Loaded))
			{
				OutError = FString::Printf(TEXT("type '%s' introuvable pour la fixture '%s'"),
					*Fixture.TypeId, *Fixture.Id.Left(8));
				return false;
			}
			Type = &Types.Add(Fixture.TypeId, MoveTemp(Loaded));
		}
		if (Type->WeightKg <= 0.0)
		{
			OutError = FString::Printf(TEXT("poids inconnu pour le type '%s' : calcul refuse"),
				Type->Name.IsEmpty() ? *Type->Id : *Type->Name);
			return false;
		}
	}

	// Un calque = un pont. Les calques sont parcourus dans l'ordre de la base.
	FScenoLayerRepo LayerRepo(Database);
	const TArray<FScenoLayer> Layers = LayerRepo.ListByProject(ProjectId);
	TMap<FString, FString> LayerNames;
	TArray<FString> LayerOrder;
	for (const FScenoLayer& Layer : Layers)
	{
		LayerNames.Add(Layer.Id, Layer.Name);
		LayerOrder.Add(Layer.Id);
	}

	TMap<FString, TArray<FScenoFixture>> FixturesByLayer;
	for (const FScenoFixture& Fixture : Fixtures)
	{
		FixturesByLayer.FindOrAdd(Fixture.LayerId).Add(Fixture);
	}
	for (const TPair<FString, TArray<FScenoFixture>>& Pair : FixturesByLayer)
	{
		if (!LayerOrder.Contains(Pair.Key))
		{
			LayerOrder.Add(Pair.Key);
		}
	}

	FScenoTrussSection Section = Settings.Section;
	if (Section.Id.IsEmpty())
	{
		Section.Id = TEXT("section.scene");
	}
	OutStructure.Name = FString::Printf(TEXT("Scene %s"), *ShortIdentifier(ProjectId));
	OutStructure.Sections.Add(Section);

	for (const FString& LayerId : LayerOrder)
	{
		const TArray<FScenoFixture>* Group = FixturesByLayer.Find(LayerId);
		if (Group == nullptr || Group->Num() == 0)
		{
			continue;
		}

		const FString LayerName = LayerNames.Contains(LayerId)
			? LayerNames[LayerId] : ShortIdentifier(LayerId);
		if (Group->Num() < 2)
		{
			OutWarnings.Add(FString::Printf(
				TEXT("calque '%s' ignore : au moins deux fixtures sont necessaires pour un pont"), *LayerName));
			continue;
		}

		FVector Min((*Group)[0].Location);
		FVector Max(Min);
		for (const FScenoFixture& Fixture : *Group)
		{
			Min.X = FMath::Min(Min.X, Fixture.Location.X);
			Min.Y = FMath::Min(Min.Y, Fixture.Location.Y);
			Min.Z = FMath::Min(Min.Z, Fixture.Location.Z);
			Max.X = FMath::Max(Max.X, Fixture.Location.X);
			Max.Y = FMath::Max(Max.Y, Fixture.Location.Y);
			Max.Z = FMath::Max(Max.Z, Fixture.Location.Z);
		}

		const bool bAlongX = (Max.X - Min.X) >= (Max.Y - Min.Y);
		const double LengthM = (bAlongX ? Max.X - Min.X : Max.Y - Min.Y) / 100.0;
		if (LengthM < MinSpanLengthM)
		{
			OutWarnings.Add(FString::Printf(
				TEXT("calque '%s' ignore : portee %.2f m inferieure a %.2f m"), *LayerName, LengthM, MinSpanLengthM));
			continue;
		}

		const double TransverseCm = bAlongX ? Max.Y - Min.Y : Max.X - Min.X;
		if (TransverseCm > TransverseWarningCm)
		{
			OutWarnings.Add(FString::Printf(
				TEXT("calque '%s' : %.0f cm d'ecart transversal projetes sur l'axe %s ; les charges hors axe ne sont pas modelisees"),
				*LayerName, TransverseCm, bAlongX ? TEXT("X") : TEXT("Y")));
		}
		if (Max.Z - Min.Z > 50.0)
		{
			OutWarnings.Add(FString::Printf(
				TEXT("calque '%s' : %.0f cm d'ecart d'altitude ; les charges sont ramenees a l'altitude maximale"),
				*LayerName, Max.Z - Min.Z));
		}

		// Charges agregees au centimetre : deux appareils au meme point forment une charge
		// ponctuelle plus severe, et le solveur n'a pas besoin de doublons.
		TMap<int32, FScenoLoad> LoadsByPosition;
		for (const FScenoFixture& Fixture : *Group)
		{
			const FScenoFixtureTypeRow* Type = Types.Find(Fixture.TypeId);
			const double PositionM = (bAlongX ? Fixture.Location.X - Min.X : Fixture.Location.Y - Min.Y) / 100.0;
			const int32 Key = FMath::RoundToInt(PositionM * 100.0);
			if (FScenoLoad* Existing = LoadsByPosition.Find(Key))
			{
				Existing->MassKg += Type->WeightKg;
				Existing->Name = FString::Printf(TEXT("%s + %s"), *Existing->Name, *Type->Name);
			}
			else
			{
				FScenoLoad Load;
				Load.Id = Fixture.Id;
				Load.Name = Type->Name.IsEmpty() ? Fixture.Id.Left(8) : Type->Name;
				Load.MassKg = Type->WeightKg;
				Load.PositionM = PositionM;
				Load.Category = Settings.Category;
				LoadsByPosition.Add(Key, MoveTemp(Load));
			}
		}

		FScenoTrussSpan Span;
		Span.Id = FString::Printf(TEXT("span.%s"), *ShortIdentifier(LayerId));
		Span.SectionId = Section.Id;
		Span.LengthM = LengthM;
		Span.SelfWeightKgPerM = Section.SelfWeightKgPerM;
		Span.MaxUniformLoadKgPerM = Settings.TrussUniformCapacityKgPerM;
		Span.MaxPointLoadKg = Settings.TrussPointCapacityKg;
		Span.Category = Settings.Category;
		LoadsByPosition.GenerateValueArray(Span.Loads);
		Span.Loads.Sort([](const FScenoLoad& A, const FScenoLoad& B)
		{
			return A.PositionM < B.PositionM;
		});

		const double CenterX = (Min.X + Max.X) * 0.5;
		const double CenterY = (Min.Y + Max.Y) * 0.5;
		const FVector HoistA = bAlongX
			? FVector(Min.X, CenterY, Max.Z) : FVector(CenterX, Min.Y, Max.Z);
		const FVector HoistB = bAlongX
			? FVector(Max.X, CenterY, Max.Z) : FVector(CenterX, Max.Y, Max.Z);

		FScenoHoistPoint PointA;
		PointA.Id = FString::Printf(TEXT("hoist.%s.A"), *ShortIdentifier(LayerId));
		PointA.Name = FString::Printf(TEXT("Palan A - %s"), *LayerName);
		PointA.Position = HoistA;
		PointA.CapacityKg = Settings.HoistCapacityKg;
		PointA.Category = Settings.Category;

		FScenoHoistPoint PointB;
		PointB.Id = FString::Printf(TEXT("hoist.%s.B"), *ShortIdentifier(LayerId));
		PointB.Name = FString::Printf(TEXT("Palan B - %s"), *LayerName);
		PointB.Position = HoistB;
		PointB.CapacityKg = Settings.HoistCapacityKg;
		PointB.Category = Settings.Category;

		Span.HoistAId = PointA.Id;
		Span.HoistBId = PointB.Id;
		OutStructure.Spans.Add(MoveTemp(Span));
		OutStructure.Hoists.Add(MoveTemp(PointA));
		OutStructure.Hoists.Add(MoveTemp(PointB));
	}

	if (OutStructure.Spans.Num() == 0)
	{
		OutError = TEXT("aucun pont calculable : verifier les calques, les positions et les poids");
		if (OutWarnings.Num() > 0)
		{
			OutError += FString::Printf(TEXT(" (%s)"), *FString::Join(OutWarnings, TEXT(" ; ")));
		}
		return false;
	}

	return true;
}
