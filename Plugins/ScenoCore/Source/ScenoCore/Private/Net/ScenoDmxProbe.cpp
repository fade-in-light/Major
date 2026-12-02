// Copyright Epic Games, Inc. All Rights Reserved.

#include "CoreMinimal.h"
#include "ScenoLogs.h"

#include "Containers/Ticker.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/Engine.h"
#include "Engine/StaticMesh.h"
#include "Engine/StaticMeshActor.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Pawn.h"
#include "GameFramework/PlayerController.h"
#include "HAL/FileManager.h"
#include "HAL/Runnable.h"
#include "HAL/RunnableThread.h"
#include "Interfaces/IPv4/IPv4Address.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Net/ArtNetReceiver.h"
#include "Net/ScenoDmxLog.h"
#include "Net/SacnReceiver.h"
#include "Sockets.h"
#include "SocketSubsystem.h"
#include "UScenoDmxSubsystem.h"
#include "UScenoLaserComponent.h"
#include "UnrealClient.h"

namespace
{
	/** Adresse de boucle locale utilisee par le banc de mesure. */
	const TCHAR* LoopbackAddress = TEXT("127.0.0.1");

	/** Trouve le monde de jeu courant (celui qui heberge le sous-systeme DMX). */
	UWorld* FindGameWorld()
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

	/**
	 * Emetteur DMX de test : envoie N univers a Hz pendant une duree donnee sur la boucle
	 * locale, avec des numeros de sequence incrementaux (permet de compter les pertes).
	 */
	class FScenoDmxSenderThread : public FRunnable
	{
	public:
		FScenoDmxSenderThread(EScenoDmxProtocol InProtocol, int32 InFirstUniverse, int32 InUniverses,
			float InHz, float InDuration, bool bInAnimate = false)
			: Protocol(InProtocol)
			, FirstUniverse(InFirstUniverse)
			, Universes(InUniverses)
			, Hz(InHz)
			, Duration(InDuration)
			, bAnimate(bInAnimate)
		{
		}

		virtual ~FScenoDmxSenderThread() override
		{
			delete Thread;
			Thread = nullptr;
		}

		void StartThread()
		{
			Thread = FRunnableThread::Create(this, TEXT("ScenoDmxTx"), 0, TPri_Normal);
		}

		virtual void Stop() override { bStop.store(true, std::memory_order_relaxed); }

		virtual bool Init() override { return true; }

		virtual uint32 Run() override
		{
			ISocketSubsystem* SocketSubsystem = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
			if (SocketSubsystem == nullptr)
			{
				return 1;
			}

			Socket = SocketSubsystem->CreateSocket(NAME_DGram, TEXT("ScenoDmxTx"), true);
			if (Socket == nullptr)
			{
				return 2;
			}
			Socket->SetNonBlocking(true);

			TSharedRef<FInternetAddr> Destination = SocketSubsystem->CreateInternetAddr();
			bool bValidAddress = false;
			Destination->SetIp(LoopbackAddress, bValidAddress);
			Destination->SetPort(Protocol == EScenoDmxProtocol::Sacn ? FScenoSacnParser::Port : FScenoArtNetParser::Port);

			uint8 Packet[1024];
			uint8 Slots[FScenoDmxUniverse::MaxSlots];
			for (int32 Index = 0; Index < FScenoDmxUniverse::MaxSlots; ++Index)
			{
				Slots[Index] = static_cast<uint8>(Index & 0xFF);
			}

			const double Start = FPlatformTime::Seconds();
			double NextFrame = Start;
			uint32 Frame = 0;

			while (!bStop.load(std::memory_order_relaxed) && (FPlatformTime::Seconds() - Start) < Duration)
			{
				// Mode anime (demonstration) : chaque canal oscille a sa propre frequence.
				if (bAnimate)
				{
					const double Elapsed = FPlatformTime::Seconds() - Start;
					// Balayage triangulaire (periode 16 s, decalage par canal) : les captures a
					// deux instants eloignes montrent des valeurs nettement differentes.
					for (int32 Slot = 0; Slot < FScenoDmxUniverse::MaxSlots; ++Slot)
					{
						const double Phase = (Slot % 4) * 0.25;
						const double Cycle = FMath::Fmod(Elapsed / 16.0 + Phase, 1.0);
						const double Triangle = Cycle < 0.5 ? Cycle * 2.0 : (1.0 - Cycle) * 2.0;
						Slots[Slot] = static_cast<uint8>(FMath::Clamp(Triangle * 255.0, 0.0, 255.0));
					}
				}

				for (int32 Index = 0; Index < Universes; ++Index)
				{
					const int32 Universe = FirstUniverse + Index;
					const uint32 Sequence = (Frame + 1) & 0xFF;

					int32 PacketSize = 0;
					if (Protocol == EScenoDmxProtocol::Sacn)
					{
						PacketSize = FScenoSacnParser::Build(Packet, sizeof(Packet), Universe, Slots,
							FScenoDmxUniverse::MaxSlots, Sequence);
					}
					else
					{
						PacketSize = FScenoArtNetParser::BuildDmx(Packet, sizeof(Packet), Universe, Slots,
							FScenoDmxUniverse::MaxSlots, Sequence);
					}

					if (PacketSize > 0)
					{
						int32 Sent = 0;
						if (Socket->SendTo(Packet, PacketSize, Sent, *Destination))
						{
							SentPackets.fetch_add(1, std::memory_order_relaxed);
							SentBytes.fetch_add(static_cast<uint64>(Sent), std::memory_order_relaxed);
						}
					}
				}

				++Frame;
				NextFrame += 1.0 / FMath::Max(Hz, 1.f);
				const double Now = FPlatformTime::Seconds();
				if (NextFrame > Now)
				{
					FPlatformProcess::SleepNoStats(static_cast<float>(NextFrame - Now));
				}
				else
				{
					NextFrame = Now;
				}
			}

			if (Socket != nullptr)
			{
				Socket->Close();
				SocketSubsystem->DestroySocket(Socket);
				Socket = nullptr;
			}
			return 0;
		}

		uint64 GetSentPackets() const { return SentPackets.load(std::memory_order_relaxed); }
		uint64 GetSentBytes() const { return SentBytes.load(std::memory_order_relaxed); }

	private:
		EScenoDmxProtocol Protocol;
		int32 FirstUniverse;
		int32 Universes;
		float Hz;
		float Duration;
		bool bAnimate = false;
		FRunnableThread* Thread = nullptr;
		FSocket* Socket = nullptr;
		std::atomic<bool> bStop{ false };
		std::atomic<uint64> SentPackets{ 0 };
		std::atomic<uint64> SentBytes{ 0 };
	};

	/** Ecriture d'un fichier pcap (Ethernet + IPv4 + UDP) pour les tests de rejeu. */
	struct FScenoPcapWriter
	{
		TArray<uint8> Bytes;

		void Begin()
		{
			Bytes.Reset();
			AppendU32(0xA1B2C3D4); // magic, little endian
			AppendU16(2);          // version majeure
			AppendU16(4);          // version mineure
			AppendU32(0);          // thiszone
			AppendU32(0);          // sigfigs
			AppendU32(65535);      // snaplen
			AppendU32(1);          // linktype = Ethernet
		}

		void AddUdp(const uint8* Payload, int32 PayloadSize, int32 SrcPort, int32 DstPort,
			uint8 DstMacLast, double TimestampSeconds)
		{
			const int32 FrameSize = 14 + 20 + 8 + PayloadSize;

			// En-tete de paquet pcap.
			const uint32 Seconds = static_cast<uint32>(TimestampSeconds);
			const uint32 Micros = static_cast<uint32>((TimestampSeconds - Seconds) * 1000000.0);
			AppendU32(Seconds);
			AppendU32(Micros);
			AppendU32(static_cast<uint32>(FrameSize));
			AppendU32(static_cast<uint32>(FrameSize));

			// Ethernet.
			const uint8 DstMac[6] = { 0x01, 0x00, 0x5E, 0x7F, 0x00, DstMacLast };
			const uint8 SrcMac[6] = { 0x02, 0x53, 0x63, 0x65, 0x6E, 0x6F };
			Bytes.Append(DstMac, 6);
			Bytes.Append(SrcMac, 6);
			AppendU16(0x0800);

			// IPv4 (total length, pas de checksum : 0 est tolere a la lecture).
			const int32 IpTotal = 20 + 8 + PayloadSize;
			const uint8 IpHeader[20] = {
				0x45, 0x00,
				static_cast<uint8>((IpTotal >> 8) & 0xFF), static_cast<uint8>(IpTotal & 0xFF),
				0x00, 0x00, 0x40, 0x00, 0x40, 17, 0x00, 0x00,
				10, 0, 0, 1,
				239, 255, 0, DstMacLast
			};
			Bytes.Append(IpHeader, 20);

			// UDP.
			AppendU16(static_cast<uint16>(SrcPort));
			AppendU16(static_cast<uint16>(DstPort));
			AppendU16(static_cast<uint16>(8 + PayloadSize));
			AppendU16(0);

			Bytes.Append(Payload, PayloadSize);
		}

		bool Save(const FString& Path) const
		{
			return FFileHelper::SaveArrayToFile(Bytes, *Path);
		}

	private:
		void AppendU16(uint16 Value)
		{
			Bytes.Add(static_cast<uint8>(Value & 0xFF));
			Bytes.Add(static_cast<uint8>((Value >> 8) & 0xFF));
		}

		void AppendU32(uint32 Value)
		{
			Bytes.Add(static_cast<uint8>(Value & 0xFF));
			Bytes.Add(static_cast<uint8>((Value >> 8) & 0xFF));
			Bytes.Add(static_cast<uint8>((Value >> 16) & 0xFF));
			Bytes.Add(static_cast<uint8>((Value >> 24) & 0xFF));
		}
	};

	FORCEINLINE uint32 ReadLE32(const uint8* Data)
	{
		return static_cast<uint32>(Data[0]) | (static_cast<uint32>(Data[1]) << 8) |
			(static_cast<uint32>(Data[2]) << 16) | (static_cast<uint32>(Data[3]) << 24);
	}

	/** Resultat d'un rejeu de capture. */
	struct FScenoReplayResult
	{
		int32 Packets = 0;
		int32 Accepted = 0;
		int32 Rejected = 0;
		int32 Universes = 0;
		uint32 LostSequences = 0;
	};

	FScenoReplayResult ReplayCapture(const FString& Path, EScenoDmxProtocol Protocol, FString& OutError)
	{
		FScenoReplayResult Result;

		TArray<uint8> FileBytes;
		if (!FFileHelper::LoadFileToArray(FileBytes, *Path))
		{
			OutError = FString::Printf(TEXT("capture illisible : %s"), *Path);
			return Result;
		}
		if (FileBytes.Num() < 24)
		{
			OutError = TEXT("fichier trop court pour un pcap");
			return Result;
		}

		FScenoDmxBuffer Buffer;
		int32 Offset = 24; // en-tete pcap global
		const int32 FirstUniverse = 1;

		while (Offset + 16 <= FileBytes.Num())
		{
			const uint32 InclLen = ReadLE32(FileBytes.GetData() + Offset + 8);
			Offset += 16;

			if (InclLen == 0 || Offset + static_cast<int32>(InclLen) > FileBytes.Num())
			{
				break;
			}

			const uint8* Frame = FileBytes.GetData() + Offset;
			constexpr int32 UdpPayloadOffset = 14 + 20 + 8;
			if (static_cast<int32>(InclLen) > UdpPayloadOffset)
			{
				const uint8* Payload = Frame + UdpPayloadOffset;
				const int32 PayloadSize = static_cast<int32>(InclLen) - UdpPayloadOffset;
				++Result.Packets;

				if (Protocol == EScenoDmxProtocol::Sacn)
				{
					FScenoSacnDatagram Datagram;
					if (FScenoSacnParser::Parse(Payload, PayloadSize, Datagram))
					{
						++Result.Accepted;
						Buffer.Write(Datagram.Universe - FirstUniverse, Datagram.Slots, Datagram.NumSlots,
							Datagram.Sequence, EScenoDmxProtocol::Sacn, 0.0);
					}
					else
					{
						++Result.Rejected;
					}
				}
				else
				{
					FScenoArtNetDatagram Datagram;
					if (FScenoArtNetParser::Parse(Payload, PayloadSize, Datagram))
					{
						++Result.Accepted;
						Buffer.Write(Datagram.PortAddress - FirstUniverse, Datagram.Slots, Datagram.NumSlots,
							Datagram.Sequence, EScenoDmxProtocol::ArtNet, 0.0);
					}
					else
					{
						++Result.Rejected;
					}
				}
			}

			Offset += static_cast<int32>(InclLen);
		}

		Result.Universes = Buffer.GetValidUniverseCount();
		Result.LostSequences = Buffer.GetLostSequenceCount();
		return Result;
	}

	/** Etat du banc de mesure en cours. */
	struct FScenoDmxMeasurement
	{
		bool bActive = false;
		EScenoDmxProtocol Protocol = EScenoDmxProtocol::Sacn;
		double StartSeconds = 0.0;
		float Duration = 0.0f;
		int32 Universes = 0;
		float Hz = 0.0f;
		TUniquePtr<FScenoDmxSenderThread> Sender;

		static TUniquePtr<FScenoDmxMeasurement>& Get()
		{
			static TUniquePtr<FScenoDmxMeasurement> Instance;
			return Instance;
		}
	};

	void ReportMeasurement()
	{
		TUniquePtr<FScenoDmxMeasurement>& Holder = FScenoDmxMeasurement::Get();
		if (!Holder.IsValid() || !Holder->bActive)
		{
			return;
		}

		FScenoDmxMeasurement& Measurement = *Holder;
		Measurement.bActive = false;

		UScenoDmxSubsystem* Subsystem = nullptr;
		if (UWorld* World = FindGameWorld())
		{
			Subsystem = World->GetSubsystem<UScenoDmxSubsystem>();
		}

		const uint64 Sent = Measurement.Sender.IsValid() ? Measurement.Sender->GetSentPackets() : 0;
		const uint64 SentBytes = Measurement.Sender.IsValid() ? Measurement.Sender->GetSentBytes() : 0;
		Measurement.Sender.Reset();

		if (Subsystem == nullptr)
		{
			UE_LOG(LogScenoPatch, Error, TEXT("[ScenoDmx] Mesure terminee sans sous-systeme DMX."));
			return;
		}

		const FScenoDmxStats Stats = Subsystem->GetStats();
		const uint64 Received = Stats.ReceivedPackets;
		const double LossPercent = Sent > 0 ? (100.0 * static_cast<double>(Sent - FMath::Min(Sent, Received)) / static_cast<double>(Sent)) : 0.0;

		UE_LOG(LogScenoPatch, Display,
			TEXT("[ScenoDmx] RESULTAT protocole=%s duree=%.1fs univers=%d hz=%.0f envoyes=%llu octets_envoyes=%llu recus=%llu ")
			TEXT("perte=%.3f%% pertes_seq=%u malformes=%llu lectures_dechirees=%llu appliquees_modele=%llu appliquees_scene=%llu ")
			TEXT("univers_servis=%d latence_modele_moy=%.3fms p99=%.3fms max=%.3fms ")
			TEXT("latence_scene_moy=%.2fms p99=%.2fms max=%.2fms cibles=%d cpu_sacn=%.2f%% cpu_artnet=%.2f%%"),
			ScenoDmx::ProtocolName(Measurement.Protocol), Measurement.Duration, Measurement.Universes, Measurement.Hz,
			Sent, SentBytes, Received, LossPercent, Stats.LostSequences, Stats.MalformedPackets, Stats.TornReads,
			Stats.ModelAppliedFrames, Stats.SceneAppliedFrames, Stats.UniversesWithData,
			Stats.ModelLatencyMeanMs, Stats.ModelLatencyP99Ms, Stats.ModelLatencyMaxMs,
			Stats.MeanLatencyMs, Stats.P99LatencyMs, Stats.MaxLatencyMs, Stats.BoundTargets,
			Stats.ReceiverCpuSacn * 100.f, Stats.ReceiverCpuArtNet * 100.f);

		if (FParse::Param(FCommandLine::Get(), TEXT("ScenoExitWhenDone")))
		{
			FPlatformMisc::RequestExitWithStatus(false, 0);
		}
	}

	void StartMeasurement(const TArray<FString>& Args)
	{
		if (FScenoDmxMeasurement::Get().IsValid() && FScenoDmxMeasurement::Get()->bActive)
		{
			UE_LOG(LogScenoPatch, Warning, TEXT("[ScenoDmx] Mesure deja en cours."));
			return;
		}

		const EScenoDmxProtocol Protocol = (Args.Num() > 0 && Args[0].ToLower() == TEXT("artnet"))
			? EScenoDmxProtocol::ArtNet : EScenoDmxProtocol::Sacn;
		const float Duration = Args.Num() > 1 ? FCString::Atof(*Args[1]) : 10.f;
		const int32 Universes = Args.Num() > 2 ? FCString::Atoi(*Args[2]) : 32;
		const float Hz = Args.Num() > 3 ? FCString::Atof(*Args[3]) : 60.f;

		UWorld* World = FindGameWorld();
		UScenoDmxSubsystem* Subsystem = World != nullptr ? World->GetSubsystem<UScenoDmxSubsystem>() : nullptr;
		if (Subsystem == nullptr)
		{
			UE_LOG(LogScenoPatch, Error, TEXT("[ScenoDmx] Aucun monde de jeu (lancer avec -game) : mesure impossible."));
			return;
		}

		Subsystem->ResetStats();
		if (!Subsystem->StartReceivers())
		{
			UE_LOG(LogScenoPatch, Error, TEXT("[ScenoDmx] Recepteurs non demarres : mesure annulee."));
			return;
		}

		TUniquePtr<FScenoDmxMeasurement>& Holder = FScenoDmxMeasurement::Get();
		Holder = MakeUnique<FScenoDmxMeasurement>();
		Holder->bActive = true;
		Holder->Protocol = Protocol;
		Holder->StartSeconds = FPlatformTime::Seconds();
		Holder->Duration = Duration;
		Holder->Universes = FMath::Clamp(Universes, 1, FScenoDmxBuffer::MaxUniverses);
		Holder->Hz = FMath::Max(Hz, 1.f);
		Holder->Sender = MakeUnique<FScenoDmxSenderThread>(Protocol, 1, Holder->Universes, Holder->Hz, Duration);
		Holder->Sender->StartThread();

		UE_LOG(LogScenoPatch, Display,
			TEXT("[ScenoDmx] Mesure demarree : %s, %d univers, %.0f Hz, %.1f s (boucle locale)."),
			ScenoDmx::ProtocolName(Protocol), Holder->Universes, Holder->Hz, Duration);

		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float) -> bool
		{
			TUniquePtr<FScenoDmxMeasurement>& Current = FScenoDmxMeasurement::Get();
			if (!Current.IsValid() || !Current->bActive)
			{
				return false;
			}
			// Marge de 2 s apres la fin de l'emission pour laisser appliquer les dernieres trames.
			if ((FPlatformTime::Seconds() - Current->StartSeconds) >= (Current->Duration + 2.0))
			{
				ReportMeasurement();
				return false;
			}
			return true;
		}), 0.5f);
	}

	void LogDmxStatus(const TArray<FString>& Args)
	{
		UWorld* World = FindGameWorld();
		UScenoDmxSubsystem* Subsystem = World != nullptr ? World->GetSubsystem<UScenoDmxSubsystem>() : nullptr;
		if (Subsystem == nullptr)
		{
			UE_LOG(LogScenoPatch, Warning, TEXT("[ScenoDmx] Aucun sous-systeme DMX dans ce monde."));
			return;
		}

		const FScenoDmxStats Stats = Subsystem->GetStats();
		UE_LOG(LogScenoPatch, Display,
			TEXT("[ScenoDmx] Etat : reception=%s univers=%d cibles=%d appliquees_modele=%llu appliquees_scene=%llu recus=%llu ")
			TEXT("pertes_seq=%u malformes=%llu latence_modele moy=%.3fms p99=%.3fms max=%.3fms ")
			TEXT("latence_scene dernier=%.2fms moy=%.2fms p99=%.2fms max=%.2fms"),
			Subsystem->AreReceiversRunning() ? TEXT("active") : TEXT("arretee"),
			Stats.UniversesWithData, Stats.BoundTargets, Stats.ModelAppliedFrames, Stats.SceneAppliedFrames,
			Stats.ReceivedPackets, Stats.LostSequences, Stats.MalformedPackets,
			Stats.ModelLatencyMeanMs, Stats.ModelLatencyP99Ms, Stats.ModelLatencyMaxMs,
			Stats.LastLatencyMs, Stats.MeanLatencyMs, Stats.P99LatencyMs, Stats.MaxLatencyMs);
	}

	/** Genere les captures de reference (Ethernet + IPv4 + UDP, linktype 1). */
	void GenerateDmxCaptures(const TArray<FString>& Args)
	{
		const int32 Universes = 32;
		const int32 Frames = 120; // 2 s a 60 Hz
		const FString Directory = FPaths::Combine(FPaths::ProjectDir(), TEXT("Tests/Protocols"));
		IFileManager::Get().MakeDirectory(*Directory, true);

		uint8 Packet[1024];
		uint8 Slots[FScenoDmxUniverse::MaxSlots];
		for (int32 Index = 0; Index < FScenoDmxUniverse::MaxSlots; ++Index)
		{
			Slots[Index] = static_cast<uint8>(Index & 0xFF);
		}

		// sACN.
		{
			FScenoPcapWriter Writer;
			Writer.Begin();
			for (int32 Frame = 0; Frame < Frames; ++Frame)
			{
				for (int32 Index = 0; Index < Universes; ++Index)
				{
					const int32 Universe = Index + 1;
					const uint32 Sequence = (Frame + 1) & 0xFF;
					const int32 Size = FScenoSacnParser::Build(Packet, sizeof(Packet), Universe, Slots,
						FScenoDmxUniverse::MaxSlots, Sequence);
					if (Size > 0)
					{
						Writer.AddUdp(Packet, Size, 60000 + Index, FScenoSacnParser::Port,
							static_cast<uint8>(Universe & 0xFF), static_cast<double>(Frame) / 60.0);
					}
				}
			}
			const FString Path = FPaths::Combine(Directory, TEXT("sceno_sacn_32univers_60hz.pcap"));
			if (Writer.Save(Path))
			{
				UE_LOG(LogScenoPatch, Display, TEXT("[ScenoDmx] Capture sACN ecrite : %s (%d paquets, %d octets)."),
					*Path, Frames * Universes, Writer.Bytes.Num());
			}
		}

		// Art-Net.
		{
			FScenoPcapWriter Writer;
			Writer.Begin();
			for (int32 Frame = 0; Frame < Frames; ++Frame)
			{
				for (int32 Index = 0; Index < Universes; ++Index)
				{
					const int32 PortAddress = Index + 1;
					const uint32 Sequence = (Frame + 1) & 0xFF;
					const int32 Size = FScenoArtNetParser::BuildDmx(Packet, sizeof(Packet), PortAddress, Slots,
						FScenoDmxUniverse::MaxSlots, Sequence);
					if (Size > 0)
					{
						Writer.AddUdp(Packet, Size, 61000 + Index, FScenoArtNetParser::Port,
							static_cast<uint8>(PortAddress & 0xFF), static_cast<double>(Frame) / 60.0);
					}
				}
			}
			const FString Path = FPaths::Combine(Directory, TEXT("sceno_artnet_32univers_60hz.pcap"));
			if (Writer.Save(Path))
			{
				UE_LOG(LogScenoPatch, Display, TEXT("[ScenoDmx] Capture Art-Net ecrite : %s (%d paquets, %d octets)."),
					*Path, Frames * Universes, Writer.Bytes.Num());
			}
		}

		if (FParse::Param(FCommandLine::Get(), TEXT("ScenoExitWhenDone")))
		{
			FPlatformMisc::RequestExitWithStatus(false, 0);
		}
	}

	/** Rejoue une capture pcap a travers les parseurs (test hors ligne). */
	void ReplayDmxCapture(const TArray<FString>& Args)
	{
		if (Args.Num() < 1)
		{
			UE_LOG(LogScenoPatch, Warning, TEXT("[ScenoDmx] Usage : Sceno.ReplayDmxCapture <fichier.pcap>."));
			return;
		}

		FString Path = Args[0];
		if (!FPaths::FileExists(Path))
		{
			Path = FPaths::Combine(FPaths::ProjectDir(), Args[0]);
		}

		const EScenoDmxProtocol Protocol = (Args.Num() > 1 && Args[1].ToLower() == TEXT("artnet"))
			? EScenoDmxProtocol::ArtNet : EScenoDmxProtocol::Sacn;

		FString Error;
		const FScenoReplayResult Result = ReplayCapture(Path, Protocol, Error);
		if (!Error.IsEmpty())
		{
			UE_LOG(LogScenoPatch, Error, TEXT("[ScenoDmx] %s"), *Error);
			return;
		}

		UE_LOG(LogScenoPatch, Display,
			TEXT("[ScenoDmx] REJEU %s : paquets=%d acceptes=%d rejetes=%d univers=%d pertes_seq=%u."),
			ScenoDmx::ProtocolName(Protocol), Result.Packets, Result.Accepted, Result.Rejected,
			Result.Universes, Result.LostSequences);

		if (FParse::Param(FCommandLine::Get(), TEXT("ScenoExitWhenDone")))
		{
			FPlatformMisc::RequestExitWithStatus(false, 0);
		}
	}

	/** Pose courante d'un laser : pan et tilt se composent au lieu de s'ecraser. */
	struct FScenoLaserPose
	{
		FRotator Base = FRotator::ZeroRotator;
		float PanDeg = 0.f;
		float TiltDeg = 0.f;
	};

	/** Etat de la demonstration « DMX -> acteurs ». */
	struct FScenoDmxDemo
	{
		bool bActive = false;
		double StartSeconds = 0.0;
		float Duration = 0.0f;
		bool bCapturedLow = false;
		bool bCapturedHigh = false;
		TUniquePtr<FScenoDmxSenderThread> Sender;
		TArray<FName> Targets;
		/** Acteurs pilotes, pour relever leur etat reel a la capture. */
		TArray<TWeakObjectPtr<AActor>> Actors;

		static TUniquePtr<FScenoDmxDemo>& Get()
		{
			static TUniquePtr<FScenoDmxDemo> Instance;
			return Instance;
		}
	};

	/** Place la camera de jeu au point de vue de mesure (au-dessus de la scene). */
	void FrameDemoCamera(UWorld* World)
	{
		if (World == nullptr)
		{
			return;
		}
		APlayerController* PlayerController = World->GetFirstPlayerController();
		if (PlayerController == nullptr)
		{
			return;
		}

		const FVector ViewLocation(0.f, -900.f, 7000.f);
		const FRotator ViewRotation(-78.f, 90.f, 0.f);

		APawn* Pawn = PlayerController->GetPawn();
		if (Pawn == nullptr)
		{
			Pawn = World->SpawnActor<APawn>(APawn::StaticClass(), ViewLocation, ViewRotation);
			if (Pawn != nullptr)
			{
				PlayerController->Possess(Pawn);
			}
		}

		if (Pawn != nullptr)
		{
			Pawn->SetActorLocationAndRotation(ViewLocation, ViewRotation, false, nullptr, ETeleportType::TeleportPhysics);
			PlayerController->SetControlRotation(ViewRotation);
			PlayerController->SetViewTarget(Pawn);
		}
	}

	/**
	 * Demonstration : branche 4 canaux DMX par laser (pan, tilt, taille de point, puissance)
	 * sur les vrais acteurs de la scene, puis fait balayer les valeurs.
	 */
	void StartDmxDemo(const TArray<FString>& Args)
	{
		TUniquePtr<FScenoDmxDemo>& Holder = FScenoDmxDemo::Get();
		if (Holder.IsValid() && Holder->bActive)
		{
			UE_LOG(LogScenoPatch, Warning, TEXT("[ScenoDmx] Demonstration deja en cours."));
			return;
		}

		UWorld* World = FindGameWorld();
		UScenoDmxSubsystem* Subsystem = World != nullptr ? World->GetSubsystem<UScenoDmxSubsystem>() : nullptr;
		if (Subsystem == nullptr)
		{
			UE_LOG(LogScenoPatch, Error, TEXT("[ScenoDmx] Aucun monde de jeu : demonstration impossible."));
			return;
		}

		const float Duration = Args.Num() > 0 ? FCString::Atof(*Args[0]) : 24.f;

		// Rassemble les lasers de la scene (acteurs reels de la carte).
		TArray<UScenoLaserComponent*> Lasers;
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			if (UScenoLaserComponent* Laser = It->FindComponentByClass<UScenoLaserComponent>())
			{
				Lasers.Add(Laser);
			}
		}
		Lasers.Sort([](const UScenoLaserComponent& A, const UScenoLaserComponent& B)
		{
			return A.GetName() < B.GetName();
		});

		if (Lasers.Num() == 0)
		{
			UE_LOG(LogScenoPatch, Error, TEXT("[ScenoDmx] Aucun UScenoLaserComponent dans la carte : rien a piloter."));
			return;
		}

		Subsystem->ClearPatch();
		Subsystem->ResetStats();

		Holder = MakeUnique<FScenoDmxDemo>();
		Holder->bActive = true;
		Holder->StartSeconds = FPlatformTime::Seconds();
		Holder->Duration = FMath::Max(Duration, 4.f);

		const int32 BoundLasers = FMath::Min(Lasers.Num(), 4);
		for (int32 Index = 0; Index < BoundLasers; ++Index)
		{
			UScenoLaserComponent* Laser = Lasers[Index];
			AActor* Owner = Laser->GetOwner();
			if (Owner == nullptr)
			{
				continue;
			}

			const int32 BaseAddress = 1 + Index * 4;
			const FRotator BaseRotation = Owner->GetActorRotation();
			const TWeakObjectPtr<UScenoLaserComponent> WeakLaser = Laser;
			const TWeakObjectPtr<AActor> WeakOwner = Owner;

			// Quatre canaux par laser : pan, tilt, taille des points, puissance.
			auto BindChannel = [&](int32 Offset, const TCHAR* Suffix, TFunction<void(uint8)> Apply)
			{
				const FName Target(*FString::Printf(TEXT("Laser%d.%s"), Index + 1, Suffix));
				Subsystem->MapChannel(1, BaseAddress + Offset, Target);
				Subsystem->BindTarget(Target, MoveTemp(Apply));
				Holder->Targets.Add(Target);
			};

			// Pan et tilt se composent : chaque canal met a jour sa part, puis la pose complete
			// (base + pan + tilt) est appliquee d'un coup.
			const TSharedRef<FScenoLaserPose> Pose = MakeShared<FScenoLaserPose>();
			Pose->Base = BaseRotation;
			auto ApplyPose = [WeakOwner, Pose]()
			{
				if (AActor* Actor = WeakOwner.Get())
				{
					Actor->SetActorRotation(FRotator(
						Pose->Base.Pitch + Pose->TiltDeg,
						Pose->Base.Yaw + Pose->PanDeg,
						Pose->Base.Roll));
				}
			};

			BindChannel(0, TEXT("Pan"), [Pose, ApplyPose](uint8 Value)
			{
				Pose->PanDeg = (static_cast<float>(Value) - 127.5f) / 127.5f * 70.f;
				ApplyPose();
			});

			BindChannel(1, TEXT("Tilt"), [Pose, ApplyPose](uint8 Value)
			{
				Pose->TiltDeg = (static_cast<float>(Value) - 127.5f) / 127.5f * 35.f;
				ApplyPose();
			});

			// 20..90 cm : les points restent visibles a la capture, quelle que soit la valeur.
			BindChannel(2, TEXT("PointSize"), [WeakLaser](uint8 Value)
			{
				if (UScenoLaserComponent* Target = WeakLaser.Get())
				{
					Target->PointSizeCm = 20.f + static_cast<float>(Value) / 255.f * 70.f;
					Target->SetFrame(Target->CurrentFrame);
				}
			});

			// Puissance 0..6 W.
			BindChannel(3, TEXT("Power"), [WeakLaser](uint8 Value)
			{
				if (UScenoLaserComponent* Target = WeakLaser.Get())
				{
					Target->PowerWatts = static_cast<float>(Value) / 255.f * 6.f;
					Target->ApplyLaser();
				}
			});

			Holder->Actors.Add(WeakOwner);
		}

		// Acteur de demonstration : un cube pose au centre, pilote par DMX (position et echelle).
		{
			AStaticMeshActor* DemoCube = nullptr;
			for (TActorIterator<AStaticMeshActor> It(World); It; ++It)
			{
				if (It->GetActorNameOrLabel() == TEXT("DMXTestCube"))
				{
					DemoCube = *It;
					break;
				}
			}

			if (DemoCube == nullptr)
			{
				FActorSpawnParameters SpawnParams;
				SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
				DemoCube = World->SpawnActor<AStaticMeshActor>(AStaticMeshActor::StaticClass(),
					FVector(0.f, 0.f, 400.f), FRotator::ZeroRotator, SpawnParams);
			}

			if (DemoCube != nullptr)
			{
#if WITH_EDITOR
				// Label d'editeur : l'API n'existe pas en runtime (WITH_EDITOR=0).
				DemoCube->SetActorLabel(TEXT("DMXTestCube"));
#endif
				if (UStaticMeshComponent* MeshComponent = DemoCube->GetStaticMeshComponent())
				{
					MeshComponent->SetMobility(EComponentMobility::Movable);
					if (UStaticMesh* CubeMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")))
					{
						MeshComponent->SetStaticMesh(CubeMesh);
					}
					MeshComponent->SetWorldScale3D(FVector(3.f));
				}

				const TWeakObjectPtr<AStaticMeshActor> WeakCube = DemoCube;
				const FVector BaseLocation = DemoCube->GetActorLocation();

				const FName XTarget(TEXT("Cube.X"));
				Subsystem->MapChannel(1, 17, XTarget);
				Subsystem->BindTarget(XTarget, [WeakCube, BaseLocation](uint8 Value)
				{
					if (AStaticMeshActor* Cube = WeakCube.Get())
					{
						Cube->SetActorLocation(FVector(BaseLocation.X + (static_cast<float>(Value) - 127.5f) * 10.f, BaseLocation.Y, Cube->GetActorLocation().Z));
					}
				});
				Holder->Targets.Add(XTarget);

				const FName ZTarget(TEXT("Cube.Z"));
				Subsystem->MapChannel(1, 18, ZTarget);
				Subsystem->BindTarget(ZTarget, [WeakCube, BaseLocation](uint8 Value)
				{
					if (AStaticMeshActor* Cube = WeakCube.Get())
					{
						Cube->SetActorLocation(FVector(Cube->GetActorLocation().X, BaseLocation.Y, 100.f + static_cast<float>(Value) / 255.f * 1600.f));
					}
				});
				Holder->Targets.Add(ZTarget);

				const FName ScaleTarget(TEXT("Cube.Scale"));
				Subsystem->MapChannel(1, 19, ScaleTarget);
				Subsystem->BindTarget(ScaleTarget, [WeakCube](uint8 Value)
				{
					if (AStaticMeshActor* Cube = WeakCube.Get())
					{
						if (UStaticMeshComponent* MeshComponent = Cube->GetStaticMeshComponent())
						{
							MeshComponent->SetWorldScale3D(FVector(1.f + static_cast<float>(Value) / 255.f * 9.f));
						}
					}
				});
				Holder->Targets.Add(ScaleTarget);
			}
		}

		FrameDemoCamera(World);

		if (!Subsystem->StartReceivers())
		{
			UE_LOG(LogScenoPatch, Error, TEXT("[ScenoDmx] Recepteurs non demarres : demonstration annulee."));
			Holder.Reset();
			return;
		}

		Holder->Sender = MakeUnique<FScenoDmxSenderThread>(EScenoDmxProtocol::Sacn, 1, 1, 60.f, Holder->Duration, true);
		Holder->Sender->StartThread();

		UE_LOG(LogScenoPatch, Display,
			TEXT("[ScenoDmx] Demonstration demarree : %d laser(s), %d canaux patches (univers 1), %.1f s."),
			BoundLasers, Holder->Targets.Num(), Holder->Duration);

		FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateLambda([](float) -> bool
		{
			TUniquePtr<FScenoDmxDemo>& Current = FScenoDmxDemo::Get();
			if (!Current.IsValid() || !Current->bActive)
			{
				return false;
			}

			const double Elapsed = FPlatformTime::Seconds() - Current->StartSeconds;

			if (!Current->bCapturedLow && Elapsed >= 1.0)
			{
				FScreenshotRequest::RequestScreenshot(FString(TEXT("ScenoDmxDemoA")), false, false);
				Current->bCapturedLow = true;
				UE_LOG(LogScenoPatch, Display, TEXT("[ScenoDmx] Capture A demandee (t=%.1fs)."), Elapsed);
			}

			if (!Current->bCapturedHigh && Elapsed >= Current->Duration * 0.4)
			{
				FScreenshotRequest::RequestScreenshot(FString(TEXT("ScenoDmxDemoB")), false, false);
				Current->bCapturedHigh = true;
				UE_LOG(LogScenoPatch, Display, TEXT("[ScenoDmx] Capture B demandee (t=%.1fs)."), Elapsed);
				UWorld* CaptureWorld = FindGameWorld();
				UScenoDmxSubsystem* CaptureSubsystem = CaptureWorld != nullptr
					? CaptureWorld->GetSubsystem<UScenoDmxSubsystem>() : nullptr;
				if (CaptureSubsystem != nullptr)
				{
					for (const FName& Target : Current->Targets)
					{
						UE_LOG(LogScenoPatch, Display, TEXT("[ScenoDmx] Etat cible %s = %d"),
							*Target.ToString(), CaptureSubsystem->GetTargetValue(Target));
					}
				}

				// Rotation reelle des lasers : verifie que pan et tilt se composent.
				for (const TWeakObjectPtr<AActor>& Actor : Current->Actors)
				{
					if (Actor.IsValid())
					{
						UE_LOG(LogScenoPatch, Display, TEXT("[ScenoDmx] Rotation %s = %s"),
							*Actor->GetActorNameOrLabel(), *Actor->GetActorRotation().ToString());
					}
				}
			}

			if (Elapsed < Current->Duration)
			{
				return true;
			}

			Current->bActive = false;
			Current->Sender.Reset();

			UWorld* TickWorld = FindGameWorld();
			UScenoDmxSubsystem* TickSubsystem = TickWorld != nullptr ? TickWorld->GetSubsystem<UScenoDmxSubsystem>() : nullptr;
			if (TickSubsystem != nullptr)
			{
				const FScenoDmxStats Stats = TickSubsystem->GetStats();
				UE_LOG(LogScenoPatch, Display,
					TEXT("[ScenoDmx] DEMO RESULTAT duree=%.1fs cibles=%d appliquees_modele=%llu appliquees_scene=%llu ")
					TEXT("latence_modele_moy=%.3fms p99=%.3fms max=%.3fms latence_scene_moy=%.2fms p99=%.2fms max=%.2fms"),
					Current->Duration, Stats.BoundTargets, Stats.ModelAppliedFrames, Stats.SceneAppliedFrames,
					Stats.ModelLatencyMeanMs, Stats.ModelLatencyP99Ms, Stats.ModelLatencyMaxMs,
					Stats.MeanLatencyMs, Stats.P99LatencyMs, Stats.MaxLatencyMs);

				for (const FName& Target : Current->Targets)
				{
					UE_LOG(LogScenoPatch, Display, TEXT("[ScenoDmx] DEMO cible=%s valeur_finale=%d"),
						*Target.ToString(), TickSubsystem->GetTargetValue(Target));
				}
			}

			if (FParse::Param(FCommandLine::Get(), TEXT("ScenoExitWhenDone")))
			{
				FPlatformMisc::RequestExitWithStatus(false, 0);
			}
			return false;
		}), 0.25f);
	}

	FAutoConsoleCommand ScenoDmxDemoCommand(
		TEXT("Sceno.DmxDemo"),
		TEXT("Demonstration DMX -> acteurs : Sceno.DmxDemo <secondes>."),
		FConsoleCommandWithArgsDelegate::CreateStatic(&StartDmxDemo));

	FAutoConsoleCommand ScenoMeasureDmxCommand(
		TEXT("Sceno.MeasureDmx"),
		TEXT("Mesure le stack DMX : Sceno.MeasureDmx <sacn|artnet> <secondes> <univers> <hz>."),
		FConsoleCommandWithArgsDelegate::CreateStatic(&StartMeasurement));

	FAutoConsoleCommand ScenoDmxStatusCommand(
		TEXT("Sceno.DmxStatus"),
		TEXT("Affiche l'etat du stack DMX (reception, pertes, latences)."),
		FConsoleCommandWithArgsDelegate::CreateStatic(&LogDmxStatus));

	FAutoConsoleCommand ScenoGenerateDmxCapturesCommand(
		TEXT("Sceno.GenerateDmxCaptures"),
		TEXT("Genere les captures pcap de reference dans Tests/Protocols."),
		FConsoleCommandWithArgsDelegate::CreateStatic(&GenerateDmxCaptures));

	FAutoConsoleCommand ScenoReplayDmxCaptureCommand(
		TEXT("Sceno.ReplayDmxCapture"),
		TEXT("Rejoue une capture : Sceno.ReplayDmxCapture <fichier.pcap> [sacn|artnet]."),
		FConsoleCommandWithArgsDelegate::CreateStatic(&ReplayDmxCapture));
}
