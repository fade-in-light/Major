// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "ScenoLogs.h"

#if WITH_EDITOR
#include "Misc/CommandLine.h"
#include "Misc/PackageName.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "Materials/Material.h"
#include "MaterialDomain.h"
#include "Materials/MaterialExpressionCustom.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "MaterialEditingLibrary.h"
#include "Factories/MaterialFactoryNew.h"
#include "HAL/PlatformMisc.h"

namespace
{
	const TCHAR* FalseColorMaterialPath = TEXT("/Game/Materials/M_ScenoFalseColor");
	const TCHAR* FalseColorShaderCode = TEXT(
		"float denom = log10(max(MaxLux, 10.0));\n"
		"float t = saturate(log10(max(Lux, 1.0)) / max(denom, 1.0));\n"
		"float3 c = t <= 0.5\n"
		"\t? lerp(float3(0.05, 0.10, 0.70), float3(0.10, 0.85, 0.15), t * 2.0)\n"
		"\t: lerp(float3(0.10, 0.85, 0.15), float3(0.90, 0.05, 0.05), (t - 0.5) * 2.0);\n"
		"return c;");

	UMaterial* EnsureFalseColorMaterial()
	{
		UPackage* Package = CreatePackage(FalseColorMaterialPath);
		if (Package == nullptr)
		{
			return nullptr;
		}

		UMaterial* Material = FindObject<UMaterial>(Package, TEXT("M_ScenoFalseColor"));
		if (Material == nullptr)
		{
			UMaterialFactoryNew* Factory = NewObject<UMaterialFactoryNew>();
			Material = Cast<UMaterial>(Factory->FactoryCreateNew(
				UMaterial::StaticClass(), Package, TEXT("M_ScenoFalseColor"),
				RF_Public | RF_Standalone, nullptr, GWarn));
		}
		if (Material == nullptr)
		{
			return nullptr;
		}

		Material->MaterialDomain = MD_Surface;
		Material->BlendMode = BLEND_Opaque;
		Material->SetShadingModel(MSM_Unlit);
		Material->TwoSided = true;

		UMaterialExpressionScalarParameter* Lux = Cast<UMaterialExpressionScalarParameter>(
			UMaterialEditingLibrary::CreateMaterialExpression(
				Material, UMaterialExpressionScalarParameter::StaticClass(), -700, 0));
		UMaterialExpressionScalarParameter* MaxLux = Cast<UMaterialExpressionScalarParameter>(
			UMaterialEditingLibrary::CreateMaterialExpression(
				Material, UMaterialExpressionScalarParameter::StaticClass(), -700, 180));
		if (Lux == nullptr || MaxLux == nullptr)
		{
			return nullptr;
		}
		Lux->ParameterName = TEXT("Lux");
		Lux->DefaultValue = 100.f;
		MaxLux->ParameterName = TEXT("MaxLux");
		MaxLux->DefaultValue = 1000.f;

		UMaterialExpressionCustom* Ramp = Cast<UMaterialExpressionCustom>(
			UMaterialEditingLibrary::CreateMaterialExpression(
				Material, UMaterialExpressionCustom::StaticClass(), -300, 0));
		if (Ramp == nullptr)
		{
			return nullptr;
		}
		Ramp->Description = TEXT("Fausses couleurs log (bleu-vert-rouge)");
		Ramp->OutputType = CMOT_Float3;
		Ramp->Code = FalseColorShaderCode;

		FCustomInput LuxInput;
		LuxInput.InputName = TEXT("Lux");
		LuxInput.Input.Expression = Lux;
		Ramp->Inputs.Add(LuxInput);

		FCustomInput MaxLuxInput;
		MaxLuxInput.InputName = TEXT("MaxLux");
		MaxLuxInput.Input.Expression = MaxLux;
		Ramp->Inputs.Add(MaxLuxInput);

		UMaterialEditingLibrary::ConnectMaterialProperty(Ramp, TEXT(""), MP_EmissiveColor);
		UMaterialEditingLibrary::RecompileMaterial(Material);

		FSavePackageArgs SaveArgs;
		SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
		SaveArgs.SaveFlags = SAVE_NoError;
		const FString Filename = FPaths::ProjectContentDir() / TEXT("Materials/M_ScenoFalseColor.uasset");
		UPackage::SavePackage(Package, Material, *Filename, SaveArgs);

		UE_LOG(LogScenoRender, Display, TEXT("[ScenoPhotometry] M_ScenoFalseColor : lux=%.1f max=%.1f -> %s"),
			100.f, 1000.f, *Filename);
		return Material;
	}

	void CreateFalseColorMaterialOnly()
	{
		UMaterial* Material = EnsureFalseColorMaterial();
		UE_LOG(LogScenoRender, Display, TEXT("[ScenoPhotometry] materiau fausses couleurs : %s"),
			Material != nullptr ? TEXT("cree") : TEXT("ECHEC"));

		if (FParse::Param(FCommandLine::Get(), TEXT("ScenoExitWhenDone")))
		{
			FPlatformMisc::RequestExitWithStatus(false, Material != nullptr ? 0 : 1);
		}
	}

	FAutoConsoleCommand CreateFalseColorMaterialCommand(
		TEXT("Sceno.CreateFalseColorMaterial"),
		TEXT("Cree /Game/Materials/M_ScenoFalseColor (echelle log, parametres Lux et MaxLux)."),
		FConsoleCommandDelegate::CreateStatic(&CreateFalseColorMaterialOnly));
}
#endif
