// Copyright Epic Games, Inc. All Rights Reserved.

#include "Scene/ScenoCablingCsv.h"

#include "Repo/ScenoCableRepo.h"
#include "Repo/ScenoFixtureRepo.h"
#include "Repo/ScenoPowerRepo.h"
#include "Scene/ScenoCabling.h"
#include "Scene/ScenoPowerModel.h"

namespace
{
	FString CsvEscapeText(const FString& Value, TCHAR Separator)
	{
		if (!Value.Contains(FString(&Separator, 1)) && !Value.Contains(TEXT("\""))
			&& !Value.Contains(TEXT("\n")) && !Value.Contains(TEXT("\r")))
		{
			return Value;
		}
		FString Escaped = Value;
		Escaped.ReplaceInline(TEXT("\""), TEXT("\"\""));
		return TEXT("\"") + Escaped + TEXT("\"");
	}

	FString CsvRow(const TArray<FString>& Cells, TCHAR Separator)
	{
		FString Line;
		for (int32 Index = 0; Index < Cells.Num(); ++Index)
		{
			if (Index > 0)
			{
				Line.AppendChar(Separator);
			}
			Line += CsvEscapeText(Cells[Index], Separator);
		}
		return Line;
	}

	// Le format doit etre un litteral : d'ou ces trois cas, seuls utilises par le plan.
	FString CsvNumber(double Value, int32 Decimals = 2)
	{
		if (Decimals == 0)
		{
			return FString::Printf(TEXT("%.0f"), Value);
		}
		if (Decimals == 1)
		{
			return FString::Printf(TEXT("%.1f"), Value);
		}
		return FString::Printf(TEXT("%.2f"), Value);
	}
}

FString ScenoCablingCsv::Build(FScenoDatabase& Database, const FString& ProjectId, TCHAR Separator)
{
	FScenoPowerRepo Power(Database);
	FScenoFixtureRepo Fixtures(Database);
	FScenoCableRepo Cables(Database);

	TArray<FScenoCircuit> Circuits;
	Power.ListByProject(ProjectId, Circuits);

	TArray<FScenoFixture> AllFixtures;
	Fixtures.ListByProject(ProjectId, AllFixtures);

	// Puissance par type, lue une fois : 0 = inconnue, signalee dans la colonne Etat.
	TMap<FString, double> TypePower;
	for (const FScenoFixture& Fixture : AllFixtures)
	{
		if (TypePower.Contains(Fixture.TypeId))
		{
			continue;
		}
		double Watts = 0.0;
		Power.GetTypePower(Fixture.TypeId, Watts);
		TypePower.Add(Fixture.TypeId, Watts);
	}

	TArray<FString> Lines;
	Lines.Add(CsvRow({ TEXT("Circuits") }, Separator));
	Lines.Add(CsvRow({ TEXT("Nom"), TEXT("Phase"), TEXT("Disjoncteur (A)"), TEXT("Tension (V)"),
		TEXT("Cos phi"), TEXT("Fixtures"), TEXT("Watts"), TEXT("Amps"), TEXT("Charge"),
		TEXT("Etat") }, Separator));

	TArray<FScenoCircuitLoad> Loads;
	for (const FScenoCircuit& Circuit : Circuits)
	{
		TArray<FScenoPowerLoad> CircuitLoads;
		for (const FScenoFixture& Fixture : AllFixtures)
		{
			if (Fixture.CircuitId != Circuit.Id)
			{
				continue;
			}
			FScenoPowerLoad Load;
			Load.FixtureId = Fixture.Id;
			Load.Label = Fixture.DmxMode;
			const double* Watts = TypePower.Find(Fixture.TypeId);
			Load.Watts = Watts != nullptr ? *Watts : 0.0;
			CircuitLoads.Add(Load);
		}

		const FScenoCircuitLoad Load = ScenoPower::Evaluate(Circuit, CircuitLoads);
		Loads.Add(Load);

		FString Etat = ScenoPower::StatusToString(Load.Status);
		if (Load.UnratedFixtureIds.Num() > 0)
		{
			Etat += FString::Printf(TEXT(" (%d puissance inconnue)"), Load.UnratedFixtureIds.Num());
		}

		Lines.Add(CsvRow({
			Circuit.Name,
			Circuit.Phase,
			CsvNumber(Circuit.BreakerAmps, 1),
			CsvNumber(Circuit.Voltage, 0),
			CsvNumber(Circuit.CosPhi, 2),
			FString::FromInt(Load.FixtureCount),
			CsvNumber(Load.Watts, 0),
			CsvNumber(Load.Amps, 2),
			CsvNumber(Load.LoadRatio * 100.0, 1) + TEXT(" %"),
			Etat }, Separator));
	}

	const ScenoPower::FScenoPowerSummary Summary = ScenoPower::Summarize(Loads);
	Lines.Add(CsvRow({ TEXT("Total"), TEXT(""), TEXT(""), TEXT(""), TEXT(""),
		TEXT(""), CsvNumber(Summary.Watts, 0), TEXT(""), TEXT(""),
		FString::Printf(TEXT("%d circuit(s) en surcharge"), Summary.OverloadedCircuits) }, Separator));

	Lines.Add(TEXT(""));
	Lines.Add(CsvRow({ TEXT("Cables") }, Separator));
	Lines.Add(CsvRow({ TEXT("De"), TEXT("Vers"), TEXT("Connecteur"), TEXT("Longueur (m)"),
		TEXT("Notes") }, Separator));

	TArray<FScenoCable> ProjectCables;
	Cables.ListByProject(ProjectId, ProjectCables);
	for (const FScenoCable& Cable : ProjectCables)
	{
		Lines.Add(CsvRow({
			Cable.FromFixture, Cable.ToFixture, Cable.Connector,
			CsvNumber(Cable.LengthM, 2), Cable.Notes }, Separator));
	}

	Lines.Add(TEXT(""));
	Lines.Add(CsvRow({ TEXT("Chaines DMX") }, Separator));
	Lines.Add(CsvRow({ TEXT("Univers"), TEXT("Fixtures"), TEXT("Ordre"), TEXT("Etat") }, Separator));

	TArray<FScenoDmxChain> Chains;
	ScenoCabling::BuildDmxChains(ProjectCables, AllFixtures, Chains);
	for (int32 Index = 0; Index < Chains.Num(); ++Index)
	{
		const FScenoDmxChain& Chain = Chains[Index];
		FString Etat = Chain.bHasLoop ? TEXT("boucle") : TEXT("ok");
		if (Chain.bHasBreak)
		{
			Etat = Chain.BreakReason.IsEmpty() ? TEXT("coupee") : TEXT("coupee : ") + Chain.BreakReason;
		}
		if (Chain.bTooLong)
		{
			Etat += TEXT(" ; trop longue (>32)");
		}

		Lines.Add(CsvRow({
			FString::FromInt(Chain.Universe),
			FString::FromInt(Chain.Fixtures.Num()),
			FString::Join(Chain.Fixtures, TEXT(" -> ")),
			Etat }, Separator));
	}

	FString Content;
	for (const FString& Line : Lines)
	{
		Content += Line + TEXT("\r\n");
	}
	return Content;
}
