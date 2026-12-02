// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Protocol/IScenoProtocolDriver.h"
#include "Subsystems/GameInstanceSubsystem.h"

#include "ScenoProtocolRegistry.generated.h"

DECLARE_LOG_CATEGORY_EXTERN(LogScenoProtocol, Log, All);

/** Entree du registre : driver + module d'origine (diagnostic / dechargement). */
struct FScenoRegisteredDriver
{
	TSharedPtr<IScenoProtocolDriver> Driver;
	FName SourceModule;
	FScenoDriverConfig Config;
};

/**
 * Registre de drivers (logique pure, testable sans monde).
 *
 * Refuse un driver nul, une API incompatible ou un ProtocolId deja pris. Journalise chaque
 * transition d'etat. Un driver qui echoue au demarrage passe en Error et ne bloque pas les autres.
 */
class SCENOCORE_API FScenoProtocolRegistryCore
{
public:
	/** @return false si le driver est invalide, deja present ou d'une API incompatible. */
	bool RegisterDriver(const TSharedPtr<IScenoProtocolDriver>& Driver, FName SourceModule, FString& OutError);

	bool UnregisterDriver(FName ProtocolId);

	TSharedPtr<IScenoProtocolDriver> FindDriver(FName ProtocolId) const;

	bool Contains(FName ProtocolId) const { return Drivers.Contains(ProtocolId); }
	int32 Num() const { return Drivers.Num(); }

	TArray<FName> GetDriverIds() const;

	/** Demarre un driver. @return false (etat Error) si le driver echoue. */
	bool StartDriver(FName ProtocolId, const FScenoDriverConfig& Config, FString& OutError);

	void StopDriver(FName ProtocolId);
	void StopAll();

	/** Demarre tous les drivers avec la meme configuration. @return nombre de drivers demarres. */
	int32 StartAll(const FScenoDriverConfig& Config);

	/** Decouverte de capacites de tous les drivers enregistres. */
	TArray<FScenoCapability> GetCapabilities() const;

	/** Capacites d'un driver precis. */
	TArray<FScenoCapability> GetCapabilitiesOf(FName ProtocolId) const;

	EScenoDriverState GetState(FName ProtocolId) const;

private:
	TMap<FName, FScenoRegisteredDriver> Drivers;
	void LogTransition(const FScenoRegisteredDriver& Entry, EScenoDriverState From, EScenoDriverState To) const;
};

namespace ScenoProtocols
{
	/** Fabrique fournie par un module de plugin. */
	using FScenoDriverFactory = TFunction<TSharedPtr<IScenoProtocolDriver>()>;

	/** Enregistre une fabrique (appele depuis StartupModule du plugin). */
	SCENOCORE_API void RegisterFactory(FName ProtocolId, const FString& ModuleName, FScenoDriverFactory Factory);

	/** Retire une fabrique (ShutdownModule). */
	SCENOCORE_API void UnregisterFactory(FName ProtocolId);

	/** Instancie tous les drivers des fabriques enregistrees. */
	SCENOCORE_API TArray<TSharedPtr<IScenoProtocolDriver>> CreateAllDrivers();

	/** Identifiants de fabriques enregistrees. */
	SCENOCORE_API TArray<FName> GetFactoryIds();
}

/**
 * Sous-systeme de jeu qui instancie les fabriques des plugins charges et expose le registre.
 */
UCLASS()
class SCENOCORE_API UScenoProtocolRegistry : public UGameInstanceSubsystem
{
	GENERATED_BODY()

public:
	virtual void Initialize(FSubsystemCollectionBase& Collection) override;
	virtual void Deinitialize() override;

	/** Inscription programmatique (C++) : un TSharedPtr de driver n'est pas exposable en Blueprint. */
	bool RegisterDriver(const TSharedPtr<IScenoProtocolDriver>& Driver, FString& OutError);

	UFUNCTION(BlueprintCallable, Category = "Sceno|Protocol")
	bool UnregisterDriver(FName ProtocolId);

	UFUNCTION(BlueprintCallable, Category = "Sceno|Protocol")
	int32 LoadPluginDrivers();

	UFUNCTION(BlueprintCallable, Category = "Sceno|Protocol")
	int32 StartAll();

	UFUNCTION(BlueprintCallable, Category = "Sceno|Protocol")
	void StopAll();

	UFUNCTION(BlueprintPure, Category = "Sceno|Protocol")
	TArray<FName> GetDriverIds() const { return Core.GetDriverIds(); }

	UFUNCTION(BlueprintPure, Category = "Sceno|Protocol")
	TArray<FScenoCapability> GetCapabilities() const { return Core.GetCapabilities(); }

	FScenoProtocolRegistryCore& GetCore() { return Core; }
	const FScenoProtocolRegistryCore& GetCore() const { return Core; }

private:
	FScenoProtocolRegistryCore Core;
};
