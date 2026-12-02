// Copyright Epic Games, Inc. All Rights Reserved.

#include "Net/DmxThread.h"

#include "HAL/RunnableThread.h"
#include "Interfaces/IPv4/IPv4Address.h"
#include "Sockets.h"
#include "SocketSubsystem.h"

DEFINE_LOG_CATEGORY(LogScenoDmx);

namespace
{
	/** Taille du buffer noyau : absorbe les rafales de 32 univers a 60 Hz. */
	constexpr int32 SocketReceiveBufferBytes = 2 * 1024 * 1024;
}

FScenoDmxReceiver::FScenoDmxReceiver(FScenoDmxBuffer& InBuffer, EScenoDmxProtocol InProtocol, int32 InPort)
	: Buffer(InBuffer)
	, Protocol(InProtocol)
	, Port(InPort)
{
}

FScenoDmxReceiver::~FScenoDmxReceiver()
{
	Stop();
}

bool FScenoDmxReceiver::Start(const TArray<FIPv4Address>& MulticastGroups, FString& OutError)
{
	if (Thread != nullptr)
	{
		OutError = TEXT("thread deja demarre");
		return false;
	}

	bStopRequested.store(false, std::memory_order_relaxed);
	Packets.store(0, std::memory_order_relaxed);
	Bytes.store(0, std::memory_order_relaxed);
	MalformedPackets.store(0, std::memory_order_relaxed);
	BusySeconds.store(0.0, std::memory_order_relaxed);
	WallSeconds.store(0.0, std::memory_order_relaxed);

	ISocketSubsystem* SocketSubsystem = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	if (SocketSubsystem == nullptr)
	{
		OutError = TEXT("sous-systeme de sockets indisponible");
		return false;
	}

	// Socket UDP brut : evite la dependance de liaison a FUdpSocketBuilder (NetCore).
	Socket = SocketSubsystem->CreateSocket(NAME_DGram, TEXT("ScenoDmxRx"), true);
	if (Socket == nullptr)
	{
		OutError = TEXT("creation du socket UDP impossible");
		UE_LOG(LogScenoDmx, Error, TEXT("[ScenoDmx] %s : %s"), ScenoDmx::ProtocolName(Protocol), *OutError);
		return false;
	}

	Socket->SetNonBlocking(true);

	TSharedRef<FInternetAddr> BindAddress = SocketSubsystem->CreateInternetAddr();
	BindAddress->SetAnyAddress();
	BindAddress->SetPort(Port);
	if (!Socket->Bind(*BindAddress))
	{
		OutError = FString::Printf(
			TEXT("port UDP %d indisponible (deja utilise par un autre processus ou droits insuffisants)"), Port);
		UE_LOG(LogScenoDmx, Error, TEXT("[ScenoDmx] %s : %s"), ScenoDmx::ProtocolName(Protocol), *OutError);
		SocketSubsystem->DestroySocket(Socket);
		Socket = nullptr;
		return false;
	}

	int32 ActualBufferSize = 0;
	Socket->SetReceiveBufferSize(SocketReceiveBufferBytes, ActualBufferSize);

	// sACN : un abonnement par univers ; Art-Net : aucun groupe.
	JoinedGroupCount = 0;
	for (const FIPv4Address& Group : MulticastGroups)
	{
		if (Group == FIPv4Address(0, 0, 0, 0))
		{
			continue;
		}

		TSharedRef<FInternetAddr> GroupAddress = SocketSubsystem->CreateInternetAddr();
		GroupAddress->SetIp(Group.Value);
		GroupAddress->SetPort(Port);
		if (Socket->JoinMulticastGroup(*GroupAddress))
		{
			++JoinedGroupCount;
		}
	}

	Thread = FRunnableThread::Create(this,
		Protocol == EScenoDmxProtocol::Sacn ? TEXT("ScenoDmxSacnRx") : TEXT("ScenoDmxArtNetRx"),
		0, TPri_AboveNormal);

	if (Thread == nullptr)
	{
		OutError = TEXT("creation du thread de reception impossible");
		Socket->Close();
		ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM)->DestroySocket(Socket);
		Socket = nullptr;
		return false;
	}

	UE_LOG(LogScenoDmx, Log, TEXT("[ScenoDmx] %s : socket UDP %d ouvert (%d groupe(s) multicast, SO_RCVBUF demande %d, obtenu %d)."),
		ScenoDmx::ProtocolName(Protocol), Port, JoinedGroupCount,
		SocketReceiveBufferBytes, ActualBufferSize);
	return true;
}

void FScenoDmxReceiver::Stop()
{
	bStopRequested.store(true, std::memory_order_relaxed);

	if (Thread != nullptr)
	{
		Thread->WaitForCompletion();
		delete Thread;
		Thread = nullptr;
	}

	if (Socket != nullptr)
	{
		Socket->Close();
		if (ISocketSubsystem* SocketSubsystem = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM))
		{
			SocketSubsystem->DestroySocket(Socket);
		}
		Socket = nullptr;
	}
}

bool FScenoDmxReceiver::Init()
{
	return Socket != nullptr;
}

uint32 FScenoDmxReceiver::Run()
{
	if (Socket == nullptr)
	{
		return 1;
	}

	const double LoopStart = FPlatformTime::Seconds();
	double Busy = 0.0;
	uint32 PublishCounter = 0;

	while (!bStopRequested.load(std::memory_order_relaxed))
	{
		// Attente bloquante courte : rend le CPU quand aucun paquet n'arrive (l'attente
		// n'est pas comptee comme du temps CPU).
		Socket->Wait(ESocketWaitConditions::WaitForRead, FTimespan::FromMilliseconds(1));
		const double IterationStart = FPlatformTime::Seconds();

		bool bReceived = false;
		while (!bStopRequested.load(std::memory_order_relaxed))
		{
			int32 BytesRead = 0;
			TSharedRef<FInternetAddr> SourceAddress = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM)->CreateInternetAddr();
			const bool bOk = Socket->RecvFrom(ReceiveBuffer, ReceiveBufferSize, BytesRead, *SourceAddress);
			if (!bOk || BytesRead <= 0)
			{
				break;
			}

			bReceived = true;
			const double ReceiveSeconds = FPlatformTime::Seconds();
			Bytes.fetch_add(static_cast<uint64>(BytesRead), std::memory_order_relaxed);

			if (ParsePacket(ReceiveBuffer, BytesRead, ReceiveSeconds))
			{
				Packets.fetch_add(1, std::memory_order_relaxed);

				// Application au modele de canaux, ici et maintenant : elle ne passe pas par le
				// game thread et ne depend donc pas de la cadence d'image.
				if (FrameCallback && LastFrameSlots != nullptr)
				{
					FrameCallback(LastFrameIndex, LastFrameSlots, LastFrameCount, ReceiveSeconds);
					AppliedFrames.fetch_add(1, std::memory_order_relaxed);
					PushApplyLatency((FPlatformTime::Seconds() - ReceiveSeconds) * 1000.0);
				}
			}
			else
			{
				MalformedPackets.fetch_add(1, std::memory_order_relaxed);
			}
		}

		// Temps CPU = boucle de reception seulement (l'attente socket est exclue).
		Busy += FPlatformTime::Seconds() - IterationStart;

		// Publication periodique du temps CPU (mesure lisible pendant le run, pas seulement a l'arret).
		if ((++PublishCounter & 0x3FF) == 0)
		{
			BusySeconds.store(Busy, std::memory_order_relaxed);
			WallSeconds.store(FPlatformTime::Seconds() - LoopStart, std::memory_order_relaxed);
		}
	}

	const double Wall = FPlatformTime::Seconds() - LoopStart;
	BusySeconds.store(Busy, std::memory_order_relaxed);
	WallSeconds.store(Wall, std::memory_order_relaxed);
	return 0;
}

FScenoDmxReceiver::FStats FScenoDmxReceiver::GetStats() const
{
	FStats Stats;
	Stats.Packets = Packets.load(std::memory_order_relaxed);
	Stats.Bytes = Bytes.load(std::memory_order_relaxed);
	Stats.MalformedPackets = MalformedPackets.load(std::memory_order_relaxed);

	const double Wall = WallSeconds.load(std::memory_order_relaxed);
	const double Busy = BusySeconds.load(std::memory_order_relaxed);
	Stats.CpuFraction = (Wall > 0.0 && Busy > 0.0) ? FMath::Clamp(Busy / Wall, 0.0, 1.0) : 0.0;
	Stats.AppliedFrames = AppliedFrames.load(std::memory_order_relaxed);
	return Stats;
}

void FScenoDmxReceiver::PushApplyLatency(double Milliseconds)
{
	const uint32 Index = ApplyLatencyWrite.load(std::memory_order_relaxed);
	ApplyLatencyRing[Index % ApplyLatencyRingSize] = Milliseconds;
	ApplyLatencyWrite.store(Index + 1, std::memory_order_release);
}

void FScenoDmxReceiver::GetApplyLatencySamples(TArray<float>& Out) const
{
	const uint32 Write = ApplyLatencyWrite.load(std::memory_order_acquire);
	const uint32 Count = FMath::Min<uint32>(Write, ApplyLatencyRingSize);

	Out.Reserve(Out.Num() + static_cast<int32>(Count));
	for (uint32 Index = 0; Index < Count; ++Index)
	{
		Out.Add(static_cast<float>(ApplyLatencyRing[Index]));
	}
}
