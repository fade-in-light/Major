// Copyright Epic Games, Inc. All Rights Reserved.

#include "Scene/ScenoPowerModel.h"

namespace ScenoPower
{

double AmpsFromWatts(double Watts, double Voltage, double CosPhi)
{
	// Tension ou cos phi absurdes (0, negatif) : courant nul plutot qu'une division infinie.
	if (Voltage <= 0.0 || CosPhi <= 0.0)
	{
		return 0.0;
	}
	return Watts / (Voltage * CosPhi);
}

double WattsFromAmps(double Amps, double Voltage, double CosPhi)
{
	if (Voltage <= 0.0 || CosPhi <= 0.0)
	{
		return 0.0;
	}
	return Amps * Voltage * CosPhi;
}

double RecommendedWatts(double Voltage, double BreakerAmps, double CosPhi)
{
	return WattsFromAmps(BreakerAmps * WarningRatio, Voltage, CosPhi);
}

FScenoCircuitLoad Evaluate(const FScenoCircuit& Circuit,
	const TArray<FScenoPowerLoad>& Loads)
{
	FScenoCircuitLoad Result;
	Result.CircuitId = Circuit.Id;
	Result.Name = Circuit.Name;
	Result.Phase = Circuit.Phase;
	Result.Voltage = Circuit.Voltage;
	Result.BreakerAmps = Circuit.BreakerAmps;
	Result.CosPhi = Circuit.CosPhi;

	for (const FScenoPowerLoad& Load : Loads)
	{
		++Result.FixtureCount;
		if (Load.Watts > 0.0)
		{
			Result.Watts += Load.Watts;
		}
		else
		{
			Result.UnratedFixtureIds.Add(Load.FixtureId);
		}
	}

	Result.Amps = AmpsFromWatts(Result.Watts, Result.Voltage, Result.CosPhi);
	Result.LoadRatio = Result.BreakerAmps > 0.0 ? Result.Amps / Result.BreakerAmps : 0.0;

	if (Result.FixtureCount == 0)
	{
		Result.Status = EScenoCircuitStatus::Empty;
	}
	else if (Result.LoadRatio > OverloadRatio)
	{
		Result.Status = EScenoCircuitStatus::Overload;
	}
	else if (Result.LoadRatio > WarningRatio)
	{
		Result.Status = EScenoCircuitStatus::Warning;
	}
	else
	{
		Result.Status = EScenoCircuitStatus::Ok;
	}

	return Result;
}

FScenoPowerSummary Summarize(const TArray<FScenoCircuitLoad>& Loads)
{
	FScenoPowerSummary Summary;
	Summary.CircuitCount = Loads.Num();

	for (const FScenoCircuitLoad& Load : Loads)
	{
		Summary.Watts += Load.Watts;
		Summary.MaxLoadRatio = FMath::Max(Summary.MaxLoadRatio, Load.LoadRatio);
		if (Load.Status == EScenoCircuitStatus::Overload)
		{
			++Summary.OverloadedCircuits;
			Summary.OverloadedCircuitNames.Add(Load.Name);
		}
	}
	return Summary;
}

const TCHAR* StatusToString(EScenoCircuitStatus Status)
{
	switch (Status)
	{
	case EScenoCircuitStatus::Ok: return TEXT("ok");
	case EScenoCircuitStatus::Warning: return TEXT("avertissement");
	case EScenoCircuitStatus::Overload: return TEXT("surcharge");
	case EScenoCircuitStatus::Empty: return TEXT("vide");
	}
	return TEXT("?");
}
} // namespace ScenoPower
