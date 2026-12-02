// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "Modules/ModuleManager.h"
#include "Protocol/IScenoProtocolDriver.h"
#include "Protocol/ScenoProtocolRegistry.h"

/**
 * Driver de demonstration fourni par un plugin tiers.
 *
 * Il ne parle a aucun materiel : il conserve le dernier message envoye et le rediffuse sur
 * OnMessage(), ce qui permet de verifier le cycle de vie complet (chargement, demarrage, envoi,
 * arret) sans dependance externe.
 */
class FScenoLoopbackDriver : public IScenoProtocolDriver
{
public:
	virtual FName GetProtocolId() const override { return FName(TEXT("EXAMPLE.LOOPBACK")); }
	virtual FString GetVersion() const override { return TEXT("1.0"); }

	virtual TArray<FScenoCapability> GetCapabilities() const override
	{
		TArray<FScenoCapability> Capabilities;

		FScenoCapability Loopback;
		Loopback.Name = TEXT("example.loopback");
		Loopback.Description = TEXT("Bouclage en memoire (demonstration de driver plugin)");
		Loopback.Direction = TEXT("inout");
		Loopback.Version = 1;
		Capabilities.Add(Loopback);

		return Capabilities;
	}

	virtual bool Start(const FScenoDriverConfig& Config, FString& OutError) override
	{
		if (bFailOnStart)
		{
			OutError = TEXT("echec simule du driver d'exemple");
			State = EScenoDriverState::Error;
			return false;
		}

		ConfigUsed = Config;
		State = EScenoDriverState::Started;
		return true;
	}

	virtual void Stop() override
	{
		if (State == EScenoDriverState::Started)
		{
			State = EScenoDriverState::Stopped;
		}
	}

	virtual bool IsRunning() const override { return State == EScenoDriverState::Started; }
	virtual EScenoDriverState GetState() const override { return State; }

	virtual void Send(const FScenoMessage& Message) override
	{
		if (State != EScenoDriverState::Started)
		{
			return;
		}

		LastMessage = Message;
		++SentCount;
		MessageEvent.Broadcast(Message);
	}

	virtual FScenoProtocolMessageEvent& OnMessage() override { return MessageEvent; }
	virtual uint64 GetMessageCount() const override { return SentCount; }

	const FScenoMessage& GetLastMessage() const { return LastMessage; }
	void SetFailOnStart(bool bFail) { bFailOnStart = bFail; }

private:
	FScenoProtocolMessageEvent MessageEvent;
	FScenoMessage LastMessage;
	uint64 SentCount = 0;
	bool bFailOnStart = false;
	EScenoDriverState State = EScenoDriverState::Created;
	FScenoDriverConfig ConfigUsed;
};

class FScenoProtocolExampleModule : public IModuleInterface
{
public:
	virtual void StartupModule() override
	{
		ScenoProtocols::RegisterFactory(FName(TEXT("EXAMPLE.LOOPBACK")), TEXT("ScenoProtocolExample"),
			[]() -> TSharedPtr<IScenoProtocolDriver>
			{
				return MakeShared<FScenoLoopbackDriver>();
			});
	}

	virtual void ShutdownModule() override
	{
		ScenoProtocols::UnregisterFactory(FName(TEXT("EXAMPLE.LOOPBACK")));
	}
};

IMPLEMENT_MODULE(FScenoProtocolExampleModule, ScenoProtocolExample)
