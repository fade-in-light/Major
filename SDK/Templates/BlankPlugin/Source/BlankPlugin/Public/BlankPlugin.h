// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "IScenoExtension.h"
#include "Logging/LogMacros.h"

DECLARE_LOG_CATEGORY_EXTERN(LogBlankPlugin, Log, All);

namespace BlankPluginIds
{
	static const FName ExtensionId(TEXT("BlankPlugin"));
}

/** Extension vide : point de depart. Remplacer BlankPlugin par votre nom partout. */
class BLANKPLUGIN_API FBlankPluginExtension : public IScenoExtension
{
public:
	virtual FName GetExtensionId() const override;
	virtual FString GetSemanticVersion() const override;
	virtual TArray<FName> GetDependencies() const override;
	virtual bool OnActivate(FScenoServiceRegistry& Registry) override;
	virtual void OnDeactivate() override;
};
