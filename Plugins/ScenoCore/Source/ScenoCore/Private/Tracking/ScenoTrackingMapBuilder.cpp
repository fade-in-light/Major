// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"

#if WITH_EDITOR

#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "HAL/IConsoleManager.h"
#include "Misc/PackageName.h"
#include "Tracking/ScenoTrackingLog.h"
#include "UObject/Package.h"
#include "UObject/SavePackage.h"
#include "Video/UScenoVideoSurfaceComponent.h"

namespace
{
	const TCHAR* TrackingMapPackage = TEXT("/Game/Maps/L_ScenoTrackingTest");

	/** Ajoute un cube (sol, cible) a la carte. */
	AStaticMeshActor* SpawnCube(UWorld* World, const FVector& Location, const FVector& Scale)
	{
		FActorSpawnParameters SpawnParameters;
		SpawnParameters.OverrideLevel = World->PersistentLevel;
		SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

		AStaticMeshActor* Actor = World->SpawnActor<AStaticMeshActor>(
			AStaticMeshActor::StaticClass(), FTransform(Location), SpawnParameters);
		if (Actor == nullptr)
		{
			return nullptr;
		}

		Actor->SetMobility(EComponentMobility::Static);
		if (UStaticMesh* Cube = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")))
		{
			Actor->GetStaticMeshComponent()->SetStaticMesh(Cube);
		}
		Actor->SetActorScale3D(Scale);
		return Actor;
	}

	void BuildTrackingMap(const TArray<FString>& Args)
	{
		const FString MapFile = FPackageName::LongPackageNameToFilename(
			TrackingMapPackage, FPackageName::GetMapPackageExtension());

		UPackage* Package = CreatePackage(TrackingMapPackage);
		UWorld* World = UWorld::CreateWorld(EWorldType::Editor, false, FName(TEXT("L_ScenoTrackingTest")), Package);
		if (World == nullptr || Package == nullptr)
		{
			UE_LOG(LogScenoTracking, Warning, TEXT("[ScenoTracking] Creation de la carte impossible."));
			return;
		}

		World->SetFlags(RF_Public | RF_Standalone);
		Package->SetDirtyFlag(true);

		// Sol de scene (40 x 40 m) et quatre cibles de tracking.
		SpawnCube(World, FVector(0.0, 0.0, -10.0), FVector(40.0, 40.0, 0.2));
		for (int32 Index = 0; Index < 4; ++Index)
		{
			const double Angle = Index * UE_HALF_PI;
			const FVector Location(FMath::Cos(Angle) * 600.0, FMath::Sin(Angle) * 600.0, 100.0);
			if (AStaticMeshActor* Target = SpawnCube(World, Location, FVector(0.4)))
			{
#if WITH_EDITOR
				Target->SetActorLabel(FString::Printf(TEXT("TrackingTarget%d"), Index + 1));
#endif
				Target->Tags.Add(FName(*FString::Printf(TEXT("PSN.%d"), Index + 1)));
			}
		}

		// Mur LED avec sa surface de mapping video.
		FActorSpawnParameters SpawnParameters;
		SpawnParameters.OverrideLevel = World->PersistentLevel;
		SpawnParameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		AActor* WallActor = World->SpawnActor<AActor>(AActor::StaticClass(),
			FTransform(FVector(0.0, 0.0, 300.0)), SpawnParameters);
		if (WallActor != nullptr)
		{
#if WITH_EDITOR
			WallActor->SetActorLabel(TEXT("LedWall"));
#endif
			USceneComponent* Root = NewObject<USceneComponent>(WallActor, TEXT("Root"));
			WallActor->SetRootComponent(Root);
			Root->RegisterComponent();

			UScenoVideoSurfaceComponent* Surface = NewObject<UScenoVideoSurfaceComponent>(WallActor, TEXT("VideoSurface"));
			Surface->SetupAttachment(Root);
			Surface->RegisterComponent();
			Surface->MappingKey = TEXT("Step10LedWall");
			Surface->SurfaceResolution = FIntPoint(640, 360);
			Surface->SetCorners({
				FVector(0.0, -320.0, 180.0), FVector(0.0, 320.0, 180.0),
				FVector(0.0, 320.0, -180.0), FVector(0.0, -320.0, -180.0) });
		}

		FSavePackageArgs SaveArgs;
		SaveArgs.TopLevelFlags = RF_Public | RF_Standalone;
		SaveArgs.SaveFlags = SAVE_NoError;
		const bool bSaved = UPackage::SavePackage(Package, World, *MapFile, SaveArgs);

		UE_LOG(LogScenoTracking, Display, TEXT("[ScenoTracking] Carte de test %s : %s (%s)."),
			TrackingMapPackage, bSaved ? TEXT("enregistree") : TEXT("echec"), *MapFile);
	}
}

static FAutoConsoleCommand ScenoBuildTrackingMapCommand(
	TEXT("Sceno.BuildTrackingMap"),
	TEXT("Ecrit la carte de test /Game/Maps/L_ScenoTrackingTest (editeur uniquement)."),
	FConsoleCommandWithArgsDelegate::CreateStatic(&BuildTrackingMap));

#endif // WITH_EDITOR
