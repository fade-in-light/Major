// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"
#include "Model/ScenoFixtureTypes.h"
#include "UScenoFixtureLibrary.generated.h"

UCLASS(BlueprintType)
class SCENOCAD_API UScenoFixtureLibrary : public UObject
{
	GENERATED_BODY()

public:
	UFUNCTION(BlueprintCallable, Category = "Sceno|CAD")
	void Register(const FScenoFixtureType& Type);

	UFUNCTION(BlueprintPure, Category = "Sceno|CAD")
	bool Find(FGuid Id, FScenoFixtureType& OutType) const;

	UFUNCTION(BlueprintPure, Category = "Sceno|CAD")
	int32 Num() const { return Types.Num(); }

private:
	UPROPERTY() TArray<FScenoFixtureType> Types;
};
