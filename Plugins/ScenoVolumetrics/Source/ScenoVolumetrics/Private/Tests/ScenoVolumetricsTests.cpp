// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "ScenoHazeTypes.h"
#include "UScenoHazeComponent.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoHazeSettingsSanitizeTest,
	"Sceno.Volumetrics.HazeSettings.Sanitize",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoHazeSettingsSanitizeTest::RunTest(const FString& Parameters)
{
	FScenoHazeSettings Settings;
	Settings.Density = 4.f;
	Settings.Turbulence = -2.f;
	Settings.Anisotropy = 9.f;
	Settings.PocketCount = 99999;
	Settings.Sanitize();

	TestEqual(TEXT("Densite bornee"), Settings.Density, 1.f);
	TestEqual(TEXT("Turbulence bornee"), Settings.Turbulence, 0.f);
	TestTrue(TEXT("Anisotropie bornee"), Settings.Anisotropy <= 0.99f);
	TestEqual(TEXT("Pockets bornes"), Settings.PocketCount, 2000);

	Settings.Density = -1.f;
	Settings.Sanitize();
	TestEqual(TEXT("Densite plancher"), Settings.Density, 0.f);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoHazeOpacityScaleTest,
	"Sceno.Volumetrics.HazeComponent.OpacityScale",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoHazeOpacityScaleTest::RunTest(const FString& Parameters)
{
	UScenoHazeComponent* Component = NewObject<UScenoHazeComponent>(GetTransientPackage());
	TestNotNull(TEXT("Composant cree"), Component);

	Component->Settings.Density = 0.f;
	const float Low = Component->GetBeamOpacityScale();
	Component->Settings.Density = 1.f;
	const float High = Component->GetBeamOpacityScale();

	TestTrue(TEXT("Opacite minimale"), FMath::IsNearlyEqual(Low, 0.15f, 0.001f));
	TestTrue(TEXT("Opacite maximale"), FMath::IsNearlyEqual(High, 1.f, 0.001f));
	TestTrue(TEXT("Transition continue"), High > Low);

	// Sans cible (fog/niagara), ApplySettings ne doit pas planter.
	Component->ApplySettings();
	TestTrue(TEXT("ApplySettings sans cible"), true);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
