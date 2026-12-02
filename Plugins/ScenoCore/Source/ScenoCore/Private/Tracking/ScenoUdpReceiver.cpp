// Copyright Epic Games, Inc. All Rights Reserved.

#include "Tracking/ScenoUdpReceiver.h"

#include "HAL/RunnableThread.h"
#include "Sockets.h"
#include "SocketSubsystem.h"

namespace
{
	/** Buffer noyau : les paquets PSN peuvent etre volumineux (jusqu'a 8 Ko, rafales a 100 Hz). */
	constexpr int32 SocketReceiveBufferBytes_Udp = 4 * 1024 * 1024;
}

FScenoUdpReceiver::FScenoUdpReceiver(FName InName, int32 InPort)
	: Name(InName)
	, Port(InPort)
{
}

FScenoUdpReceiver::~FScenoUdpReceiver()
{
	Stop();
}

bool FScenoUdpReceiver::Start(FString& OutError)
{
	if (Thread != nullptr)
	{
		OutError = TEXT("thread deja demarre");
		return false;
	}

	bStopped.store(false, std::memory_order_relaxed);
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

	Socket = SocketSubsystem->CreateSocket(NAME_DGram, Name.ToString(), true);
	if (Socket == nullptr)
	{
		OutError = TEXT("creation du socket UDP impossible");
		return false;
	}

	Socket->SetNonBlocking(true);

	TSharedRef<FInternetAddr> BindAddress = SocketSubsystem->CreateInternetAddr();
	BindAddress->SetAnyAddress();
	BindAddress->SetPort(Port);
	if (!Socket->Bind(*BindAddress))
	{
		OutError = FString::Printf(TEXT("port UDP %d indisponible"), Port);
		SocketSubsystem->DestroySocket(Socket);
		Socket = nullptr;
		return false;
	}

	int32 ActualBufferSize = 0;
	Socket->SetReceiveBufferSize(SocketReceiveBufferBytes_Udp, ActualBufferSize);

	Thread = FRunnableThread::Create(this, *FString::Printf(TEXT("Sceno%sRx"), *Name.ToString()), 0, TPri_AboveNormal);
	if (Thread == nullptr)
	{
		OutError = TEXT("creation du thread de reception impossible");
		Socket->Close();
		SocketSubsystem->DestroySocket(Socket);
		Socket = nullptr;
		return false;
	}

	return true;
}

void FScenoUdpReceiver::Stop()
{
	// Garde de reentrance : Stop() est appele par le proprietaire puis par le destructeur.
	if (bStopped.exchange(true, std::memory_order_acq_rel))
	{
		return;
	}

	bStopRequested.store(true, std::memory_order_relaxed);

	if (Thread != nullptr)
	{
		// Kill(true) : demande l'arret et attend la fin du thread avant sa destruction.
		Thread->Kill(true);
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

bool FScenoUdpReceiver::Init()
{
	return Socket != nullptr;
}

uint32 FScenoUdpReceiver::Run()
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
		// Attente bloquante courte : rend le CPU quand aucun datagramme n'arrive.
		Socket->Wait(ESocketWaitConditions::WaitForRead, FTimespan::FromMilliseconds(1));
		const double IterationStart = FPlatformTime::Seconds();

		while (!bStopRequested.load(std::memory_order_relaxed))
		{
			int32 BytesRead = 0;
			TSharedRef<FInternetAddr> SourceAddress = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM)->CreateInternetAddr();
			if (!Socket->RecvFrom(ReceiveBuffer, ReceiveBufferSize, BytesRead, *SourceAddress) || BytesRead <= 0)
			{
				break;
			}

			const double ReceiveSeconds = FPlatformTime::Seconds();
			Bytes.fetch_add(static_cast<uint64>(BytesRead), std::memory_order_relaxed);
			Packets.fetch_add(1, std::memory_order_relaxed);

			if (Callback)
			{
				Callback(ReceiveBuffer, BytesRead, ReceiveSeconds);
			}
		}

		Busy += FPlatformTime::Seconds() - IterationStart;

		if ((++PublishCounter & 0x3FF) == 0)
		{
			BusySeconds.store(Busy, std::memory_order_relaxed);
			WallSeconds.store(FPlatformTime::Seconds() - LoopStart, std::memory_order_relaxed);
		}
	}

	BusySeconds.store(Busy, std::memory_order_relaxed);
	WallSeconds.store(FPlatformTime::Seconds() - LoopStart, std::memory_order_relaxed);
	return 0;
}

float FScenoUdpReceiver::GetCpuFraction() const
{
	const double Wall = WallSeconds.load(std::memory_order_relaxed);
	const double Busy = BusySeconds.load(std::memory_order_relaxed);
	return (Wall > 0.0 && Busy > 0.0) ? static_cast<float>(FMath::Clamp(Busy / Wall, 0.0, 1.0)) : 0.f;
}
