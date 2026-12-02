// Copyright Epic Games, Inc. All Rights Reserved.

#include "Protocol/CitpDriver.h"
#include "ScenoLogs.h"

#include "HAL/Runnable.h"
#include "HAL/RunnableThread.h"
#include "Interfaces/IPv4/IPv4Address.h"
#include "Protocol/ScenoProtocolRegistry.h"
#include "Sockets.h"
#include "SocketSubsystem.h"

namespace
{
	/** Adresse multicast MSEX. */
	constexpr uint32 CitpMulticastAddress = 0xE00000B4; // 224.0.0.180

	/** Chaine a partir d'octets (noms de pairs MSEX en ASCII / Latin-1). */
	FString BytesToFString(const uint8* Data, int32 Length)
	{
		FString Result;
		Result.Reserve(Length);
		for (int32 Index = 0; Index < Length; ++Index)
		{
			Result.AppendChar(static_cast<TCHAR>(Data[Index]));
		}
		return Result;
	}

	FORCEINLINE uint16 ReadLE16_Citp(const uint8* Data)
	{
		return static_cast<uint16>(Data[0] | (static_cast<uint16>(Data[1]) << 8));
	}

	FORCEINLINE void WriteLE16_Citp(uint8* Data, uint16 Value)
	{
		Data[0] = static_cast<uint8>(Value & 0xFF);
		Data[1] = static_cast<uint8>((Value >> 8) & 0xFF);
	}

	/** Ecrit l'en-tete CITP. @return offset de la charge utile. */
	int32 WriteHeader(uint8* Out, int32 Capacity, const TCHAR* Type, int32 PayloadSize)
	{
		constexpr int32 HeaderSize = FScenoCitpParser::HeaderSize;
		if (Out == nullptr || Capacity < HeaderSize + PayloadSize || Type == nullptr)
		{
			return -1;
		}

		const FTCHARToUTF8 Converted(Type);
		if (Converted.Length() != 4)
		{
			return -1;
		}

		FMemory::Memzero(Out, static_cast<SIZE_T>(HeaderSize + PayloadSize));
		FMemory::Memcpy(Out, "CITP", 4);
		WriteLE16_Citp(Out + 4, 1); // version
		FMemory::Memcpy(Out + 6, Converted.Get(), 4);
		WriteLE16_Citp(Out + 10, static_cast<uint16>(HeaderSize + PayloadSize));
		WriteLE16_Citp(Out + 12, 0x0100); // cookie : librairie 1, version 0
		return HeaderSize;
	}
}

bool FScenoCitpParser::Parse(const uint8* Data, int32 Size, FScenoCitpMessage& Out)
{
	Out = FScenoCitpMessage();

	if (Data == nullptr || Size < HeaderSize || Size > MaxMessageSize)
	{
		return false;
	}
	if (FMemory::Memcmp(Data, "CITP", 4) != 0)
	{
		return false;
	}

	const int32 DeclaredSize = static_cast<int32>(ReadLE16_Citp(Data + 10));
	if (DeclaredSize < HeaderSize || DeclaredSize > Size)
	{
		return false; // taille annoncee incoherente ou message tronque
	}

	Out.Version = static_cast<int32>(ReadLE16_Citp(Data + 4));
	Out.Type = BytesToFString(Data + 6, 4);
	Out.Payload.Append(Data + HeaderSize, DeclaredSize - HeaderSize);
	return true;
}

bool FScenoCitpParser::ParsePeerName(const FScenoCitpMessage& Message, int32& OutLayerId, FString& OutName)
{
	if (Message.Type != TEXT("PInf") && Message.Type != TEXT("PLoc"))
	{
		return false;
	}
	if (Message.Payload.Num() < 3)
	{
		return false;
	}

	const uint8* Payload = Message.Payload.GetData();
	const int32 PayloadSize = Message.Payload.Num();

	OutLayerId = static_cast<int32>(ReadLE16_Citp(Payload));

	int32 End = 2;
	while (End < PayloadSize && Payload[End] != 0)
	{
		++End;
	}
	if (End >= PayloadSize)
	{
		return false; // nom non termine : message invalide
	}

	OutName = BytesToFString(Payload + 2, End - 2);
	return true;
}

int32 FScenoCitpParser::BuildPeerInfo(uint8* Out, int32 Capacity, int32 LayerId, const TCHAR* Name)
{
	const FTCHARToUTF8 Converted(Name != nullptr ? Name : TEXT(""));
	const int32 PayloadSize = 2 + Converted.Length() + 1;

	const int32 Offset = WriteHeader(Out, Capacity, TEXT("PInf"), PayloadSize);
	if (Offset < 0)
	{
		return 0;
	}

	WriteLE16_Citp(Out + Offset, static_cast<uint16>(LayerId));
	FMemory::Memcpy(Out + Offset + 2, Converted.Get(), static_cast<SIZE_T>(Converted.Length()));
	return Offset + PayloadSize;
}

int32 FScenoCitpParser::BuildPeerInfoRequest(uint8* Out, int32 Capacity, const TCHAR* Name)
{
	return BuildPeerInfo(Out, Capacity, 0, Name != nullptr ? Name : TEXT("ScenoSuite"));
}

int32 FScenoCitpParser::BuildEmpty(uint8* Out, int32 Capacity, const TCHAR* Type)
{
	const int32 Offset = WriteHeader(Out, Capacity, Type, 0);
	return Offset < 0 ? 0 : Offset;
}

/** Thread de reception CITP. */
class FCitpReceiveThread : public FRunnable
{
public:
	explicit FCitpReceiveThread(FScenoCitpDriver& InOwner)
		: Owner(InOwner)
	{
	}

	virtual void Stop() override { bStop.store(true, std::memory_order_relaxed); }

	virtual uint32 Run() override
	{
		FSocket* Socket = Owner.GetSocket();
		if (Socket == nullptr)
		{
			return 1;
		}

		ISocketSubsystem* SocketSubsystem = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
		static constexpr int32 BufferSize = FScenoCitpParser::MaxMessageSize;
		uint8 Buffer[BufferSize];

		while (!bStop.load(std::memory_order_relaxed))
		{
			Socket->Wait(ESocketWaitConditions::WaitForRead, FTimespan::FromMilliseconds(1));

			uint32 Pending = 0;
			while (!bStop.load(std::memory_order_relaxed) && Socket->HasPendingData(Pending) && Pending > 0)
			{
				int32 BytesRead = 0;
				TSharedRef<FInternetAddr> Source = SocketSubsystem->CreateInternetAddr();
				if (!Socket->RecvFrom(Buffer, BufferSize, BytesRead, *Source) || BytesRead <= 0)
				{
					break;
				}

				const double ReceiveSeconds = FPlatformTime::Seconds();
				FScenoCitpMessage Message;
				if (FScenoCitpParser::Parse(Buffer, BytesRead, Message))
				{
					uint32 AddressValue = 0;
					Source->GetIp(AddressValue);
					const FString SenderAddress = FString::Printf(TEXT("%d.%d.%d.%d"),
						static_cast<int32>((AddressValue >> 24) & 0xFF),
						static_cast<int32>((AddressValue >> 16) & 0xFF),
						static_cast<int32>((AddressValue >> 8) & 0xFF),
						static_cast<int32>(AddressValue & 0xFF));
					Owner.HandleMessage(Message, SenderAddress, ReceiveSeconds);
				}
			}
		}
		return 0;
	}

private:
	FScenoCitpDriver& Owner;
	std::atomic<bool> bStop{ false };
};

FScenoCitpDriver::FScenoCitpDriver() = default;

FScenoCitpDriver::~FScenoCitpDriver()
{
	Stop();
}

TArray<FScenoCapability> FScenoCitpDriver::GetCapabilities() const
{
	// Seule la decouverte est reellement implementee : les couches (LstM / SLst) et les
	// thumbnails (FPTC) ne sont pas encore parses, ils ne sont donc pas annonces.
	FScenoCapability Discovery;
	Discovery.Name = TEXT("media.discovery");
	Discovery.Description = TEXT("Decouverte des serveurs media MSEX (PInf / PLoc)");
	Discovery.Direction = TEXT("in");
	Discovery.Version = 1;

	return { Discovery };
}

bool FScenoCitpDriver::Start(const FScenoDriverConfig& Config, FString& OutError)
{
	if (Thread != nullptr)
	{
		return true;
	}

	ISocketSubsystem* SocketSubsystem = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	if (SocketSubsystem == nullptr)
	{
		OutError = TEXT("sous-systeme de sockets indisponible");
		State = EScenoDriverState::Error;
		return false;
	}

	const int32 Port = Config.Port > 0 ? Config.Port : FScenoCitpParser::Port;

	Socket = SocketSubsystem->CreateSocket(NAME_DGram, TEXT("ScenoCitpRx"), true);
	if (Socket == nullptr)
	{
		OutError = TEXT("creation du socket CITP impossible");
		State = EScenoDriverState::Error;
		return false;
	}

	Socket->SetNonBlocking(true);
	Socket->SetReuseAddr(true);

	TSharedRef<FInternetAddr> BindAddress = SocketSubsystem->CreateInternetAddr();
	BindAddress->SetAnyAddress();
	BindAddress->SetPort(Port);
	if (!Socket->Bind(*BindAddress))
	{
		OutError = FString::Printf(TEXT("port UDP %d indisponible pour CITP"), Port);
		SocketSubsystem->DestroySocket(Socket);
		Socket = nullptr;
		State = EScenoDriverState::Error;
		return false;
	}

	if (Config.bMulticast)
	{
		TSharedRef<FInternetAddr> Group = SocketSubsystem->CreateInternetAddr();
		Group->SetIp(CitpMulticastAddress);
		Group->SetPort(Port);
		if (!Socket->JoinMulticastGroup(*Group))
		{
			UE_LOG(LogScenoPatch, Warning,
				TEXT("[ScenoProtocol] CITP : abonnement multicast 224.0.0.180 echoue, reception unicast seulement."));
		}
	}

	Runnable = new FCitpReceiveThread(*this);
	Thread = FRunnableThread::Create(Runnable, TEXT("ScenoCitpRx"), 0, TPri_AboveNormal);
	if (Thread == nullptr)
	{
		delete Runnable;
		Runnable = nullptr;
		SocketSubsystem->DestroySocket(Socket);
		Socket = nullptr;
		OutError = TEXT("creation du thread CITP impossible");
		State = EScenoDriverState::Error;
		return false;
	}

	State = EScenoDriverState::Started;
	SendDiscovery();

	UE_LOG(LogScenoPatch, Log, TEXT("[ScenoProtocol] CITP demarre sur UDP %d (multicast %s)."),
		Port, Config.bMulticast ? TEXT("oui") : TEXT("non"));
	return true;
}

void FScenoCitpDriver::Stop()
{
	if (Runnable != nullptr)
	{
		Runnable->Stop();
	}
	if (Thread != nullptr)
	{
		Thread->WaitForCompletion();
		delete Thread;
		Thread = nullptr;
	}
	if (Runnable != nullptr)
	{
		delete Runnable;
		Runnable = nullptr;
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

	State = EScenoDriverState::Stopped;
}

bool FScenoCitpDriver::IsRunning() const
{
	return Thread != nullptr;
}

TArray<FScenoCitpServer> FScenoCitpDriver::GetServers() const
{
	FScopeLock Lock(&ServersLock);
	return Servers;
}

void FScenoCitpDriver::MergeServer(const FString& Name, const FString& Address, int32 LayerId, double ReceiveSeconds)
{
	if (Name.IsEmpty())
	{
		return;
	}

	FScopeLock Lock(&ServersLock);
	for (FScenoCitpServer& Server : Servers)
	{
		if (Server.Name == Name && Server.LayerId == LayerId)
		{
			Server.Address = Address;
			Server.LastSeenSeconds = ReceiveSeconds;
			return;
		}
	}

	FScenoCitpServer Server;
	Server.Name = Name;
	Server.Address = Address;
	Server.LayerId = LayerId;
	Server.LastSeenSeconds = ReceiveSeconds;
	Servers.Add(Server);

	UE_LOG(LogScenoPatch, Log, TEXT("[ScenoProtocol] CITP : serveur media decouvert '%s' (%s, couche %d)."),
		*Name, *Address, LayerId);
}

void FScenoCitpDriver::HandleMessage(const FScenoCitpMessage& CitpMessage, const FString& SenderAddress, double ReceiveSeconds)
{
	int32 LayerId = 0;
	FString Name;
	if (FScenoCitpParser::ParsePeerName(CitpMessage, LayerId, Name))
	{
		MergeServer(Name, SenderAddress, LayerId, ReceiveSeconds);
	}

	FScenoMessage Message;
	Message.Protocol = GetProtocolId();
	Message.Address = Name.IsEmpty() ? CitpMessage.Type : Name;
	Message.Attribute = FName(*FString::Printf(TEXT("citp.%s"), *CitpMessage.Type));
	Message.TextValue = Name;
	Message.Payload = CitpMessage.Payload;
	Message.TimestampSeconds = ReceiveSeconds;

	MessageCount.fetch_add(1, std::memory_order_relaxed);
	LastDispatchMs.store(static_cast<float>((FPlatformTime::Seconds() - ReceiveSeconds) * 1000.0), std::memory_order_relaxed);

	MessageEvent.Broadcast(Message);
}

void FScenoCitpDriver::SendDiscovery()
{
	if (Socket == nullptr)
	{
		return;
	}

	ISocketSubsystem* SocketSubsystem = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	if (SocketSubsystem == nullptr)
	{
		return;
	}

	uint8 Packet[256];
	const int32 Size = FScenoCitpParser::BuildPeerInfoRequest(Packet, sizeof(Packet), TEXT("ScenoSuite"));
	if (Size <= 0)
	{
		return;
	}

	TSharedRef<FInternetAddr> Destination = SocketSubsystem->CreateInternetAddr();
	Destination->SetBroadcastAddress();
	Destination->SetPort(FScenoCitpParser::Port);

	int32 Sent = 0;
	Socket->SendTo(Packet, Size, Sent, *Destination);
}

void FScenoCitpDriver::Send(const FScenoMessage& Message)
{
	// Le protocole CITP n'a pas de retour d'etat generique : seule la decouverte est emise.
	SendDiscovery();
}
