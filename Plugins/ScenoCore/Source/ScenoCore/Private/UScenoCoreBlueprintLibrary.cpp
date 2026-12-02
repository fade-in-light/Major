// Copyright Epic Games, Inc. All Rights Reserved.

#include "UScenoCoreBlueprintLibrary.h"

#include "FScenoExtensionManager.h"
#include "ScenoCoreLog.h"

bool UScenoCoreBlueprintLibrary::LoadScenoExtension(FName ExtensionId)
{
	FString Error;
	if (!FScenoExtensionManager::Get().LoadExtension(ExtensionId, &Error))
	{
		UE_LOG(LogScenoCore, Error, TEXT("[ScenoCore] LoadScenoExtension('%s') : %s."), *ExtensionId.ToString(), *Error);
		return false;
	}
	return true;
}

bool UScenoCoreBlueprintLibrary::UnloadScenoExtension(FName ExtensionId)
{
	FString Error;
	if (!FScenoExtensionManager::Get().UnloadExtension(ExtensionId, &Error))
	{
		UE_LOG(LogScenoCore, Error, TEXT("[ScenoCore] UnloadScenoExtension('%s') : %s."), *ExtensionId.ToString(), *Error);
		return false;
	}
	return true;
}

TArray<FName> UScenoCoreBlueprintLibrary::GetLoadedScenoExtensions()
{
	return FScenoExtensionManager::Get().GetLoadedExtensions();
}

TArray<FName> UScenoCoreBlueprintLibrary::GetDiscoveredScenoExtensions()
{
	return FScenoExtensionManager::Get().GetDiscoveredExtensions();
}

bool UScenoCoreBlueprintLibrary::IsScenoExtensionActive(FName ExtensionId)
{
	return FScenoExtensionManager::Get().IsExtensionActive(ExtensionId);
}
