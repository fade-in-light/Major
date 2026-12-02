// Copyright Epic Games, Inc. All Rights Reserved.

#include "BlankPlugin.h"

#include "FScenoServiceRegistry.h"

DEFINE_LOG_CATEGORY(LogBlankPlugin);

FName FBlankPluginExtension::GetExtensionId() const
{
	return BlankPluginIds::ExtensionId;
}

FString FBlankPluginExtension::GetSemanticVersion() const
{
	return TEXT("1.0.0");
}

TArray<FName> FBlankPluginExtension::GetDependencies() const
{
	return TArray<FName>();
}

bool FBlankPluginExtension::OnActivate(FScenoServiceRegistry& Registry)
{
	UE_LOG(LogBlankPlugin, Log, TEXT("Activation de BlankPlugin."));
	return true;
}

void FBlankPluginExtension::OnDeactivate()
{
	UE_LOG(LogBlankPlugin, Log, TEXT("Desactivation de BlankPlugin."));
}
