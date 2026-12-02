// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"
#include "ScenoSuiteGameModeBase.generated.h"

/**
 * GameMode par defaut du projet ScenoSuite.
 * L'activation des extensions Sceno est prise en charge par ScenoCore
 * (FScenoExtensionManager au niveau module), pas par ce GameMode.
 */
UCLASS()
class SCENOSUITE_API AScenoSuiteGameModeBase : public AGameModeBase
{
	GENERATED_BODY()
};
