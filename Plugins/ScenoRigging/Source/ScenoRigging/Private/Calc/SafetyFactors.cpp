// Copyright Epic Games, Inc. All Rights Reserved.

#include "Calc/SafetyFactors.h"

namespace
{
	/** Tolerance de comparaison : un coefficient pile au minimum reste valide. */
	constexpr double FactorTolerance = 1e-9;
}

double ScenoSafetyFactors::MinimumFor(EScenoRiggingCategory Category)
{
	switch (Category)
	{
	case EScenoRiggingCategory::AerialPublic:
		return 8.0;
	case EScenoRiggingCategory::AerialTechnical:
		return 5.0;
	case EScenoRiggingCategory::Ground:
		return 3.0;
	case EScenoRiggingCategory::Sling:
		return 7.0;
	}
	return 0.0;
}

double ScenoSafetyFactors::WarningThresholdFor(EScenoRiggingCategory Category)
{
	return MinimumFor(Category) * 1.25;
}

EScenoRiggingStatus ScenoSafetyFactors::Classify(double Factor, EScenoRiggingCategory Category)
{
	// Element non charge : pas de coefficient fini, donc pas d'alerte.
	if (Factor <= 0.0)
	{
		return EScenoRiggingStatus::Ok;
	}

	const double Minimum = MinimumFor(Category);
	if (Minimum <= 0.0)
	{
		return EScenoRiggingStatus::Unknown;
	}
	if (Factor + FactorTolerance < Minimum)
	{
		return EScenoRiggingStatus::Critical;
	}
	if (Factor + FactorTolerance < Minimum * 1.25)
	{
		return EScenoRiggingStatus::Warning;
	}
	return EScenoRiggingStatus::Ok;
}

FString ScenoSafetyFactors::CategoryLabel(EScenoRiggingCategory Category)
{
	switch (Category)
	{
	case EScenoRiggingCategory::AerialPublic:
		return TEXT("Charge aerienne au-dessus du public");
	case EScenoRiggingCategory::AerialTechnical:
		return TEXT("Charge aerienne technique");
	case EScenoRiggingCategory::Ground:
		return TEXT("Structure au sol");
	case EScenoRiggingCategory::Sling:
		return TEXT("Elingues et sangles");
	}
	return TEXT("Categorie inconnue");
}

FString ScenoSafetyFactors::StatusLabel(EScenoRiggingStatus Status)
{
	switch (Status)
	{
	case EScenoRiggingStatus::Ok:
		return TEXT("OK");
	case EScenoRiggingStatus::Warning:
		return TEXT("Vigilance");
	case EScenoRiggingStatus::Critical:
		return TEXT("Alerte");
	case EScenoRiggingStatus::Unknown:
	default:
		return TEXT("Non calcule");
	}
}

FLinearColor ScenoSafetyFactors::StatusColor(EScenoRiggingStatus Status)
{
	switch (Status)
	{
	case EScenoRiggingStatus::Ok:
		return FLinearColor(0.16f, 0.55f, 0.24f, 1.0f);
	case EScenoRiggingStatus::Warning:
		return FLinearColor(0.94f, 0.42f, 0.0f, 1.0f);
	case EScenoRiggingStatus::Critical:
		return FLinearColor(0.78f, 0.09f, 0.12f, 1.0f);
	case EScenoRiggingStatus::Unknown:
	default:
		return FLinearColor(0.5f, 0.5f, 0.5f, 1.0f);
	}
}
