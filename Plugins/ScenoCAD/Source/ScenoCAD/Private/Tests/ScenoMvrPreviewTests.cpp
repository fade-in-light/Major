// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "MVR/ScenoMvrPreview.h"
#include "Misc/Paths.h"

namespace
{
	FString MvrPath(const TCHAR* FileName)
	{
		return FPaths::ConvertRelativePathToFull(
			FPaths::ProjectPluginsDir() / TEXT("ScenoCAD/TestData/MVR") / FileName);
	}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoMvrPreviewTest,
	"Sceno.Mvr.Preview",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoMvrPreviewTest::RunTest(const FString& Parameters)
{
	// Small.mvr : deux fixtures, dont une spec inconnue si la bibliotheque est vide.
	const FScenoMvrPreview Small = ScenoMvrPreview::Analyze(MvrPath(TEXT("Small.mvr")), TArray<FString>());
	TestTrue(TEXT("Small.mvr lisible"), Small.bSucceeded);
	TestEqual(TEXT("deux fixtures"), Small.Fixtures, 2);
	TestEqual(TEXT("un calque"), Small.Layers, 1);
	TestEqual(TEXT("un univers"), Small.Universes.Num(), 1);
	TestTrue(TEXT("des specs sont listees"), Small.Specs.Num() >= 1);
	TestEqual(TEXT("aucune spec connue sans bibliotheque"), Small.UnknownSpecCount(), Small.Specs.Num());
	TestTrue(TEXT("le resume annonce les fixtures"), Small.Summary().Contains(TEXT("2 fixtures")));

	// Festival grandMA3 : l'export reel des tests d'import.
	const FScenoMvrPreview Festival = ScenoMvrPreview::Analyze(
		MvrPath(TEXT("FestivalGrandMA3.mvr")), TArray<FString>());
	TestTrue(TEXT("Festival lisible"), Festival.bSucceeded);
	TestEqual(TEXT("146 fixtures"), Festival.Fixtures, 146);
	TestEqual(TEXT("25 calques"), Festival.Layers, 25);
	TestEqual(TEXT("8 specs"), Festival.Specs.Num(), 8);
	TestTrue(TEXT("plusieurs univers"), Festival.Universes.Num() > 1);
	TestEqual(TEXT("pas d'adresse en double"), Festival.DuplicateAddresses, 0);
	TestTrue(TEXT("lecture rapide"), Festival.ParseMs < 5000.0);

	// Une bibliotheque qui connait un spec le reconnait.
	const FString KnownSpec = Festival.Specs[0].Spec;
	const FScenoMvrPreview Known = ScenoMvrPreview::Analyze(
		MvrPath(TEXT("FestivalGrandMA3.mvr")), { KnownSpec });
	const FScenoMvrPreviewSpec* Match = Known.Specs.FindByPredicate(
		[&KnownSpec](const FScenoMvrPreviewSpec& Candidate) { return Candidate.Spec == KnownSpec; });
	TestNotNull(TEXT("spec retrouvee"), Match);
	if (Match != nullptr)
	{
		TestTrue(TEXT("spec marquee connue"), Match->bKnown);
	}
	TestEqual(TEXT("sept specs restent inconnues"), Known.UnknownSpecCount(), 7);

	// Fichier absent : erreur, pas de plantage.
	const FScenoMvrPreview Missing = ScenoMvrPreview::Analyze(MvrPath(TEXT("absent.mvr")), TArray<FString>());
	TestFalse(TEXT("fichier absent refuse"), Missing.bSucceeded);
	TestTrue(TEXT("l'erreur est expliquee"), Missing.Summary().Contains(TEXT("Lecture impossible")));
	TestEqual(TEXT("aucune fixture comptee"), Missing.Fixtures, 0);

	return true;
}

#endif
