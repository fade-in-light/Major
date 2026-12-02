// Copyright Epic Games, Inc. All Rights Reserved.

#include "Modules/ModuleManager.h"
#include "Logging/LogMacros.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "Misc/PackageName.h"
#include "Misc/Paths.h"

#include "MaterialDomain.h"
#include "Materials/Material.h"
#include "Materials/MaterialInterface.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionMultiply.h"

#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Components/StaticMeshComponent.h"
#include "Editor.h"

#include "UScenoShaderExampleExtension.h"
#include "FScenoShaderRegistry.h"

#include "Framework/Docking/TabManager.h"
#include "Widgets/Docking/SDockTab.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Input/SSlider.h"
#include "Widgets/Text/STextBlock.h"

DEFINE_LOG_CATEGORY_STATIC(LogScenoShaderExample, Log, All);

static const FName ScenoShaderExampleTabName(TEXT("ScenoShaderExample"));
static const TCHAR* ReactiveMaterialPackage = TEXT("/Game/Materials/M_ScenoReactiveDemo");
static const TCHAR* ReactiveMaterialObject = TEXT("/Game/Materials/M_ScenoReactiveDemo.M_ScenoReactiveDemo");

namespace
{
	/** Cree (si besoin) un materiau Unlit Emissive = ReactionColor * ReactionIntensity. */
	UMaterialInterface* EnsureReactiveMaterial()
	{
		if (UMaterialInterface* Existing = LoadObject<UMaterialInterface>(nullptr, ReactiveMaterialObject))
		{
			return Existing;
		}

		UPackage* Package = CreatePackage(ReactiveMaterialPackage);
		Package->FullyLoad();

		UMaterial* Mat = NewObject<UMaterial>(Package, TEXT("M_ScenoReactiveDemo"),
			RF_Public | RF_Standalone | RF_Transactional);
		Mat->MaterialDomain = MD_Surface;
		Mat->BlendMode = BLEND_Opaque;
		Mat->SetShadingModel(MSM_Unlit);

		UMaterialExpressionVectorParameter* ColorParam = NewObject<UMaterialExpressionVectorParameter>(Mat);
		ColorParam->ParameterName = TEXT("ReactionColor");
		ColorParam->DefaultValue = FLinearColor(0.05f, 0.55f, 1.0f, 1.0f);
		ColorParam->MaterialExpressionEditorX = -420;
		ColorParam->MaterialExpressionEditorY = -60;
		Mat->GetExpressionCollection().AddExpression(ColorParam);

		UMaterialExpressionScalarParameter* IntensityParam = NewObject<UMaterialExpressionScalarParameter>(Mat);
		IntensityParam->ParameterName = TEXT("ReactionIntensity");
		IntensityParam->DefaultValue = 0.5f;
		IntensityParam->MaterialExpressionEditorX = -420;
		IntensityParam->MaterialExpressionEditorY = 80;
		Mat->GetExpressionCollection().AddExpression(IntensityParam);

		UMaterialExpressionMultiply* Multiply = NewObject<UMaterialExpressionMultiply>(Mat);
		Multiply->A.Expression = ColorParam;
		Multiply->B.Expression = IntensityParam;
		Multiply->MaterialExpressionEditorX = -160;
		Multiply->MaterialExpressionEditorY = 0;
		Mat->GetExpressionCollection().AddExpression(Multiply);

		Mat->GetEditorOnlyData()->EmissiveColor.Expression = Multiply;
		Mat->PostEditChange();

		const FString Filename = FPackageName::LongPackageNameToFilename(
			ReactiveMaterialPackage, FPackageName::GetAssetPackageExtension());
		FSavePackageArgs SaveArgs;
		SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
		SaveArgs.SaveFlags = SAVE_NoError;
		UPackage::SavePackage(Package, Mat, *Filename, SaveArgs);

		UE_LOG(LogScenoShaderExample, Log, TEXT("[ScenoShaderExample] Materiau M_ScenoReactiveDemo cree."));
		return Mat;
	}
}

class FScenoShaderExampleModule : public IModuleInterface
{
public:
	static FScenoShaderExampleModule* Instance;
	virtual void StartupModule() override
	{
		Instance = this;
		Extension = MakeUnique<TStrongObjectPtr<UScenoShaderExampleExtension>>(
			NewObject<UScenoShaderExampleExtension>(GetTransientPackage()));

		if (FScenoShaderRegistry::Get().RegisterExtension(Extension->Get()))
		{
			UE_LOG(LogScenoShaderExample, Log, TEXT("[ScenoShaderExample] Extension '%s' enregistree."),
				*Extension->Get()->GetShaderId().ToString());
		}

		if (UMaterialInterface* Reactive = EnsureReactiveMaterial())
		{
			BaseMaterial = Reactive;
			Extension->Get()->RegisterMaterial(Reactive);
			UE_LOG(LogScenoShaderExample, Log, TEXT("[ScenoShaderExample] Materiau reactif enregistre."));
		}

		FGlobalTabmanager::Get()->RegisterNomadTabSpawner(
			ScenoShaderExampleTabName,
			FOnSpawnTab::CreateRaw(this, &FScenoShaderExampleModule::SpawnTab))
			.SetDisplayName(FText::FromString(TEXT("Sceno Shader Example")))
			.SetMenuType(ETabSpawnerMenuType::Enabled);
	}

	virtual void ShutdownModule() override
	{
		FGlobalTabmanager::Get()->UnregisterNomadTabSpawner(ScenoShaderExampleTabName);
		// L'UObject peut deja etre detruit (GC avant ShutdownModule) : rappeler
		// l'interface ici provoquerait un appel de fonction virtuelle pure.
		FScenoShaderRegistry::Get().Reset();
		Extension.Reset();
		DemoActor.Reset();
		BeamMID = nullptr;
		Instance = nullptr;
	}

private:
	TUniquePtr<TStrongObjectPtr<UScenoShaderExampleExtension>> Extension;
	TWeakObjectPtr<UMaterialInterface> BaseMaterial;
	TWeakObjectPtr<AActor> DemoActor;

	/** MID effectivement utilise par la sphere de demo (cible du slider). */
	UMaterialInstanceDynamic* BeamMID = nullptr;

	/** Cree une sphere de demo (objet transient, non sauvegarde) avec le MID. */
	void EnsureDemoActor()
	{
		if (DemoActor.IsValid() || BeamMID != nullptr)
		{
			return;
		}
		if (!GEditor || BaseMaterial.Get() == nullptr)
		{
			return;
		}
		UWorld* World = GEditor->GetEditorWorldContext().World();
		if (World == nullptr)
		{
			return;
		}

		FActorSpawnParameters Params;
		Params.ObjectFlags = RF_Transient;
		Params.Name = TEXT("ScenoReactiveDemoActor");
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

		AStaticMeshActor* Actor = World->SpawnActor<AStaticMeshActor>(
			FVector(0.f, 0.f, 150.f), FRotator::ZeroRotator, Params);
		if (Actor == nullptr)
		{
			return;
		}
		Actor->SetActorLabel(TEXT("ScenoReactiveDemo"));

		UStaticMeshComponent* MeshComp = Actor->GetStaticMeshComponent();
		if (UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")))
		{
			MeshComp->SetStaticMesh(Sphere);
			MeshComp->SetWorldScale3D(FVector(2.f));
		}

		BeamMID = UMaterialInstanceDynamic::Create(BaseMaterial.Get(), Actor);
		BeamMID->SetScalarParameterValue(TEXT("ReactionIntensity"), ReactionIntensity);
		MeshComp->SetMaterial(0, BeamMID);

		DemoActor = Actor;
		UE_LOG(LogScenoShaderExample, Log, TEXT("[ScenoShaderExample] Sphere de demo creee."));
	}

	TSharedRef<SDockTab> SpawnTab(const FSpawnTabArgs& Args)
	{
		EnsureDemoActor();

		return SNew(SDockTab)
			.TabRole(ETabRole::NomadTab)
			[
				SNew(SBox)
				.Padding(12.f)
				[
					SNew(SVerticalBox)
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 8.f)
					[
						SNew(STextBlock)
						.Text(FText::FromString(TEXT("ReactionIntensity (M_ScenoReactiveDemo)")))
					]
					+ SVerticalBox::Slot().AutoHeight()
					[
						SNew(SSlider)
						.Value(ReactionIntensity)
						.OnValueChanged_Lambda([](float NewValue)
						{
							SetReactionIntensity(NewValue);
						})
					]
					+ SVerticalBox::Slot().AutoHeight().Padding(0.f, 8.f, 0.f, 0.f)
					[
						SNew(STextBlock)
						.Text_Lambda([] { return FText::AsNumber(ReactionIntensity); })
					]
				]
			];
	}

	/** Ecrit la valeur dans le MID (variation visible) et sur le materiau de base. */
	static void SetReactionIntensity(float NewValue)
	{
		ReactionIntensity = FMath::Clamp(NewValue, 0.f, 1.f);
		if (Instance != nullptr)
		{
			Instance->EnsureDemoActor();
			if (Instance->BeamMID != nullptr)
			{
				Instance->BeamMID->SetScalarParameterValue(TEXT("ReactionIntensity"), ReactionIntensity);
			}
		}
	}

	static float ReactionIntensity;
};

float FScenoShaderExampleModule::ReactionIntensity = 0.5f;
FScenoShaderExampleModule* FScenoShaderExampleModule::Instance = nullptr;

IMPLEMENT_MODULE(FScenoShaderExampleModule, ScenoShaderExample)
