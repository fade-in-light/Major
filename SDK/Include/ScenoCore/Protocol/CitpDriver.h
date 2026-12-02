// Copyright Epic Games, Inc. All Rights Reserved.

#pragma once

#include "CoreMinimal.h"
#include "Protocol/IScenoProtocolDriver.h"

#include <atomic>

class FSocket;
class FRunnableThread;

/** Serveur media decouvert (MSEX). */
struct FScenoCitpServer
{
	FString Name;
	FString Address;
	int32 LayerId = 0;
	double LastSeenSeconds = 0.0;
};

/** Message CITP decode. */
struct FScenoCitpMessage
{
	/** Type sur 4 caracteres : "PInf", "PLoc", "LstM", "SLst", "FPTC"... */
	FString Type;
	int32 Version = 0;
	TArray<uint8> Payload;
};

/**
 * Sous-ensemble CITP / MSEX.
 *
 * En-tete : "CITP" + version (2) + type (4) + taille (2, little endian) + cookie (2) = 14 octets.
 * Charge utile de `PInf` / `PLoc` : LayerId (2, little endian) puis nom du pair termine par 0.
 * Tout message tronque ou dont la taille annoncee depasse les octets recus est rejete.
 *
 * Limite assumee : ce sous-ensemble est valide contre les paquets de test de ScenoSuite, pas
 * contre un serveur media commercial (les champs optionnels de MSEX ne sont pas interpretes).
 */
class SCENOCORE_API FScenoCitpParser
{
public:
	static constexpr int32 Port = 4809;
	static constexpr int32 HeaderSize = 14;
	static constexpr int32 MaxMessageSize = 1460;

	static bool Parse(const uint8* Data, int32 Size, FScenoCitpMessage& Out);

	/** Nom du pair contenu dans PInf / PLoc. @return false si la charge est trop courte. */
	static bool ParsePeerName(const FScenoCitpMessage& Message, int32& OutLayerId, FString& OutName);

	/** Requete PInf (decouverte). */
	static int32 BuildPeerInfoRequest(uint8* Out, int32 Capacity, const TCHAR* Name);

	/** Message PInf complet (tests et reponses de test). */
	static int32 BuildPeerInfo(uint8* Out, int32 Capacity, int32 LayerId, const TCHAR* Name);

	/** Message de type arbitraire sans charge utile (tests). */
	static int32 BuildEmpty(uint8* Out, int32 Capacity, const TCHAR* Type);
};

/**
 * Driver CITP : ecoute le multicast MSEX, repond a la decouverte et publie la liste des
 * serveurs media (couches et thumbnails sont annonces en capacites, le pipeline video de
 * l'etape 10 consommera les charges utiles).
 */
class SCENOCORE_API FScenoCitpDriver : public IScenoProtocolDriver
{
public:
	FScenoCitpDriver();
	virtual ~FScenoCitpDriver() override;

	//~ IScenoProtocolDriver
	virtual FName GetProtocolId() const override { return FName(TEXT("CITP")); }
	virtual FString GetVersion() const override { return TEXT("1.0"); }
	virtual TArray<FScenoCapability> GetCapabilities() const override;
	virtual bool Start(const FScenoDriverConfig& Config, FString& OutError) override;
	virtual void Stop() override;
	virtual bool IsRunning() const override;
	virtual EScenoDriverState GetState() const override { return State; }
	virtual void Send(const FScenoMessage& Message) override;
	virtual FScenoProtocolMessageEvent& OnMessage() override { return MessageEvent; }
	virtual uint64 GetMessageCount() const override { return MessageCount.load(std::memory_order_relaxed); }
	virtual float GetLastDispatchLatencyMs() const override { return LastDispatchMs.load(std::memory_order_relaxed); }

	/** Serveurs decouverts (copie). */
	TArray<FScenoCitpServer> GetServers() const;

	/** Traite un message depuis le thread de reception. */
	void HandleMessage(const FScenoCitpMessage& CitpMessage, const FString& SenderAddress, double ReceiveSeconds);

	/** Envoie une requete de decouverte (broadcast MSEX). */
	void SendDiscovery();

	FSocket* GetSocket() const { return Socket; }

private:
	friend class FCitpReceiveThread;

	FScenoProtocolMessageEvent MessageEvent;

	FSocket* Socket = nullptr;
	FRunnableThread* Thread = nullptr;
	class FCitpReceiveThread* Runnable = nullptr;

	EScenoDriverState State = EScenoDriverState::Created;

	mutable FCriticalSection ServersLock;
	TArray<FScenoCitpServer> Servers;

	mutable std::atomic<uint64> MessageCount{ 0 };
	mutable std::atomic<float> LastDispatchMs{ 0.f };

	void MergeServer(const FString& Name, const FString& Address, int32 LayerId, double ReceiveSeconds);
};
