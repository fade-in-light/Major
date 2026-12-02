// Copyright Epic Games, Inc. All Rights Reserved.

#include "Protocol/OscDriver.h"
#include "ScenoLogs.h"

#include "HAL/RunnableThread.h"
#include "HAL/Runnable.h"
#include "Protocol/ScenoProtocolRegistry.h"
#include "Sockets.h"
#include "SocketSubsystem.h"

namespace
{
	FORCEINLINE int32 PaddedLength(int32 Length)
	{
		return (Length + 3) & ~3;
	}

	FORCEINLINE uint32 ReadBE32_Osc(const uint8* Data)
	{
		return (static_cast<uint32>(Data[0]) << 24) | (static_cast<uint32>(Data[1]) << 16) |
			(static_cast<uint32>(Data[2]) << 8) | static_cast<uint32>(Data[3]);
	}

	FORCEINLINE void WriteBE32_Osc(uint8* Data, uint32 Value)
	{
		Data[0] = static_cast<uint8>((Value >> 24) & 0xFF);
		Data[1] = static_cast<uint8>((Value >> 16) & 0xFF);
		Data[2] = static_cast<uint8>((Value >> 8) & 0xFF);
		Data[3] = static_cast<uint8>(Value & 0xFF);
	}

	FORCEINLINE int32 ToBits(float Value)
	{
		int32 Bits = 0;
		FMemory::Memcpy(&Bits, &Value, sizeof(Bits));
		return Bits;
	}

	FORCEINLINE float FromBits(uint32 Bits)
	{
		float Value = 0.f;
		FMemory::Memcpy(&Value, &Bits, sizeof(Value));
		return Value;
	}

	/** Chaine a partir d'octets (ASCII / Latin-1 : les adresses OSC sont en ASCII). */
	FString BytesToFString_Osc(const uint8* Data, int32 Length)
	{
		FString Result;
		Result.Reserve(Length);
		for (int32 Index = 0; Index < Length; ++Index)
		{
			Result.AppendChar(static_cast<TCHAR>(Data[Index]));
		}
		return Result;
	}

	/** Ecrit une chaine OSC (terminee par 0, longueur multiple de 4). @return taille ecrite. */
	int32 WriteOscString(uint8* Out, int32 Capacity, int32 Offset, const TCHAR* Text)
	{
		const FTCHARToUTF8 Converted(Text != nullptr ? Text : TEXT(""));
		const int32 Length = Converted.Length() + 1;
		const int32 Padded = PaddedLength(Length);
		if (Offset + Padded > Capacity)
		{
			return -1;
		}

		FMemory::Memzero(Out + Offset, static_cast<SIZE_T>(Padded));
		FMemory::Memcpy(Out + Offset, Converted.Get(), static_cast<SIZE_T>(Converted.Length()));
		return Offset + Padded;
	}
}

float FScenoOscMessage::GetNumericValue() const
{
	for (const FScenoOscArgument& Argument : Arguments)
	{
		if (Argument.Type == FScenoOscArgument::EType::Float)
		{
			return Argument.FloatValue;
		}
		if (Argument.Type == FScenoOscArgument::EType::Int)
		{
			return static_cast<float>(Argument.IntValue);
		}
	}
	return 0.f;
}

bool FScenoOscParser::IsBundle(const uint8* Data, int32 Size)
{
	return Data != nullptr && Size >= 8 && FMemory::Memcmp(Data, "#bundle", 7) == 0 && Data[7] == 0;
}

FString FScenoOscParser::ReadOscString(const uint8* Data, int32 Size, int32& Offset)
{
	int32 End = Offset;
	while (End < Size && Data[End] != 0)
	{
		++End;
	}

	if (End >= Size)
	{
		return FString(); // pas de terminateur : paquet invalide
	}

	const int32 Length = End - Offset;
	const int32 Padded = PaddedLength(Length + 1);
	if (Offset + Padded > Size)
	{
		return FString();
	}

	const FString Result = BytesToFString_Osc(Data + Offset, Length);
	Offset += Padded;
	return Result;
}

bool FScenoOscParser::ParseOne(const uint8* Data, int32 Size, TArray<FScenoOscMessage>& Out, int32 Depth)
{
	if (Depth > MaxBundleDepth)
	{
		return false;
	}

	if (IsBundle(Data, Size))
	{
		// #bundle + timetag (8 octets) + [taille (4) + element]*
		int32 Offset = 16;
		while (Offset + 4 <= Size)
		{
			const int32 ElementSize = static_cast<int32>(ReadBE32_Osc(Data + Offset));
			Offset += 4;

			if (ElementSize <= 0 || Offset + ElementSize > Size)
			{
				return false;
			}

			if (!ParseOne(Data + Offset, ElementSize, Out, Depth + 1))
			{
				return false;
			}

			Offset += ElementSize;
			if ((ElementSize % 4) != 0)
			{
				Offset += 4 - (ElementSize % 4);
			}
		}
		return Offset == Size;
	}

	FScenoOscMessage Message;
	int32 Offset = 0;

	Message.Address = ReadOscString(Data, Size, Offset);
	if (Message.Address.IsEmpty() || !Message.Address.StartsWith(TEXT("/")))
	{
		return false;
	}

	Message.TypeTag = ReadOscString(Data, Size, Offset);
	if (Message.TypeTag.IsEmpty() || !Message.TypeTag.StartsWith(TEXT(",")))
	{
		return false;
	}

	for (int32 Index = 1; Index < Message.TypeTag.Len(); ++Index)
	{
		const TCHAR Tag = Message.TypeTag[Index];
		FScenoOscArgument Argument;

		switch (Tag)
		{
		case 'i':
		{
			if (Offset + 4 > Size)
			{
				return false;
			}
			Argument.Type = FScenoOscArgument::EType::Int;
			Argument.IntValue = static_cast<int32>(ReadBE32_Osc(Data + Offset));
			Offset += 4;
			break;
		}
		case 'f':
		{
			if (Offset + 4 > Size)
			{
				return false;
			}
			Argument.Type = FScenoOscArgument::EType::Float;
			Argument.FloatValue = FromBits(ReadBE32_Osc(Data + Offset));
			Offset += 4;
			break;
		}
		case 's':
		{
			Argument.Type = FScenoOscArgument::EType::String;
			Argument.StringValue = ReadOscString(Data, Size, Offset);
			break;
		}
		case 'T':
		case 'F':
			// Vrai / faux sans charge utile.
			Argument.Type = FScenoOscArgument::EType::Int;
			Argument.IntValue = (Tag == 'T') ? 1 : 0;
			break;
		default:
			// Type non gere (double, blob, MIDI...) : le paquet est rejete plutot que tronque.
			return false;
		}

		Message.Arguments.Add(MoveTemp(Argument));
	}

	if (Offset > Size)
	{
		return false;
	}

	Out.Add(MoveTemp(Message));
	return true;
}

bool FScenoOscParser::Parse(const uint8* Data, int32 Size, TArray<FScenoOscMessage>& Out)
{
	Out.Reset();
	if (Data == nullptr || Size < 8 || Size > MaxMessageSize)
	{
		return false;
	}

	const bool bOk = ParseOne(Data, Size, Out, 0);
	if (!bOk)
	{
		Out.Reset();
		return false;
	}
	return Out.Num() > 0;
}

int32 FScenoOscParser::BuildMessage(uint8* Out, int32 Capacity, const TCHAR* Address, float Value)
{
	if (Out == nullptr || Address == nullptr)
	{
		return 0;
	}

	int32 Offset = WriteOscString(Out, Capacity, 0, Address);
	if (Offset < 0)
	{
		return 0;
	}
	Offset = WriteOscString(Out, Capacity, Offset, TEXT(",f"));
	if (Offset < 0 || Offset + 4 > Capacity)
	{
		return 0;
	}

	WriteBE32_Osc(Out + Offset, static_cast<uint32>(ToBits(Value)));
	return Offset + 4;
}

int32 FScenoOscParser::BuildStringMessage(uint8* Out, int32 Capacity, const TCHAR* Address, const TCHAR* Text)
{
	if (Out == nullptr || Address == nullptr || Text == nullptr)
	{
		return 0;
	}

	int32 Offset = WriteOscString(Out, Capacity, 0, Address);
	if (Offset < 0)
	{
		return 0;
	}
	Offset = WriteOscString(Out, Capacity, Offset, TEXT(",s"));
	if (Offset < 0)
	{
		return 0;
	}
	return WriteOscString(Out, Capacity, Offset, Text);
}

int32 FScenoOscParser::BuildBundle(uint8* Out, int32 Capacity, const uint8* MessageData, int32 MessageSize, uint64 Timetag)
{
	if (Out == nullptr || MessageData == nullptr || MessageSize <= 0)
	{
		return 0;
	}

	const int32 Total = 16 + 4 + PaddedLength(MessageSize);
	if (Capacity < Total)
	{
		return 0;
	}

	FMemory::Memzero(Out, static_cast<SIZE_T>(16));
	FMemory::Memcpy(Out, "#bundle", 7);
	WriteBE32_Osc(Out + 8, static_cast<uint32>(Timetag >> 32));
	WriteBE32_Osc(Out + 12, static_cast<uint32>(Timetag & 0xFFFFFFFF));

	WriteBE32_Osc(Out + 16, static_cast<uint32>(MessageSize));
	FMemory::Memcpy(Out + 20, MessageData, static_cast<SIZE_T>(MessageSize));
	return Total;
}

/** Thread de reception OSC. */
class FOscReceiveThread : public FRunnable
{
public:
	explicit FOscReceiveThread(FScenoOscDriver& InOwner)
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

		static constexpr int32 BufferSize = 4096;
		uint8 Buffer[BufferSize];
		TArray<FScenoOscMessage> Messages;
		Messages.Reserve(8);

		while (!bStop.load(std::memory_order_relaxed))
		{
			Socket->Wait(ESocketWaitConditions::WaitForRead, FTimespan::FromMilliseconds(1));

			uint32 Pending = 0;
			while (!bStop.load(std::memory_order_relaxed) && Socket->HasPendingData(Pending) && Pending > 0)
			{
				int32 BytesRead = 0;
				TSharedRef<FInternetAddr> Source = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM)->CreateInternetAddr();
				if (!Socket->RecvFrom(Buffer, BufferSize, BytesRead, *Source) || BytesRead <= 0)
				{
					break;
				}

				// Horodatage de reception : sert de base a la latence reception -> dispatch.
				const double ReceiveSeconds = FPlatformTime::Seconds();
				if (FScenoOscParser::Parse(Buffer, BytesRead, Messages))
				{
					for (const FScenoOscMessage& Message : Messages)
					{
						Owner.DispatchMessage(Message, ReceiveSeconds);
					}
				}
				else
				{
					Owner.NoteRejectedPacket();
				}
			}
		}
		return 0;
	}

private:
	FScenoOscDriver& Owner;
	std::atomic<bool> bStop{ false };
};

FScenoOscDriver::~FScenoOscDriver()
{
	Stop();
}

TArray<FScenoCapability> FScenoOscDriver::GetCapabilities() const
{
	TArray<FScenoCapability> Capabilities;

	FScenoCapability Receive;
	Receive.Name = TEXT("osc.in");
	Receive.Description = TEXT("Reception de messages et bundles OSC 1.0");
	Receive.Direction = TEXT("in");
	Receive.Version = 1;
	Capabilities.Add(Receive);

	FScenoCapability Send;
	Send.Name = TEXT("osc.out");
	Send.Description = TEXT("Retour d'etat vers une surface de controle");
	Send.Direction = TEXT("out");
	Send.Version = 1;
	Capabilities.Add(Send);

	return Capabilities;
}

bool FScenoOscDriver::Start(const FScenoDriverConfig& Config, FString& OutError)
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

	const int32 Port = Config.Port > 0 ? Config.Port : DefaultPort;

	Socket = SocketSubsystem->CreateSocket(NAME_DGram, TEXT("ScenoOscRx"), true);
	if (Socket == nullptr)
	{
		OutError = TEXT("creation du socket OSC impossible");
		State = EScenoDriverState::Error;
		return false;
	}

	Socket->SetNonBlocking(true);

	TSharedRef<FInternetAddr> BindAddress = SocketSubsystem->CreateInternetAddr();
	BindAddress->SetAnyAddress();
	BindAddress->SetPort(Port);
	if (!Socket->Bind(*BindAddress))
	{
		OutError = FString::Printf(TEXT("port UDP %d indisponible pour OSC"), Port);
		SocketSubsystem->DestroySocket(Socket);
		Socket = nullptr;
		State = EScenoDriverState::Error;
		return false;
	}

	int32 Requested = 512 * 1024;
	int32 Actual = 0;
	Socket->SetReceiveBufferSize(Requested, Actual);

	SendAddress = Config.BindAddress.IsEmpty() ? TEXT("127.0.0.1") : Config.BindAddress;
	SendPort = Port;

	// Table de mapping fournie dans Extra : cle "map" -> "adresse=attribut;adresse=attribut".
	if (const FString* MapSpec = Config.Extra.Find(TEXT("map")))
	{
		TArray<FString> Entries;
		MapSpec->ParseIntoArray(Entries, TEXT(";"), true);
		for (const FString& Entry : Entries)
		{
			FString OscAddress;
			FString Attribute;
			if (Entry.Split(TEXT("="), &OscAddress, &Attribute))
			{
				AddMapping(OscAddress.TrimStartAndEnd(), FName(*Attribute.TrimStartAndEnd()));
			}
		}
	}

	Runnable = new FOscReceiveThread(*this);
	Thread = FRunnableThread::Create(Runnable, TEXT("ScenoOscRx"), 0, TPri_AboveNormal);
	if (Thread == nullptr)
	{
		delete Runnable;
		Runnable = nullptr;
		SocketSubsystem->DestroySocket(Socket);
		Socket = nullptr;
		OutError = TEXT("creation du thread OSC impossible");
		State = EScenoDriverState::Error;
		return false;
	}

	State = EScenoDriverState::Started;
	UE_LOG(LogScenoPatch, Log, TEXT("[ScenoProtocol] OSC demarre sur UDP %d (%d mapping(s))."), Port, Mapping.Num());
	return true;
}

void FScenoOscDriver::Stop()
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

bool FScenoOscDriver::IsRunning() const
{
	return Thread != nullptr;
}

void FScenoOscDriver::AddMapping(const FString& OscAddress, FName Attribute)
{
	if (!OscAddress.IsEmpty() && !Attribute.IsNone())
	{
		Mapping.Add(OscAddress, Attribute);
	}
}

FName FScenoOscDriver::ResolveAttribute(const FString& OscAddress) const
{
	if (const FName* Found = Mapping.Find(OscAddress))
	{
		return *Found;
	}
	return NAME_None;
}

void FScenoOscDriver::DispatchMessage(const FScenoOscMessage& OscMessage, double ReceiveSeconds)
{
	FScenoMessage Message;
	Message.Protocol = GetProtocolId();
	Message.Address = OscMessage.Address;
	Message.Attribute = ResolveAttribute(OscMessage.Address);
	Message.NumericValue = OscMessage.GetNumericValue();
	Message.TimestampSeconds = ReceiveSeconds;

	for (const FScenoOscArgument& Argument : OscMessage.Arguments)
	{
		if (Argument.Type == FScenoOscArgument::EType::String)
		{
			Message.TextValue = Argument.StringValue;
			break;
		}
	}

	MessageCount.fetch_add(1, std::memory_order_relaxed);

	// Latence reception -> dispatch : mesuree ici, independante de la cadence d'image.
	const double LatencyMs = (FPlatformTime::Seconds() - ReceiveSeconds) * 1000.0;
	LastDispatchMs.store(static_cast<float>(LatencyMs), std::memory_order_relaxed);
	PushDispatchLatency(LatencyMs);

	MessageEvent.Broadcast(Message);
}

void FScenoOscDriver::PushDispatchLatency(double Milliseconds)
{
	const uint32 Index = LatencyWrite.load(std::memory_order_relaxed);
	LatencyRing[Index % LatencyRingSize] = static_cast<float>(Milliseconds);
	LatencyWrite.store(Index + 1, std::memory_order_release);
}

float FScenoOscDriver::GetP99DispatchLatencyMs() const
{
	const uint32 Write = LatencyWrite.load(std::memory_order_acquire);
	const uint32 Count = FMath::Min<uint32>(Write, LatencyRingSize);
	if (Count == 0)
	{
		return 0.f;
	}

	TArray<float> Sorted;
	Sorted.Reserve(Count);
	for (uint32 Index = 0; Index < Count; ++Index)
	{
		Sorted.Add(LatencyRing[Index]);
	}
	Sorted.Sort();

	const int32 P99Index = FMath::Clamp(static_cast<int32>(FMath::CeilToInt(0.99f * Sorted.Num())) - 1, 0, Sorted.Num() - 1);
	return Sorted[P99Index];
}

void FScenoOscDriver::Send(const FScenoMessage& Message)
{
	if (Socket == nullptr || SendPort <= 0)
	{
		return;
	}

	ISocketSubsystem* SocketSubsystem = ISocketSubsystem::Get(PLATFORM_SOCKETSUBSYSTEM);
	if (SocketSubsystem == nullptr)
	{
		return;
	}

	uint8 Packet[256];
	const int32 Size = FScenoOscParser::BuildMessage(Packet, sizeof(Packet), *Message.Address, Message.NumericValue);
	if (Size <= 0)
	{
		return;
	}

	TSharedRef<FInternetAddr> Destination = SocketSubsystem->CreateInternetAddr();
	bool bValid = false;
	Destination->SetIp(*SendAddress, bValid);
	Destination->SetPort(SendPort);
	if (!bValid)
	{
		return;
	}

	int32 Sent = 0;
	Socket->SendTo(Packet, Size, Sent, *Destination);
}
