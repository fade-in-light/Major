// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "FScenoEntityRegistry.h"
#include "UScenoFixtureComponent.generated.h"

UCLASS(ClassGroup = (Sceno), meta = (BlueprintSpawnableComponent))
class SCENOCORE_API UScenoFixtureComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno")
	FScenoEntityId EntityId;
};
