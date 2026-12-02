// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Repo/ScenoDataTypes.h"

/** Etat d'un circuit : sous la marge, au-dela, ou disjoncte. */
enum class EScenoCircuitStatus : uint8
{
	Empty,
	Ok,
	Warning,
	Overload
};

/** Ce qu'une fixture consomme : sa puissance declaree, 0 si le type n'en a pas. */
struct SCENODATA_API FScenoPowerLoad
{
	FString FixtureId;
	FString Label;
	double Watts = 0.0;
};

/** Charge calculee d'un circuit. */
struct SCENODATA_API FScenoCircuitLoad
{
	FString CircuitId;
	FString Name;
	FString Phase;
	double Voltage = 230.0;
	double BreakerAmps = 16.0;
	double CosPhi = 0.95;
	int32 FixtureCount = 0;
	/** Puissance des seules fixtures dont le type declare une puissance. */
	double Watts = 0.0;
	double Amps = 0.0;
	/** Amps / BreakerAmps : > 1 = disjonction, > MargeAlerte = avertissement. */
	double LoadRatio = 0.0;
	EScenoCircuitStatus Status = EScenoCircuitStatus::Empty;
	/** Fixtures dont le type ne declare aucune puissance : leur consommation est sous-estimee. */
	TArray<FString> UnratedFixtureIds;
};

namespace ScenoPower
{
	/** Tension de reference europeenne (monophase 230 V). */
	constexpr double DefaultVoltage = 230.0;
	constexpr double DefaultCosPhi = 0.95;
	/** Regle de tournee : on ne charge pas un disjoncteur a plus de 80 %. */
	constexpr double WarningRatio = 0.8;
	/** Seuil de disjonction (P = U·I·cosφ, donc I = P / (U·cosφ)). */
	constexpr double OverloadRatio = 1.0;

	/** Courant efficace d'une charge resistive/inductive monophase. */
	SCENODATA_API double AmpsFromWatts(double Watts, double Voltage, double CosPhi);
	/** Puissance appelee par un courant donne (inverse de la formule precedente). */
	SCENODATA_API double WattsFromAmps(double Amps, double Voltage, double CosPhi);
	/** Charge maximale recommandee avant alerte, en watts. */
	SCENODATA_API double RecommendedWatts(double Voltage, double BreakerAmps, double CosPhi);

	SCENODATA_API FScenoCircuitLoad Evaluate(const FScenoCircuit& Circuit,
		const TArray<FScenoPowerLoad>& Loads);

	/** Charge agregee de plusieurs circuits (total d'un tableau). */
	struct SCENODATA_API FScenoPowerSummary
	{
		int32 CircuitCount = 0;
		int32 OverloadedCircuits = 0;
		double Watts = 0.0;
		double MaxLoadRatio = 0.0;
		TArray<FString> OverloadedCircuitNames;
	};

	SCENODATA_API FScenoPowerSummary Summarize(const TArray<FScenoCircuitLoad>& Loads);

	SCENODATA_API const TCHAR* StatusToString(EScenoCircuitStatus Status);
}
