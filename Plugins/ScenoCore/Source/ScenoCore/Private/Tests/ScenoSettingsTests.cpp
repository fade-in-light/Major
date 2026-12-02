// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "HAL/FileManager.h"
#include "Misc/FileHelper.h"
#include "Misc/Paths.h"
#include "ScenoSettings.h"

namespace
{
	FString MakeSettingsTempDirectory(const TCHAR* Name)
	{
		const FString Directory = FPaths::ProjectSavedDir() / TEXT("ScenoData/Tests/Settings") /
			FString::Printf(TEXT("%s-%s"), Name, *FGuid::NewGuid().ToString(EGuidFormats::Digits));
		IFileManager::Get().MakeDirectory(*Directory, true);
		return FPaths::ConvertRelativePathToFull(Directory);
	}

	void CleanupSettingsTempDirectory(const FString& Directory)
	{
		IFileManager::Get().DeleteDirectory(*Directory, false, true);
	}
}

// ---------------------------------------------------------------------------
// Sceno.Settings.Persist — ecriture puis relecture dans une instance neuve.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoSettingsPersistTest, "Sceno.Settings.Persist",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoSettingsPersistTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeSettingsTempDirectory(TEXT("Persist"));
	const FString File = Directory / TEXT("Settings.json");

	FScenoSettings Settings;
	TestFalse(TEXT("instance non chargee au depart"), Settings.IsLoaded());
	TestEqual(TEXT("defauts en francais"), Settings.GetLanguage(), EScenoLanguage::French);
	TestEqual(TEXT("defauts en metres"), Settings.GetDisplayUnit(), EScenoDisplayUnit::Meters);
	TestEqual(TEXT("autosave actif par defaut"), Settings.IsAutoSaveEnabled(), true);

	FString Error;
	TestTrue(TEXT("chemin projets accepte"), Settings.SetProjectsDirectory(Directory / TEXT("Projets"), Error));
	TestTrue(TEXT("chemin gdtf accepte"), Settings.SetGdtfLibraryDirectory(Directory / TEXT("Gdtf"), Error));
	TestTrue(TEXT("chemin captures accepte"), Settings.SetCapturesDirectory(Directory / TEXT("Captures"), Error));
	TestTrue(TEXT("chemin exports accepte"), Settings.SetExportsDirectory(Directory / TEXT("Exports"), Error));
	Settings.SetLanguage(EScenoLanguage::English);
	Settings.SetDisplayUnit(EScenoDisplayUnit::Centimeters);
	Settings.SetRenderQuality(EScenoRenderQuality::Ultra);
	Settings.SetAutoSaveEnabled(false);
	TestTrue(TEXT("intervalle autosave accepte"), Settings.SetAutoSaveMinutes(12, Error));

	TestTrue(TEXT("ecriture reussie"), Settings.Save(File));
	TestTrue(TEXT("fichier present"), IFileManager::Get().FileExists(*File));

	FScenoSettings Loaded;
	TestTrue(TEXT("relecture reussie"), Loaded.Load(File));
	TestTrue(TEXT("instance marquee chargee"), Loaded.IsLoaded());
	TestEqual(TEXT("chemin projets conserve"), Loaded.GetProjectsDirectory(),
		FPaths::ConvertRelativePathToFull(Directory / TEXT("Projets")));
	TestEqual(TEXT("langue conservee"), Loaded.GetLanguage(), EScenoLanguage::English);
	TestEqual(TEXT("unite conservee"), Loaded.GetDisplayUnit(), EScenoDisplayUnit::Centimeters);
	TestEqual(TEXT("qualite conservee"), Loaded.GetRenderQuality(), EScenoRenderQuality::Ultra);
	TestEqual(TEXT("autosave conserve"), Loaded.IsAutoSaveEnabled(), false);
	TestEqual(TEXT("intervalle conserve"), Loaded.GetAutoSaveMinutes(), 12);

	TestTrue(TEXT("echelle cm"), FMath::IsNearlyEqual(FScenoSettings::GetUnitScale(EScenoDisplayUnit::Centimeters), 100.0));
	TestTrue(TEXT("echelle ft"), FMath::IsNearlyEqual(FScenoSettings::GetUnitScale(EScenoDisplayUnit::Feet), 3.280839895, 1e-6));

	CleanupSettingsTempDirectory(Directory);
	return true;
}

// ---------------------------------------------------------------------------
// Sceno.Settings.Validation — chemins refuses, valeurs bornees, fichier corrompu.
// ---------------------------------------------------------------------------
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoSettingsValidationTest, "Sceno.Settings.Validation",
	EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FScenoSettingsValidationTest::RunTest(const FString& Parameters)
{
	const FString Directory = MakeSettingsTempDirectory(TEXT("Validation"));

	FScenoSettings Settings;
	const FString Initial = Settings.GetProjectsDirectory();
	FString Error;

	TestFalse(TEXT("chemin vide refuse"), Settings.SetProjectsDirectory(TEXT("   "), Error));
	TestTrue(TEXT("refus explique"), !Error.IsEmpty());
	TestEqual(TEXT("valeur inchangee apres refus"), Settings.GetProjectsDirectory(), Initial);

	TestFalse(TEXT("chemin relatif refuse"), Settings.SetProjectsDirectory(TEXT("Projets/Ici"), Error));
	TestTrue(TEXT("refus relatif explique"), Error.Contains(TEXT("absolu")));
	TestEqual(TEXT("valeur toujours inchangee"), Settings.GetProjectsDirectory(), Initial);

	TestFalse(TEXT("caractere interdit refuse"), Settings.SetProjectsDirectory(FString(TEXT("C:/Temp/Pro\"jets")), Error));
	TestEqual(TEXT("valeur inchangee apres caractere interdit"), Settings.GetProjectsDirectory(), Initial);

	TestTrue(TEXT("chemin valide accepte"), Settings.SetProjectsDirectory(Directory, Error));
	TestEqual(TEXT("chemin valide applique"), Settings.GetProjectsDirectory(),
		FPaths::ConvertRelativePathToFull(Directory));

	TestFalse(TEXT("autosave 0 refuse"), Settings.SetAutoSaveMinutes(0, Error));
	TestFalse(TEXT("autosave 500 refuse"), Settings.SetAutoSaveMinutes(500, Error));
	TestEqual(TEXT("intervalle inchange apres refus"), Settings.GetAutoSaveMinutes(), 5);

	// Fichier corrompu : defauts conserves, pas de crash, pas de fichier modifie.
	const FString Broken = Directory / TEXT("Broken.json");
	FFileHelper::SaveStringToFile(TEXT("{ ceci n'est pas du json"), *Broken);
	FScenoSettings FromBroken;
	FromBroken.SetLanguage(EScenoLanguage::English);
	TestFalse(TEXT("fichier corrompu refuse"), FromBroken.Load(Broken));
	TestFalse(TEXT("instance non marquee chargee"), FromBroken.IsLoaded());

	// Fichier absent : retour false, defauts utilisables.
	FScenoSettings FromMissing;
	TestFalse(TEXT("fichier absent signale"), FromMissing.Load(Directory / TEXT("Absent.json")));
	TestFalse(TEXT("dossier par defaut vide"), FromMissing.GetProjectsDirectory().IsEmpty());

	// Champ inconnu et chemin invalide dans le fichier : ignores sans erreur.
	const FString Partial = Directory / TEXT("Partial.json");
	FFileHelper::SaveStringToFile(
		TEXT("{\"projects\":\"relatif/refuse\",\"language\":\"en\",\"inconnu\":42}"), *Partial);
	FScenoSettings FromPartial;
	TestTrue(TEXT("fichier partiel accepte"), FromPartial.Load(Partial));
	TestEqual(TEXT("langue lue"), FromPartial.GetLanguage(), EScenoLanguage::English);
	TestFalse(TEXT("chemin relatif du fichier ignore"), FromPartial.GetProjectsDirectory().Contains(TEXT("relatif")));

	// Reinitialisation.
	FScenoSettings Resettable;
	Resettable.SetLanguage(EScenoLanguage::English);
	Resettable.SetRenderQuality(EScenoRenderQuality::Low);
	Resettable.ResetToDefaults();
	TestEqual(TEXT("langue reinitialisee"), Resettable.GetLanguage(), EScenoLanguage::French);
	TestEqual(TEXT("qualite reinitialisee"), Resettable.GetRenderQuality(), EScenoRenderQuality::High);
	TestTrue(TEXT("resume lisible"), Resettable.Describe().Contains(TEXT("langue=fr")));

	CleanupSettingsTempDirectory(Directory);
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
