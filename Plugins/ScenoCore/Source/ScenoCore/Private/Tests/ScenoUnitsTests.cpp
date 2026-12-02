// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "ScenoUnits.h"

/**
 * Critere d'acceptation de l'etape E02 : FromUe(ToUe(3.5 m)) == 3.5 a 1e-6,
 * et l'aller-retour tient pour toute valeur metier, y compris negatives,
 * nulles, millimetriques et grandes.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoUnitsRoundTripTest,
	"Sceno.Units.RoundTrip",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoUnitsRoundTripTest::RunTest(const FString& Parameters)
{
	// Critere explicite de E02.
	{
		const double Meters = 3.5;
		const double UnrealCm = ScenoUnits::ToUe(Meters);
		const double Back = ScenoUnits::FromUe(UnrealCm);
		TestTrue(TEXT("3.5 m -> 350 cm"), FMath::IsNearlyEqual(UnrealCm, 350.0, 1e-9));
		TestTrue(TEXT("aller-retour 3.5 m a 1e-6"), FMath::IsNearlyEqual(Back, 3.5, 1e-6));
	}

	// L'aller-retour tient sur toute la plage metier (0 a 1 km).
	const double Samples[] = { 0.0, 0.001, 1.0, 3.5, -12.75, 0.5, 1234.5, 1.0e6 };
	for (const double Meters : Samples)
	{
		const double Back = ScenoUnits::FromUe(ScenoUnits::ToUe(Meters));
		TestTrue(
			FString::Printf(TEXT("aller-retour %.6f m"), Meters),
			FMath::IsNearlyEqual(Back, Meters, 1e-6));
	}

	// Facteurs figes : le jour ou quelqu'un les change, le test tombe.
	TestTrue(TEXT("centimetres par metre = 100"), FMath::IsNearlyEqual(ScenoUnits::CentiPerMeter, 100.0));
	TestTrue(TEXT("millimetres par metre = 1000"), FMath::IsNearlyEqual(ScenoUnits::MilliPerMeter, 1000.0));
	TestTrue(TEXT("millimetres par centimetre = 10"), FMath::IsNearlyEqual(ScenoUnits::MilliPerCenti, 10.0));

	// Signe conserve dans les deux sens (une scene descend sous l'origine).
	TestTrue(TEXT("signe negatif metre -> cm"), ScenoUnits::ToUe(-2.5) < 0.0);
	TestTrue(TEXT("signe negatif cm -> m"), ScenoUnits::FromUe(-250.0) < 0.0);

	return true;
}

/** Conversions de vecteurs et de millimetres, et neutralite des angles. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoUnitsVectorTest,
	"Sceno.Units.Vectors",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoUnitsVectorTest::RunTest(const FString& Parameters)
{
	// Position metier (1, 2, -3) metres -> (100, 200, -300) cm dans Unreal.
	const FVector Meters(1.0, 2.0, -3.0);
	const FVector UnrealCm = ScenoUnits::VectorToUe(Meters);
	TestTrue(TEXT("X converti"), FMath::IsNearlyEqual(UnrealCm.X, 100.0, 1e-9));
	TestTrue(TEXT("Y converti"), FMath::IsNearlyEqual(UnrealCm.Y, 200.0, 1e-9));
	TestTrue(TEXT("Z converti"), FMath::IsNearlyEqual(UnrealCm.Z, -300.0, 1e-9));

	const FVector Back = ScenoUnits::VectorFromUe(UnrealCm);
	TestTrue(TEXT("vecteur aller-retour"), Back.Equals(Meters, 1e-6));

	// Deux dimensions : plans de feuille (etape E13).
	const FVector2D Meters2D(0.25, -1.5);
	const FVector2D Unreal2D = ScenoUnits::Vector2DToUe(Meters2D);
	TestTrue(TEXT("2D aller-retour"), ScenoUnits::Vector2DFromUe(Unreal2D).Equals(Meters2D, 1e-6));

	// Millimetres : 1 m = 1000 mm = 100 cm, 10 mm = 1 cm.
	TestTrue(TEXT("1 m -> 1000 mm"), FMath::IsNearlyEqual(ScenoUnits::MetersToMilli(1.0), 1000.0, 1e-9));
	TestTrue(TEXT("1000 mm -> 1 m"), FMath::IsNearlyEqual(ScenoUnits::MilliToMeters(1000.0), 1.0, 1e-9));
	TestTrue(TEXT("10 mm -> 1 cm Unreal"), FMath::IsNearlyEqual(ScenoUnits::MilliToUe(10.0), 1.0, 1e-9));

	// Les angles sont en degres des deux cotes : la conversion est l'identite.
	const FRotator Degrees(15.0, -90.0, 180.0);
	TestTrue(TEXT("rotation aller"), ScenoUnits::RotationToUe(Degrees).Equals(Degrees, 1e-9));
	TestTrue(TEXT("rotation retour"), ScenoUnits::RotationFromUe(Degrees).Equals(Degrees, 1e-9));

	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
