// Copyright Epic Games, Inc. All Rights Reserved.

#include "ScenoMarketDemo.h"

#include "FScenoServiceRegistry.h"

DEFINE_LOG_CATEGORY(LogScenoMarketDemo);

FName FScenoMarketDemoExtension::GetExtensionId() const
{
	return ScenoMarketDemoIds::ExtensionId;
}

FString FScenoMarketDemoExtension::GetSemanticVersion() const
{
	return TEXT("1.0.0");
}

TArray<FName> FScenoMarketDemoExtension::GetDependencies() const
{
	return TArray<FName>();
}

bool FScenoMarketDemoExtension::OnActivate(FScenoServiceRegistry& Registry)
{
	TSharedRef<FScenoMarketDemoService> Service = MakeShared<FScenoMarketDemoService>();
	if (!Registry.RegisterService(ScenoMarketDemoIds::ServiceId, Service))
	{
		UE_LOG(LogScenoMarketDemo, Error, TEXT("Service deja enregistre : activation refusee."));
		return false;
	}

	UE_LOG(LogScenoMarketDemo, Log, TEXT("%s"), *Service->Message);
	return true;
}

void FScenoMarketDemoExtension::OnDeactivate()
{
	UE_LOG(LogScenoMarketDemo, Log, TEXT("Desactivation du plugin installe."));
}
