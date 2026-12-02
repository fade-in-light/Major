// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"

#include "Containers/Ticker.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "HAL/Runnable.h"
#include "HAL/RunnableThread.h"
#include "Misc/CommandLine.h"
#include "Misc/Parse.h"
#include "Protocol/CitpDriver.h"
#include "Protocol/OscDriver.h"
#include "Protocol/ScenoProtocolRegistry.h"
#include "Sockets.h"
#include "SocketSubsystem.h"

namespace
{
	UWorld* FindGameWorldForProtocols()
	{
		if (GEngine == nullptr)
		{
			return nullptr;
		}
		for (const FWorldContext& Context : GEngine->GetWorldContexts())
		{
			if (Context.WorldType == EWorldType::Game || Context.WorldType == EWorldType::PIE)
			{
				if (UWorld* World = Context.World())
				{
					return World;
				}
			}
		}
		return nullptr;
	}

	UScenoProtocolRegistry* FindRegistry()
	{
		UWorld* World = FindGameWorldForProtocols();
		UGameInstance* GameInstance = World != nullptr ? World->GetGameInstance() : nullptr;
		return GameInstance != nullptr ? GameInstance->GetSubsystem<UScenoProtocolRegistry>() : nullptr;
	}

	/** Emetteur OSC de mesure : N messages sur la boucle locale. */
	class FScenoOscSenderThread : public FRunnable
	{
	public:
		FScenoOscSenderThread(int32 InCount, int32 InPort)
			: Count(InCount)
			, Port(InPort)
		{
		}

		virtual void Stop() override { bStop.store(true, std::memory_order_relaxed); }

		virtual uint32 Run() override
		{
			ISocketSubsystem* SocketSubsystem = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
			if (SocketSubsystem == nullptr)
			{
				return 1;
			}

			FSocket* Socket = SocketSubsystem->CreateSocket(NAME_DGram, TEXT("ScenoOscTx"), true);
			if (Socket == nullptr)
			{
				return 2;
			}

			TSharedRef<FInternetAddr> Destination = SocketSubsystem->CreateInternetAddr();
			bool bValid = false;
			Destination->SetIp(TEXT("127.0.0.1"), bValid);
			Destination->SetPort(Port);

			uint8 Packet[256];
			for (int32 Index = 0; Index < Count && !bStop.load(std::memory_order_relaxed); ++Index)
			{
				const float Value = static_cast<float>(Index % 256) / 255.f;
				const int32 Size = FScenoOscParser::BuildMessage(Packet, sizeof(Packet),
					*FString::Printf(TEXT("/sceno/fixture/%d/dimmer"), (Index % 12) + 1), Value);
				if (Size > 0)
				{
					int32 Sent = 0;
					if (Socket->SendTo(Packet, Size, Sent, *Destination))
					{
						SentCount.fetch_add(1, std::memory_order_relaxed);
					}
				}

				FPlatformProcess::SleepNoStats(0.001f);
			}

			Socket->Close();
			SocketSubsystem->DestroySocket(Socket);
			return 0;
		}

		uint64 GetSentCount() const { return SentCount.load(std::memory_order_relaxed); }

	private:
		int32 Count;
		int32 Port;
		std::atomic<bool> bStop{ false };
		std::atomic<uint64> SentCount{ 0 };
	};

	/** Etat de la mesure OSC. */
	struct FScenoOscMeasurement
	{
		bool bActive = false;
		double StartSeconds = 0.0;
		float Duration = 0.0f;
		TSharedPtr<FScenoOscDriver> Driver;
		TUniquePtr<FScenoOscSenderThread> Sender;
		FRunnableThread* SenderThread = nullptr;

		static TUniquePtr<FScenoOscMeasurement>& Get()
		{
			static TUniquePtr<FScenoOscMeasurement> Instance;
			return Instance;
		}
	};

	void ReportOscMeasurement()
	{
		TUniquePtr<FScenoOscMeasurement>& Holder = FScenoOscMeasurement::Get();
		if (!Holder.IsValid() || !Holder->bActive)
		{
			return;
		}

		Holder->bActive = false;

		const uint64 Sent = Holder->Sender.IsValid() ? Holder->Sender->GetSentCount() : 0;
		const uint64 Received = Holder->Driver.IsValid() ? Holder->Driver->GetMessageCount() : 0;
		const uint64 Rejected = Holder->Driver.IsValid() ? Holder->Driver->GetRejectedPackets() : 0;
		FScenoOscDriver* Driver = Holder->Driver.Get();

		if (Holder->SenderThread != nullptr)
		{
			Holder->Sender->Stop();
			Holder->SenderThread->WaitForCompletion();
			delete Holder->SenderThread;
			Holder->SenderThread = nullptr;
		}

		const float P99 = Driver != nullptr ? Driver->GetP99DispatchLatencyMs() : 0.f;
		const float Last = Driver != nullptr ? Driver->GetLastDispatchLatencyMs() : 0.f;

		UE_LOG(LogScenoProtocol, Display,
			TEXT("[ScenoProtocol] OSC RESULTAT envoyes=%llu recus=%llu rejetes=%llu perte=%.3f%% latence_dispatch_derniere=%.3fms p99=%.3fms"),
			Sent, Received, Rejected,
			Sent > 0 ? (100.0 * static_cast<double>(Sent - FMath::Min(Sent, Received)) / static_cast<double>(Sent)) : 0.0,
			Last, P99);

		Holder->Driver.Reset();

		if (FParse::Param(FCommandLine::Get(), TEXT("ScenoExitWhenDone")))
		{
			FPlatformMisc::RequestExitWithStatus(false, 0);
		}
	}

	void StartOscMeasurement(const TArray<FString>& Args)
	{
		if (FindGameWorldForProtocols() == nullptr)
		{
			UE_LOG(LogScenoProtocol, Warning, TEXT("[ScenoProtocol] Mesure OSC : lancer en mode jeu (-game)."));
			return;
		}

		TUniquePtr<FScenoOscMeasurement>& Holder = FScenoOscMeasurement::Get();
		if (Holder.IsValid() && Holder->bActive)
		{
			UE_LOG(LogScenoProtocol, Warning, TEXT("[ScenoProtocol] Mesure OSC deja en cours."));
			return;
		}

		const int32 Count = Args.Num() > 0 ? FMath::Max(1, FCString::Atoi(*Args[0])) : 2000;
		const int32 Port = Args.Num() > 1 ? FCString::Atoi(*Args[1]) : 9300;

		Holder = MakeUnique<FScenoOscMeasurement>();
		Holder->Driver = MakeShared<FScenoOscDriver>();

		FScenoDriverConfig Config;
		Config.Port = Port;
		Config.Extra.Add(TEXT("map"), TEXT("/sceno/fixture/1/dimmer=Fixture1.Dimmer;/sceno/fixture/2/dimmer=Fixture2.Dimmer"));

		FString Error;
		if (!Holder->Driver->Start(Config, Error))
		{
			UE_LOG(LogScenoProtocol, Error, TEXT("[ScenoProtocol] Mesure OSC : demarrage impossible (%s)."), *Error);
			Holder.Reset();
			return;
		}

		// Rien ne doit bloquer : on ne s'abonne pas, on lit seulement les compteurs du driver.
		Holder->bActive = true;
		Holder->StartSeconds = FPlatformTime::Seconds();
		Holder->Sender = MakeUnique<FScenoOscSenderThread>(Count, Port);
		Holder->SenderThread = FRunnableThread::Create(Holder->Sender.Get(), TEXT("ScenoOscTx"), 0, TPri_Normal);

		// Duree = envoi (1 ms par message) + marge de drainage.
		Holder->Duration = Count * 0.001f + 1.0f;

		UE_LOG(LogScenoProtocol, Display,
			TEXT("[ScenoProtocol] Mesure OSC demarree : %d messages vers UDP %d."), Count, Port);

		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float) -> bool
		{
			TUniquePtr<FScenoOscMeasurement>& Current = FScenoOscMeasurement::Get();
			if (!Current.IsValid() || !Current->bActive)
			{
				return false;
			}
			if ((FPlatformTime::Seconds() - Current->StartSeconds) >= Current->Duration)
			{
				ReportOscMeasurement();
				return false;
			}
			return true;
		}), 0.2f);
	}

	void LogProtocolStatus(const TArray<FString>& Args)
	{
		UScenoProtocolRegistry* Registry = FindRegistry();
		if (Registry != nullptr)
		{
			const TArray<FName> Ids = Registry->GetDriverIds();
			UE_LOG(LogScenoProtocol, Display, TEXT("[ScenoProtocol] Registre : %d driver(s)."), Ids.Num());
			for (const FName& Id : Ids)
			{
				const TSharedPtr<IScenoProtocolDriver> Driver = Registry->GetCore().FindDriver(Id);
				const FString State = Driver.IsValid() ? ScenoDriverStateName(Driver->GetState()) : TEXT("?");
				const int32 Capabilities = Registry->GetCore().GetCapabilitiesOf(Id).Num();
				UE_LOG(LogScenoProtocol, Display, TEXT("[ScenoProtocol]   %s etat=%s capacites=%d"),
					*Id.ToString(), *State, Capabilities);
			}
			return;
		}

		// Pas de partie en cours : on liste les fabriques disponibles (plugins charges).
		const TArray<FName> Factories = ScenoProtocols::GetFactoryIds();
		UE_LOG(LogScenoProtocol, Display, TEXT("[ScenoProtocol] Aucune partie : %d fabrique(s) de plugin disponible(s)."), Factories.Num());
		for (const FName& Id : Factories)
		{
			UE_LOG(LogScenoProtocol, Display, TEXT("[ScenoProtocol]   fabrique %s"), *Id.ToString());
		}
	}

	/** Auto-test CITP : injecte un PInf synthetique et verifie la decouverte. */
	void RunCitpSelfTest(const TArray<FString>& Args)
	{
		FScenoCitpDriver Driver;

		uint8 Packet[256];
		const int32 Size = FScenoCitpParser::BuildPeerInfo(Packet, sizeof(Packet), 7, TEXT("ScenoMediaTest"));
		FScenoCitpMessage Message;
		if (!FScenoCitpParser::Parse(Packet, Size, Message))
		{
			UE_LOG(LogScenoProtocol, Error, TEXT("[ScenoProtocol] CITP : paquet de test invalide."));
			return;
		}

		Driver.HandleMessage(Message, TEXT("127.0.0.1"), FPlatformTime::Seconds());
		const TArray<FScenoCitpServer> Servers = Driver.GetServers();

		UE_LOG(LogScenoProtocol, Display,
			TEXT("[ScenoProtocol] CITP AUTO-TEST serveurs=%d messages=%llu capacites=%d"),
			Servers.Num(), Driver.GetMessageCount(), Driver.GetCapabilities().Num());
		for (const FScenoCitpServer& Server : Servers)
		{
			UE_LOG(LogScenoProtocol, Display, TEXT("[ScenoProtocol]   serveur '%s' couche=%d adresse=%s"),
				*Server.Name, Server.LayerId, *Server.Address);
		}

		if (FParse::Param(FCommandLine::Get(), TEXT("ScenoExitWhenDone")))
		{
			FPlatformMisc::RequestExitWithStatus(false, 0);
		}
	}

	FAutoConsoleCommand ScenoProtocolStatusCommand(
		TEXT("Sceno.ProtocolStatus"),
		TEXT("Affiche les drivers/fabriques de protocole et leurs capacites."),
		FConsoleCommandWithArgsDelegate::CreateStatic(&LogProtocolStatus));

	FAutoConsoleCommand ScenoProtocolMeasureOscCommand(
		TEXT("Sceno.MeasureOsc"),
		TEXT("Mesure OSC : Sceno.MeasureOsc <messages> [port]."),
		FConsoleCommandWithArgsDelegate::CreateStatic(&StartOscMeasurement));

	FAutoConsoleCommand ScenoProtocolCitpSelfTestCommand(
		TEXT("Sceno.CitpSelfTest"),
		TEXT("Auto-test CITP : injecte un PInf synthetique et liste les serveurs decouverts."),
		FConsoleCommandWithArgsDelegate::CreateStatic(&RunCitpSelfTest));
}
