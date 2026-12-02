// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"

#if WITH_EDITOR

#include "Modules/ModuleManager.h"
#include "Misc/CommandLine.h"
#include "HAL/PlatformMisc.h"
#include "Logging/LogMacros.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "Misc/PackageName.h"
#include "ObjectTools.h"
#include "Editor.h"
#include "LevelEditorSubsystem.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Components/StaticMeshComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/DirectionalLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SkyLight.h"
#include "Components/SceneComponent.h"
#include "GameFramework/PlayerStart.h"

#include "NiagaraSystem.h"
#include "NiagaraEmitter.h"
#include "NiagaraScript.h"
#include "NiagaraTypes.h"
#include "NiagaraParameterStore.h"

#include "ScenoHazeSystemBuilder.h"
#include "ScenoPyroSystemBuilder.h"
#include "AScenoHazeActor.h"

#include "MaterialEditingLibrary.h"
#include "Factories/MaterialFactoryNew.h"
#include "Materials/Material.h"
#include "MaterialDomain.h"
#include "Engine/EngineTypes.h"
#include "Materials/MaterialExpressionScalarParameter.h"
#include "Materials/MaterialExpressionVectorParameter.h"
#include "UScenoBeamComponent.h"
#include "UScenoLaserComponent.h"
#include "NiagaraComponent.h"
#include "NiagaraSystem.h"

DEFINE_LOG_CATEGORY_STATIC(LogScenoVolumetricsEd, Log, All);

namespace
{
	/** Cree NS_ScenoHaze (emetteur Niagara reel, entrees liees aux parametres User.*). */
	UNiagaraSystem* EnsureHazeSystem()
	{
		UNiagaraSystem* System = ScenoBuildHazeSystem();
		if (System != nullptr)
		{
			UE_LOG(LogScenoVolumetricsEd, Log, TEXT("[ScenoVolumetrics] NS_ScenoHaze disponible."));
		}
		return System;
	}

	/**
	 * Cree /Game/Materials/M_ScenoVolumetricHaze (domaine Volume) via les API
	 * d'edition officielles : la factory initialise le MaterialGraph, ce qui evite
	 * le crash de validation observe avec la construction d'expressions a la main.
	 */
	UMaterial* EnsureVolumetricHazeMaterial()
	{
		if (UMaterial* Existing = LoadObject<UMaterial>(nullptr,
			TEXT("/Game/Materials/M_ScenoVolumetricHaze.M_ScenoVolumetricHaze")))
		{
			return Existing;
		}

		const TCHAR* PackageName = TEXT("/Game/Materials/M_ScenoVolumetricHaze");
		UPackage* Package = CreatePackage(PackageName);
		UMaterialFactoryNew* Factory = NewObject<UMaterialFactoryNew>();
		UMaterial* Material = Cast<UMaterial>(Factory->FactoryCreateNew(
			UMaterial::StaticClass(), Package, TEXT("M_ScenoVolumetricHaze"),
			RF_Public | RF_Standalone, nullptr, GWarn));

		if (Material == nullptr)
		{
			UE_LOG(LogScenoVolumetricsEd, Error, TEXT("[ScenoVolumetrics] Material non cree."));
			return nullptr;
		}
		UE_LOG(LogScenoVolumetricsEd, Log, TEXT("[ScenoVolumetrics] M1 : materiau cree (graph=%s)."),
			Material->MaterialGraph != nullptr ? TEXT("oui") : TEXT("non"));

		Material->PreEditChange(nullptr);
		Material->MaterialDomain = MD_Volume;
		// Exigence du domaine Volume : fusion additive obligatoire.
		Material->BlendMode = BLEND_Additive;
		Material->PostEditChange();
		UE_LOG(LogScenoVolumetricsEd, Log, TEXT("[ScenoVolumetrics] M2 : domaine Volume applique."));

		// Albedo du milieu diffusant, pilote par parametre.
		if (UMaterialExpressionVectorParameter* Albedo = Cast<UMaterialExpressionVectorParameter>(
			UMaterialEditingLibrary::CreateMaterialExpression(Material,
				UMaterialExpressionVectorParameter::StaticClass(), -400, 0)))
		{
			Albedo->ParameterName = TEXT("HazeAlbedo");
			Albedo->DefaultValue = FLinearColor(0.75f, 0.8f, 0.92f, 1.f);
			UMaterialEditingLibrary::ConnectMaterialProperty(Albedo, TEXT(""), MP_BaseColor);
		}

		// Extinction (opacite du volume), pilote par parametre.
		if (UMaterialExpressionScalarParameter* Extinction = Cast<UMaterialExpressionScalarParameter>(
			UMaterialEditingLibrary::CreateMaterialExpression(Material,
				UMaterialExpressionScalarParameter::StaticClass(), -400, 180)))
		{
			Extinction->ParameterName = TEXT("HazeExtinction");
			Extinction->DefaultValue = 0.05f;
			UMaterialEditingLibrary::ConnectMaterialProperty(Extinction, TEXT(""), MP_Opacity);
		}
		UE_LOG(LogScenoVolumetricsEd, Log, TEXT("[ScenoVolumetrics] M3 : expressions albedo/extinction liees."));

		UMaterialEditingLibrary::LayoutMaterialExpressions(Material);
		UMaterialEditingLibrary::RecompileMaterial(Material);
		UE_LOG(LogScenoVolumetricsEd, Log, TEXT("[ScenoVolumetrics] M4 : recompilation demandee."));

		const FString Filename = FPackageName::LongPackageNameToFilename(
			PackageName, FPackageName::GetAssetPackageExtension());
		FSavePackageArgs SaveArgs;
		SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
		SaveArgs.SaveFlags = SAVE_NoError;
		UPackage::SavePackage(Package, Material, *Filename, SaveArgs);
		UE_LOG(LogScenoVolumetricsEd, Log, TEXT("[ScenoVolumetrics] M5 : materiau sauvegarde."));

		return Material;
	}

	void CreateHazeAssets()
	{
		EnsureHazeSystem();
		EnsureVolumetricHazeMaterial();

		// Sortie deterministe pour les executions headless (les assets sont deja sauvegardes).
		if (FParse::Param(FCommandLine::Get(), TEXT("ScenoExitWhenDone")))
		{
			FPlatformMisc::RequestExitWithStatus(false, 0);
		}
	}

	/** Cree une scene de test : sol, 20 faisceaux repartis, haze volumetrique. */
	void BuildVolumetricTestMap()
	{
		EnsureHazeSystem();

		ULevelEditorSubsystem* LevelEditor = GEditor ? GEditor->GetEditorSubsystem<ULevelEditorSubsystem>() : nullptr;
		if (LevelEditor == nullptr)
		{
			UE_LOG(LogScenoVolumetricsEd, Error, TEXT("[ScenoVolumetrics] LevelEditorSubsystem indisponible."));
			return;
		}

		if (!LevelEditor->NewLevel(TEXT("/Game/Maps/L_ScenoVolumetricTest")))
		{
			UE_LOG(LogScenoVolumetricsEd, Error, TEXT("[ScenoVolumetrics] Creation du niveau impossible."));
			return;
		}

		UWorld* World = GEditor->GetEditorWorldContext().World();
		if (World == nullptr)
		{
			return;
		}

		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

		// Sol brillant pour verifier les reflections Lumen.
		if (AStaticMeshActor* Floor = World->SpawnActor<AStaticMeshActor>(FVector(0.f, 0.f, -20.f), FRotator::ZeroRotator, Params))
		{
			UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
			Floor->GetStaticMeshComponent()->SetStaticMesh(Cube);
			Floor->GetStaticMeshComponent()->SetWorldScale3D(FVector(60.f, 60.f, 0.4f));
			Floor->SetActorLabel(TEXT("Floor"));
		}

		// 20 faisceaux en grille.
		for (int32 Index = 0; Index < 20; ++Index)
		{
			const int32 Row = Index / 5;
			const int32 Col = Index % 5;
			const FVector Location(-800.f + Col * 400.f, -800.f + Row * 400.f, 900.f);

			AActor* Holder = World->SpawnActor<AActor>(AActor::StaticClass(), Location, FRotator(-60.f, 0.f, 0.f), Params);
			if (Holder == nullptr)
			{
				continue;
			}

			USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("Root"));
			Holder->SetRootComponent(Root);
			// AddInstanceComponent : sans lui le composant n'est pas serialise dans la carte.
			Holder->AddInstanceComponent(Root);
			Root->RegisterComponent();

			UScenoBeamComponent* Beam = NewObject<UScenoBeamComponent>(Holder, TEXT("Beam"));
			Beam->SetupAttachment(Root);
			Holder->AddInstanceComponent(Beam);
			Beam->RegisterComponent();
			Beam->Optics.BeamAngleDeg = 18.f;
			Beam->Optics.FieldAngleDeg = 9.f;
			Beam->Optics.Candelas = 45000.f;
			Beam->ApplyOptics();

			Holder->SetActorLabel(FString::Printf(TEXT("Beam_%02d"), Index));
		}

		// Haze global.
		if (AScenoHazeActor* HazeActor = World->SpawnActor<AScenoHazeActor>(FVector(0.f, 0.f, 0.f), FRotator::ZeroRotator, Params))
		{
			HazeActor->SetActorLabel(TEXT("ScenoHaze"));
			HazeActor->Quality = EScenoVolumetricQuality::High;
			HazeActor->ApplyQuality(EScenoVolumetricQuality::High);
		}

		// Point de vue fixe cadrant la grille de 20 faisceaux (pour les mesures de perf).
		{
			FActorSpawnParameters SpawnParams;
			SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			if (APlayerStart* PlayerStart = World->SpawnActor<APlayerStart>(
				FVector(1500.f, -1500.f, 1800.f), FRotator(-40.f, 135.f, 0.f), SpawnParams))
			{
				PlayerStart->SetActorLabel(TEXT("MeasureCamera"));
			}
		}

		LevelEditor->SaveCurrentLevel();
		UE_LOG(LogScenoVolumetricsEd, Log, TEXT("[ScenoVolumetrics] L_ScenoVolumetricTest genere (20 faisceaux, point de vue mesure)."));
	}

	FAutoConsoleCommand BuildVolumetricTestCommand(
		TEXT("Sceno.BuildVolumetricTest"),
		TEXT("Genere /Game/Maps/L_ScenoVolumetricTest (sol, 20 faisceaux, haze volumetrique)."),
		FConsoleCommandDelegate::CreateStatic(&BuildVolumetricTestMap));

	FAutoConsoleCommand CreateHazeAssetsCommand(
		TEXT("Sceno.CreateHazeAssets"),
		TEXT("Cree NS_ScenoHaze et M_ScenoVolumetricHaze."),
		FConsoleCommandDelegate::CreateStatic(&CreateHazeAssets));

	void CreateVolumetricMaterialOnly()
	{
		EnsureVolumetricHazeMaterial();

		if (FParse::Param(FCommandLine::Get(), TEXT("ScenoExitWhenDone")))
		{
			FPlatformMisc::RequestExitWithStatus(false, 0);
		}
	}

	FAutoConsoleCommand CreateVolumetricMaterialCommand(
		TEXT("Sceno.CreateVolumetricMaterial"),
		TEXT("Cree /Game/Materials/M_ScenoVolumetricHaze (domaine Volume)."),
		FConsoleCommandDelegate::CreateStatic(&CreateVolumetricMaterialOnly));

	/** Cree une scene de test : 4 lasers + 4 effets pyro, timecode commun. */
	void BuildLaserTestMap()
	{
		ULevelEditorSubsystem* LevelEditor = GEditor ? GEditor->GetEditorSubsystem<ULevelEditorSubsystem>() : nullptr;
		if (LevelEditor == nullptr)
		{
			UE_LOG(LogScenoVolumetricsEd, Error, TEXT("[ScenoVolumetrics] LevelEditorSubsystem indisponible."));
			return;
		}

		if (!LevelEditor->NewLevel(TEXT("/Game/Maps/L_ScenoLaserTest")))
		{
			UE_LOG(LogScenoVolumetricsEd, Error, TEXT("[ScenoVolumetrics] Creation du niveau impossible."));
			return;
		}

		UWorld* World = GEditor->GetEditorWorldContext().World();
		if (World == nullptr)
		{
			return;
		}

		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

		// Sol.
		if (AStaticMeshActor* Floor = World->SpawnActor<AStaticMeshActor>(FVector(0.f, 0.f, -20.f), FRotator::ZeroRotator, Params))
		{
			UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube"));
			Floor->GetStaticMeshComponent()->SetStaticMesh(Cube);
			Floor->GetStaticMeshComponent()->SetWorldScale3D(FVector(60.f, 60.f, 0.4f));
			Floor->SetActorLabel(TEXT("Floor"));
		}

		// Eclairage : une carte neuve est vide, sans lumiere la scene est entierement noire
		// (impossible de controler visuellement lasers et pyro).
		if (ADirectionalLight* Sun = World->SpawnActor<ADirectionalLight>(
			FVector(0.f, 0.f, 3000.f), FRotator(-50.f, 30.f, 0.f), Params))
		{
			Sun->SetActorLabel(TEXT("Sun"));
			if (ULightComponent* SunComponent = Sun->GetLightComponent())
			{
				SunComponent->SetIntensity(8.f);
				SunComponent->SetLightColor(FLinearColor(1.f, 0.96f, 0.9f));
			}
		}
		if (ASkyLight* Sky = World->SpawnActor<ASkyLight>(FVector(0.f, 0.f, 3000.f), FRotator::ZeroRotator, Params))
		{
			Sky->SetActorLabel(TEXT("SkyLight"));
			if (USkyLightComponent* SkyComponent = Sky->GetLightComponent())
			{
				SkyComponent->SourceType = ESkyLightSourceType::SLS_SpecifiedCubemap;
				SkyComponent->SetIntensity(1.5f);
				SkyComponent->SetLightColor(FLinearColor(0.35f, 0.45f, 0.7f));
				SkyComponent->RecaptureSky();
			}
		}

		// 4 lasers en 4 zones (positions en coin).
		const FVector LaserPositions[4] =
		{
			FVector(-1500.f, -1500.f, 600.f),
			FVector( 1500.f, -1500.f, 600.f),
			FVector(-1500.f,  1500.f, 600.f),
			FVector( 1500.f,  1500.f, 600.f)
		};
		const FLinearColor LaserColors[4] =
		{
			FLinearColor(1.f, 0.f, 0.f),
			FLinearColor(0.f, 1.f, 0.f),
			FLinearColor(0.f, 0.4f, 1.f),
			FLinearColor(1.f, 1.f, 0.f)
		};

		for (int32 Index = 0; Index < 4; ++Index)
		{
			AActor* Holder = World->SpawnActor<AActor>(AActor::StaticClass(), LaserPositions[Index], FRotator(-30.f, 45.f + Index * 90.f, 0.f), Params);
			if (Holder == nullptr) continue;

			USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("Root"));
			Holder->SetRootComponent(Root);
			Holder->AddInstanceComponent(Root);
			Root->RegisterComponent();
			// SetRootComponent avec un composant neuf remet l'acteur a l'origine :
			// sans ce rappel, les 4 lasers se superposaient en (0,0,0).
			Holder->SetActorLocationAndRotation(LaserPositions[Index], FRotator(-30.f, 45.f + Index * 90.f, 0.f));

			UScenoLaserComponent* Laser = NewObject<UScenoLaserComponent>(Holder, TEXT("Laser"));
			Laser->SetupAttachment(Root);
			Holder->AddInstanceComponent(Laser);
			Laser->BeamColor = LaserColors[Index];
			Laser->PowerWatts = 2.f;
			Laser->DivergenceDeg = 0.5f;
			Laser->RegisterComponent();
			Laser->ApplyLaser();

			Holder->SetActorLabel(FString::Printf(TEXT("Laser_%02d"), Index));
		}

		// 4 effets pyro, un par zone.
		const TCHAR* PyroAssets[4] =
		{
			TEXT("/Game/VFX/NS_ScenoSparkFountain"),
			TEXT("/Game/VFX/NS_ScenoSparkGerbe"),
			TEXT("/Game/VFX/NS_ScenoFlame"),
			TEXT("/Game/VFX/NS_ScenoCO2Jet")
		};
		const FVector PyroPositions[4] =
		{
			FVector(-1500.f, -1500.f, 50.f),
			FVector( 1500.f, -1500.f, 50.f),
			FVector(-1500.f,  1500.f, 50.f),
			FVector( 1500.f,  1500.f, 50.f)
		};

		for (int32 Index = 0; Index < 4; ++Index)
		{
			UNiagaraSystem* System = LoadObject<UNiagaraSystem>(nullptr, PyroAssets[Index]);
			if (System == nullptr) continue;

			AActor* Holder = World->SpawnActor<AActor>(AActor::StaticClass(), PyroPositions[Index], FRotator::ZeroRotator, Params);
			if (Holder == nullptr) continue;

			USceneComponent* Root = NewObject<USceneComponent>(Holder, TEXT("Root"));
			Holder->SetRootComponent(Root);
			Holder->AddInstanceComponent(Root);
			Root->RegisterComponent();
			// Meme correctif : les 4 effets pyro se superposaient en (0,0,0).
			Holder->SetActorLocation(PyroPositions[Index]);

			UNiagaraComponent* NiagaraComp = NewObject<UNiagaraComponent>(Holder, TEXT("Pyro"));
			NiagaraComp->SetupAttachment(Root);
			Holder->AddInstanceComponent(NiagaraComp);
			NiagaraComp->SetAsset(System);
			NiagaraComp->SetAutoActivate(true);
			NiagaraComp->RegisterComponent();
			NiagaraComp->Activate(true);

			Holder->SetActorLabel(FString::Printf(TEXT("Pyro_%02d"), Index));
		}

		// Point de vue.
		{
			FActorSpawnParameters SpawnParams;
			SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
			if (APlayerStart* PlayerStart = World->SpawnActor<APlayerStart>(
				FVector(0.f, 0.f, 2500.f), FRotator(-90.f, 0.f, 0.f), SpawnParams))
			{
				PlayerStart->SetActorLabel(TEXT("MeasureCamera"));
			}
		}

		LevelEditor->SaveCurrentLevel();
		UE_LOG(LogScenoVolumetricsEd, Log, TEXT("[ScenoVolumetrics] L_ScenoLaserTest genere (4 lasers + 4 pyro)."));
	}

	FAutoConsoleCommand BuildLaserTestCommand(
		TEXT("Sceno.BuildLaserTest"),
		TEXT("Genere /Game/Maps/L_ScenoLaserTest (4 lasers + 4 effets pyro)."),
		FConsoleCommandDelegate::CreateStatic(&BuildLaserTestMap));

	/** Diagnostic : etat de compilation des systemes Niagara livres avec le moteur. */
	void DiagNiagaraTemplate()
	{
		auto LogSystem = [](const TCHAR* Label, UNiagaraSystem* Sys)
		{
			if (Sys == nullptr)
			{
				UE_LOG(LogScenoVolumetricsEd, Log, TEXT("[DiagNiagara] %s : introuvable."), Label);
				return;
			}
			UE_LOG(LogScenoVolumetricsEd, Log, TEXT("[DiagNiagara] %s : ready=%d handles=%d."),
				Label, Sys->IsReadyToRun() ? 1 : 0, Sys->GetEmitterHandles().Num());
			for (FNiagaraEmitterHandle& Handle : Sys->GetEmitterHandles())
			{
				FVersionedNiagaraEmitterData* Data = Handle.GetEmitterData();
				if (Data == nullptr) { continue; }
				TArray<UNiagaraScript*> Scripts;
				Data->GetScripts(Scripts, false, false);
				for (UNiagaraScript* Script : Scripts)
				{
					if (Script != nullptr)
					{
						UE_LOG(LogScenoVolumetricsEd, Log, TEXT("[DiagNiagara]   %s : etat=%d octets=%d."),
							*Script->GetName(), (int32)Script->GetLastCompileStatus(),
							Script->GetVMExecutableData().ByteCode.GetLength());
					}
				}
			}
		};

		UNiagaraSystem* Template = LoadObject<UNiagaraSystem>(nullptr,
			TEXT("/Niagara/DefaultAssets/Templates/Systems/FountainLightweight.FountainLightweight"));
		LogSystem(TEXT("FountainLightweight avant compilation"), Template);
		if (Template != nullptr)
		{
			Template->RequestCompile(true);
			Template->WaitForCompilationComplete();
			LogSystem(TEXT("FountainLightweight apres compilation"), Template);
		}

		UPackage* Package = CreatePackage(TEXT("/Game/VFX/Diag_NS_FountainLightweight"));
		UNiagaraSystem* Copy = DuplicateObject<UNiagaraSystem>(Template, Package,
			FName(TEXT("Diag_NS_FountainLightweight")));
		LogSystem(TEXT("Diag_NS_FountainLightweight"), Copy);

		if (FParse::Param(FCommandLine::Get(), TEXT("ScenoExitWhenDone")))
		{
			FPlatformMisc::RequestExitWithStatus(false, 0);
		}
	}

	FAutoConsoleCommand DiagNiagaraCommand(
		TEXT("Sceno.DiagNiagara"),
		TEXT("Diagnostique l'etat de compilation des systemes Niagara."),
		FConsoleCommandDelegate::CreateStatic(&DiagNiagaraTemplate));

	/** Cree les systemes Niagara pyrotechniques de l'etape 07. */
	void CreatePyroAssets()
	{
		ScenoBuildPyroSystems(true);

		if (FParse::Param(FCommandLine::Get(), TEXT("ScenoExitWhenDone")))
		{
			FPlatformMisc::RequestExitWithStatus(false, 0);
		}
	}

	FAutoConsoleCommand CreatePyroAssetsCommand(
		TEXT("Sceno.CreatePyroAssets"),
		TEXT("Cree NS_ScenoSparkFountain/Gerbe, NS_ScenoFlame et NS_ScenoCO2Jet."),
		FConsoleCommandDelegate::CreateStatic(&CreatePyroAssets));
}

void ScenoVolumetrics_EnsureEditorAssets()
{
	// La creation d'assets Niagara n'est sure qu'une fois l'editeur initialise :
	// utiliser Sceno.CreateHazeAssets ou Sceno.BuildVolumetricTest.
}

#else

void ScenoVolumetrics_EnsureEditorAssets() {}

#endif // WITH_EDITOR
