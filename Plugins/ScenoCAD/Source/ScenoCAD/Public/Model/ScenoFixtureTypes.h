// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "ScenoFixtureTypes.generated.h"

USTRUCT(BlueprintType)
struct FScenoDmxChannel
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Offset = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FName Attribute;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 DefaultValue = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FName Function;
};

USTRUCT(BlueprintType)
struct FScenoDmxMode
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite) FName Name;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Footprint = 0;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TArray<FScenoDmxChannel> Channels;
};

USTRUCT(BlueprintType)
struct FScenoPhysicalLimits
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Pan = 540.f;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) float Tilt = 270.f;
};

USTRUCT(BlueprintType)
struct FScenoWheel
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite) FName Name;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TArray<FString> Slots;
};

USTRUCT(BlueprintType)
struct FScenoFixtureType
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite) FGuid Id;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FString Name;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FString Manufacturer;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TArray<FScenoDmxMode> Modes;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FScenoPhysicalLimits PanTilt;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) TArray<FScenoWheel> Wheels;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FString ModelMeshPath;
};

USTRUCT(BlueprintType)
struct FScenoFixtureInstance
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite) FGuid Id;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FGuid TypeId;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FName DmxMode;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Universe = 1;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 Address = 1;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FTransform Transform = FTransform::Identity;
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FName Layer;
	/** Attribut `gdtfSpec` du MVR : nom de fichier GDTF porte par la fixture. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FString GdtfSpec;
	/** Nom lisible de la fixture (ecrit par l'export, ignore par l'import). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FString Name;
	/** Identifiant MVR (`uuid`) ; genere par l'export s'il est vide. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) FString Uuid;
	/** `<FixtureID>` de l'export. */
	UPROPERTY(EditAnywhere, BlueprintReadWrite) int32 FixtureId = 0;
};
