// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "Repo/ScenoFixtureNaming.h"

namespace ScenoFixtureNamingTest
{
	/** Identifiant au format utilise par l'application : GUID avec tirets. */
	static const TCHAR* const SampleId = TEXT("3f2a1b0c-9f1e-4a2b-8c3d-0123456789ab");
	static const TCHAR* const OtherId = TEXT("aa11bb22-9f1e-4a2b-8c3d-0123456789ab");
}

/** Le label suit la convention et ne depend que du type et de l'identifiant. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoFixtureNamingLabelTest,
	"Sceno.FixtureNaming.Label",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoFixtureNamingLabelTest::RunTest(const FString& Parameters)
{
	using namespace ScenoFixtureNamingTest;

	const FString Label = ScenoFixtureNaming::MakeLabel(TEXT("moving-head"), SampleId);
	TestEqual(TEXT("label complet"), Label, FString(TEXT("Fixture_moving-head_3f2a1b0c")));
	TestTrue(TEXT("label conforme a la convention"), ScenoFixtureNaming::IsWellFormed(Label));

	// Le suffixe est identique au Id.Left(8) historique : les acteurs deja en scene
	// gardent leur label apres E02.
	TestEqual(TEXT("suffixe = Id.Left(8)"),
		ScenoFixtureNaming::IdSuffix(SampleId), FString(SampleId).Left(8));

	// Deux fixtures distinctes ne partagent pas le meme label.
	const FString OtherLabel = ScenoFixtureNaming::MakeLabel(TEXT("moving-head"), OtherId);
	TestFalse(TEXT("labels distincts pour deux identifiants"), Label == OtherLabel);

	// Stabilite : le meme couple (type, id) donne toujours le meme label, donc une
	// session rouverte retrouve l'acteur au lieu d'en creer un second.
	TestEqual(TEXT("label stable"),
		ScenoFixtureNaming::MakeLabel(TEXT("moving-head"), SampleId), Label);

	// Le type ne doit pas casser la structure du label.
	const FString Spaced = ScenoFixtureNaming::MakeLabel(TEXT("  moving head  "), SampleId);
	TestEqual(TEXT("espace devient tiret"), Spaced, FString(TEXT("Fixture_moving-head_3f2a1b0c")));
	TestEqual(TEXT("souligne du type remplace"),
		ScenoFixtureNaming::MakeLabel(TEXT("par_led"), SampleId),
		FString(TEXT("Fixture_par-led_3f2a1b0c")));

	return true;
}

/** Cas limites : identifiant court, absent ou illisible. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoFixtureNamingEdgeTest,
	"Sceno.FixtureNaming.EdgeCases",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoFixtureNamingEdgeTest::RunTest(const FString& Parameters)
{
	// Identifiant plus court que 8 caracteres : on garde tout, sans troncature vide.
	TestEqual(TEXT("identifiant court"),
		ScenoFixtureNaming::MakeLabel(TEXT("profile"), TEXT("abc")),
		FString(TEXT("Fixture_profile_abc")));

	// Identifiant vide ou sans caractere alphanumerique : repli explicite.
	TestEqual(TEXT("identifiant vide"),
		ScenoFixtureNaming::MakeLabel(TEXT("strobe"), FString()),
		FString(TEXT("Fixture_strobe_unknown")));
	TestEqual(TEXT("identifiant illisible"),
		ScenoFixtureNaming::IdSuffix(TEXT("%%%%")),
		FString(TEXT("unknown")));

	// Type absent : la fixture reste nommable.
	TestEqual(TEXT("type vide"),
		ScenoFixtureNaming::MakeLabel(FString(), TEXT("abc123")),
		FString(TEXT("Fixture_fixture_abc123")));

	// Tous les labels produits restent conformes.
	const TCHAR* Types[] = { TEXT("moving-head"), TEXT("par-led"), TEXT("profile"), TEXT("strobe"), TEXT("") };
	for (const TCHAR* Type : Types)
	{
		const FString Label = ScenoFixtureNaming::MakeLabel(Type, TEXT("0123456789abcdef"));
		TestTrue(
			FString::Printf(TEXT("label conforme pour le type '%s'"), Type),
			ScenoFixtureNaming::IsWellFormed(Label));
	}

	return true;
}

/** La garde de format refuse les labels construits a la main hors convention. */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoFixtureNamingGuardTest,
	"Sceno.FixtureNaming.WellFormed",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoFixtureNamingGuardTest::RunTest(const FString& Parameters)
{
	TestTrue(TEXT("label de reference"), ScenoFixtureNaming::IsWellFormed(TEXT("Fixture_moving-head_3f2a1b0c")));
	TestFalse(TEXT("prefixe absent"), ScenoFixtureNaming::IsWellFormed(TEXT("moving-head_3f2a1b0c")));
	TestFalse(TEXT("suffixe absent"), ScenoFixtureNaming::IsWellFormed(TEXT("Fixture_moving-head_")));
	TestFalse(TEXT("type absent"), ScenoFixtureNaming::IsWellFormed(TEXT("Fixture__3f2a1b0c")));
	TestFalse(TEXT("suffixe trop long"), ScenoFixtureNaming::IsWellFormed(TEXT("Fixture_type_0123456789")));
	TestFalse(TEXT("espace interdit dans le type"), ScenoFixtureNaming::IsWellFormed(TEXT("Fixture_moving head_3f2a1b0c")));
	TestFalse(TEXT("suffixe non alphanumerique"), ScenoFixtureNaming::IsWellFormed(TEXT("Fixture_type_3f2a-1b0c")));
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
