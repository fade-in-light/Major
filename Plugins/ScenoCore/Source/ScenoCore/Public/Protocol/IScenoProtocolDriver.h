// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Templates/Function.h"

#include "IScenoProtocolDriver.generated.h"

/** Etat d'un driver de protocole. */
UENUM(BlueprintType)
enum class EScenoDriverState : uint8
{
	Created = 0,
	Started = 1,
	Stopped = 2,
	Error = 3,
};

/** Capacite declaree par un driver (decouverte de capacites). */
USTRUCT(BlueprintType)
struct SCENOCORE_API FScenoCapability
{
	GENERATED_BODY()

	/** Identifiant stable, ex. "dmx.in", "media.discovery", "osc.out". */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Protocol")
	FName Name;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Protocol")
	FString Description;

	/** "in" (reception), "out" (envoi) ou "inout". */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Protocol")
	FName Direction = TEXT("in");

	/** Version de la capacite (un champ qui change de sens change de version). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Protocol")
	int32 Version = 1;
};

/** Configuration passee au driver par Start(). */
USTRUCT(BlueprintType)
struct SCENOCORE_API FScenoDriverConfig
{
	GENERATED_BODY()

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Protocol")
	FString BindAddress = TEXT("0.0.0.0");

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Protocol")
	int32 Port = 0;

	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Protocol")
	bool bMulticast = false;

	/** Parametres specifiques au driver (adresses de mapping, chemins de ressources...). */
	UPROPERTY(EditAnywhere, BlueprintReadWrite, Category = "Sceno|Protocol")
	TMap<FName, FString> Extra;
};

/** Message echange avec un driver, independant du protocole. */
USTRUCT(BlueprintType)
struct SCENOCORE_API FScenoMessage
{
	GENERATED_BODY()

	UPROPERTY(BlueprintReadOnly, Category = "Sceno|Protocol")
	FName Protocol;

	/** Adresse dans le protocole (/sceno/fixture/12/dimmer, nom de serveur CITP...). */
	UPROPERTY(BlueprintReadOnly, Category = "Sceno|Protocol")
	FString Address;

	/** Attribut interne mappe (rempli par le driver quand une table de mapping existe). */
	UPROPERTY(BlueprintReadOnly, Category = "Sceno|Protocol")
	FName Attribute;

	UPROPERTY(BlueprintReadOnly, Category = "Sceno|Protocol")
	float NumericValue = 0.f;

	UPROPERTY(BlueprintReadOnly, Category = "Sceno|Protocol")
	FString TextValue;

	/** Charge brute (blobs, chunks de thumbnail...). */
	UPROPERTY(BlueprintReadOnly, Category = "Sceno|Protocol")
	TArray<uint8> Payload;

	/** Horodatage de reception (FPlatformTime::Seconds). */
	UPROPERTY(BlueprintReadOnly, Category = "Sceno|Protocol")
	double TimestampSeconds = 0.0;
};

DECLARE_MULTICAST_DELEGATE_OneParam(FScenoProtocolMessageEvent, const FScenoMessage&);

/**
 * Contrat d'un driver de protocole (E/S proprietaire ou emergent).
 *
 * Versionne : un driver dont `GetApiVersion()` ne correspond pas a
 * `IScenoProtocolDriver::ApiVersion` est refuse par le registre. L'interface est en C++ pur
 * (pas UObject) pour rester utilisable via TSharedPtr et pouvoir etre dechargee avec le module
 * du plugin qui la fournit.
 *
 * Les implementations peuvent envoyer des messages depuis leur propre thread : les abonnes de
 * OnMessage() doivent etre thread-safe.
 */
class SCENOCORE_API IScenoProtocolDriver
{
public:
	static constexpr int32 ApiVersion = 1;

	virtual ~IScenoProtocolDriver() = default;

	/** Version de l'API implementee (doit valoir ApiVersion). */
	virtual int32 GetApiVersion() const { return ApiVersion; }

	/** Identifiant stable et unique : "OSC", "CITP", "LASER-XYZ"... */
	virtual FName GetProtocolId() const = 0;

	/** Version du driver lui-meme (informative). */
	virtual FString GetVersion() const = 0;

	virtual TArray<FScenoCapability> GetCapabilities() const = 0;

	virtual bool Start(const FScenoDriverConfig& Config, FString& OutError) = 0;
	virtual void Stop() = 0;

	virtual bool IsRunning() const = 0;
	virtual EScenoDriverState GetState() const = 0;

	/** Envoi (feedback vers une surface de controle, requete de decouverte...). */
	virtual void Send(const FScenoMessage& Message) = 0;

	/** Flux entrant. Thread-safe : peut etre diffuse depuis le thread du driver. */
	virtual FScenoProtocolMessageEvent& OnMessage() = 0;

	/** Pompage optionnel cote game thread (heartbeat, timeouts). */
	virtual void Tick(float DeltaSeconds) {}

	/** Messages recus depuis le demarrage. */
	virtual uint64 GetMessageCount() const { return 0; }

	/** Latence reception -> dispatch (ms) sur le dernier message. */
	virtual float GetLastDispatchLatencyMs() const { return 0.f; }
};

/** Nom d'etat lisible (logs). */
inline const TCHAR* ScenoDriverStateName(EScenoDriverState State)
{
	switch (State)
	{
	case EScenoDriverState::Created: return TEXT("Created");
	case EScenoDriverState::Started: return TEXT("Started");
	case EScenoDriverState::Stopped: return TEXT("Stopped");
	case EScenoDriverState::Error: return TEXT("Error");
	default: return TEXT("?");
	}
}
