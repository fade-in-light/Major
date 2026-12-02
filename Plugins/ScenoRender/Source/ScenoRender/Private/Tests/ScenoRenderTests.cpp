// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Misc/AutomationTest.h"

#if WITH_DEV_AUTOMATION_TESTS

#include "IScenoShaderExtension.h"
#include "FScenoShaderRegistry.h"

namespace
{
	class FDummyShaderExtension : public IScenoShaderExtension
	{
	public:
		explicit FDummyShaderExtension(FName InId) : Id(InId) {}
		virtual FName GetShaderId() const override { return Id; }
		virtual FString GetShaderSourcePath() const override { return TEXT("/Plugin/Test/Private/Test.usf"); }
		virtual FName GetEntryPoint() const override { return TEXT("TestEntry"); }
		virtual bool RegisterMaterial(UMaterialInterface* Material) override { return Material != nullptr; }
	private:
		FName Id;
	};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoShaderRegistryTest,
	"Sceno.Render.ShaderRegistry.Lifecycle",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoShaderRegistryTest::RunTest(const FString& Parameters)
{
	FScenoShaderRegistry& Registry = FScenoShaderRegistry::Get();
	Registry.Reset();

	FDummyShaderExtension A(TEXT("Test.A"));
	FDummyShaderExtension B(TEXT("Test.B"));

	TestTrue(TEXT("A enregistre"), Registry.RegisterExtension(&A));
	TestTrue(TEXT("B enregistre"), Registry.RegisterExtension(&B));
	TestEqual(TEXT("2 extensions"), Registry.NumExtensions(), 2);
	TestTrue(TEXT("Recherche A"), Registry.FindExtension(TEXT("Test.A")) == &A);
	TestTrue(TEXT("Recherche inconnue"), Registry.FindExtension(TEXT("Missing")) == nullptr);

	Registry.UnregisterExtension(&A);
	TestEqual(TEXT("1 extension apres retrait"), Registry.NumExtensions(), 1);
	TestTrue(TEXT("A absent"), Registry.FindExtension(TEXT("Test.A")) == nullptr);

	// Identifiant vide refuse.
	FDummyShaderExtension Empty(NAME_None);
	TestFalse(TEXT("ID vide refuse"), Registry.RegisterExtension(&Empty));

	Registry.Reset();
	TestEqual(TEXT("Registre vide"), Registry.NumExtensions(), 0);
	return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FScenoShaderMaterialRegistryTest,
	"Sceno.Render.ShaderRegistry.Materials",
	EAutomationTestFlags_ApplicationContextMask | EAutomationTestFlags::ProductFilter)

bool FScenoShaderMaterialRegistryTest::RunTest(const FString& Parameters)
{
	FScenoShaderRegistry& Registry = FScenoShaderRegistry::Get();
	Registry.Reset();

	// Pas d'asset disponible en test headless : on valide le refus.
	TestFalse(TEXT("Materiau null refuse"), Registry.RegisterMaterial(TEXT("Test.Mat"), nullptr));
	TestFalse(TEXT("ID vide refuse"), Registry.RegisterMaterial(NAME_None, nullptr));
	TestTrue(TEXT("Materiau absent"), Registry.FindMaterial(TEXT("Test.Mat")) == nullptr);

	Registry.Reset();
	return true;
}

#endif // WITH_DEV_AUTOMATION_TESTS
