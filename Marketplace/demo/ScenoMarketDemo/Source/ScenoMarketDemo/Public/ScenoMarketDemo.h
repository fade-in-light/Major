// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "IScenoExtension.h"
#include "Logging/LogMacros.h"

DECLARE_LOG_CATEGORY_EXTERN(LogScenoMarketDemo, Log, All);

namespace ScenoMarketDemoIds
{
	static const FName ExtensionId(TEXT("ScenoMarketDemo"));
	static const FName ServiceId(TEXT("ScenoMarketDemo.Service"));
}

/** Service observable par le test d'installation : prouve que le code installe s'execute. */
struct FScenoMarketDemoService
{
	FString Message = TEXT("ScenoMarketDemo actif sans redemarrage");
};

class SCENOMARKETDEMO_API FScenoMarketDemoExtension : public IScenoExtension
{
public:
	virtual FName GetExtensionId() const override;
	virtual FString GetSemanticVersion() const override;
	virtual TArray<FName> GetDependencies() const override;
	virtual bool OnActivate(FScenoServiceRegistry& Registry) override;
	virtual void OnDeactivate() override;
};
