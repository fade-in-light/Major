// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Calc/ScenoStructuralModel.h"
#include "Calc/SafetyFactors.h"
#include "TrussSolver.generated.h"

/**
 * Solveur statique de travees isostatiques (etape 15).
 *
 * Hypothese v1 : poutre sur deux appuis simples, petites deformations, charges statiques
 * ponctuelles + poids propre reparti. Reactions et moments sont exacts (equilibre), la fleche est
 * integree analytiquement (superposition), pas de dynamique, pas d'hyperstatisme.
 *
 * Unites : kg (kgf) pour les efforts, m pour les portees, mm pour les fleches, MPa pour les
 * contraintes.
 */

/** Resultat du calcul d'une travee. */
USTRUCT()
struct SCENORIGGING_API FScenoSpanResult
{
	GENERATED_BODY()

	UPROPERTY()
	FString SpanId;

	UPROPERTY()
	double LengthM = 0.0;

	UPROPERTY()
	double PointLoadKg = 0.0;

	UPROPERTY()
	double SelfWeightKg = 0.0;

	UPROPERTY()
	double TotalLoadKg = 0.0;

	UPROPERTY()
	double ReactionAKg = 0.0;

	UPROPERTY()
	double ReactionBKg = 0.0;

	UPROPERTY()
	double MaxMomentKgM = 0.0;

	UPROPERTY()
	double MaxMomentPositionM = 0.0;

	UPROPERTY()
	double MaxDeflectionMm = 0.0;

	UPROPERTY()
	double MaxDeflectionPositionM = 0.0;

	UPROPERTY()
	double MaxStressMPa = 0.0;

	/** Ratios de chaque critere (1 = limite atteinte). */
	UPROPERTY()
	double StressRatio = 0.0;

	/** Fleche rapportee a la limite de service L/n (1 = limite atteinte). */
	UPROPERTY()
	double DeflectionRatio = 0.0;

	UPROPERTY()
	double UniformLoadRatio = 0.0;

	UPROPERTY()
	double PointLoadRatio = 0.0;

	/**
	 * Plus mauvais ratio de capacite (contrainte, charge repartie, charge ponctuelle).
	 * La fleche (DeflectionRatio) est un critere de service, hors coefficient de securite.
	 */
	UPROPERTY()
	double Utilization = 0.0;

	/** capacite / charge reelle = 1 / Utilization (0 = travee non chargee). */
	UPROPERTY()
	double SafetyFactor = 0.0;

	UPROPERTY()
	EScenoRiggingStatus Status = EScenoRiggingStatus::Unknown;
};

/** Resultat du calcul d'un point de levage. */
USTRUCT()
struct SCENORIGGING_API FScenoHoistResult
{
	GENERATED_BODY()

	UPROPERTY()
	FString HoistId;

	UPROPERTY()
	FString Name;

	UPROPERTY()
	double LoadKg = 0.0;

	UPROPERTY()
	double CapacityKg = 0.0;

	/** Capacite - charge (kg) ; negatif = surcharge. */
	UPROPERTY()
	double MarginKg = 0.0;

	UPROPERTY()
	double SafetyFactor = 0.0;

	UPROPERTY()
	EScenoRiggingCategory Category = EScenoRiggingCategory::AerialTechnical;

	UPROPERTY()
	EScenoRiggingStatus Status = EScenoRiggingStatus::Unknown;
};

/** Alerte de calcul, avec les valeurs qui l'ont declenchee. */
USTRUCT()
struct SCENORIGGING_API FScenoRiggingAlert
{
	GENERATED_BODY()

	UPROPERTY()
	EScenoRiggingStatus Severity = EScenoRiggingStatus::Warning;

	/** Code stable : TRUSS_STRESS, TRUSS_DEFLECTION, TRUSS_UNIFORM, TRUSS_POINT, HOIST_OVERLOAD, HOIST_MARGIN. */
	UPROPERTY()
	FString Code;

	UPROPERTY()
	FString TargetId;

	UPROPERTY()
	FString Message;

	UPROPERTY()
	double SafetyFactor = 0.0;

	UPROPERTY()
	double RequiredFactor = 0.0;
};

/** Resultat complet d'une structure. */
USTRUCT()
struct SCENORIGGING_API FScenoStructureResult
{
	GENERATED_BODY()

	UPROPERTY()
	FString StructureName;

	UPROPERTY()
	TArray<FScenoSpanResult> Spans;

	UPROPERTY()
	TArray<FScenoHoistResult> Hoists;

	UPROPERTY()
	TArray<FScenoRiggingAlert> Alerts;

	UPROPERTY()
	double MaxUtilization = 0.0;

	UPROPERTY()
	double TotalLoadKg = 0.0;

	UPROPERTY()
	int32 NumCritical = 0;

	UPROPERTY()
	int32 NumWarnings = 0;

	/** Au moins une alerte rouge : la structure ne doit pas etre exploitee en l'etat. */
	bool HasCriticalAlerts() const { return NumCritical > 0; }

	const FScenoSpanResult* FindSpan(const FString& SpanId) const
	{
		return Spans.FindByPredicate([&SpanId](const FScenoSpanResult& Span) { return Span.SpanId == SpanId; });
	}

	const FScenoHoistResult* FindHoist(const FString& HoistId) const
	{
		return Hoists.FindByPredicate([&HoistId](const FScenoHoistResult& Hoist) { return Hoist.HoistId == HoistId; });
	}
};

namespace ScenoTrussSolver
{
	/**
	 * Calcule une travee isostatique.
	 * @return false si la portee, la section ou une charge est inutilisable (message explicite).
	 */
	SCENORIGGING_API bool SolveSpan(const FScenoTrussSpan& Span, const FScenoTrussSection& Section,
		FScenoSpanResult& OutResult, FString& OutError);

	/**
	 * Calcule la structure complete : travees, report des reactions sur les points de levage,
	 * coefficients de securite et alertes.
	 */
	SCENORIGGING_API bool Solve(const FScenoStructure& Structure, FScenoStructureResult& OutResult,
		FString& OutError);

	/**
	 * Fleche analytique (mm) a l'abscisse Xm d'une travee.
	 * Une travee isostatique ne depend que de ses charges : aucune reaction n'est necessaire.
	 */
	SCENORIGGING_API double DeflectionAtMm(const FScenoTrussSpan& Span, const FScenoTrussSection& Section,
		double Xm);

	/** Moment flechissant (kgf.m) a l'abscisse Xm. */
	SCENORIGGING_API double MomentAtKgM(const FScenoTrussSpan& Span, double ReactionAKg, double Xm);

	/** Contrainte (MPa) pour un moment donne (kgf.m) et un module de flexion (cm3). */
	SCENORIGGING_API double StressMPa(double MomentKgM, double SectionModulusCm3);
}
