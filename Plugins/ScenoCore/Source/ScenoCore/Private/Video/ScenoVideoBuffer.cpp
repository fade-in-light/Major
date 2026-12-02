// Copyright Epic Games, Inc. All Rights Reserved.

#include "Video/ScenoVideoBuffer.h"

#include "Engine/Texture2D.h"
#include "Misc/FileHelper.h"
#include "Tracking/ScenoTrackingLog.h"

DEFINE_LOG_CATEGORY(LogScenoVideo);

void FScenoVideoBufferCore::Configure(int32 InWidth, int32 InHeight, int32 InBytesPerPixel)
{
	Width = FMath::Max(0, InWidth);
	Height = FMath::Max(0, InHeight);
	BytesPerPixel = FMath::Max(1, InBytesPerPixel);

	Slots.SetNum(NumSlots);
	const int32 NumBytes = GetNumBytes();
	for (TArray<uint8>& Slot : Slots)
	{
		Slot.SetNumUninitialized(NumBytes);
	}

	WriteSlot = 0;
	Latest.store(-1, std::memory_order_relaxed);
	Reading.store(-1, std::memory_order_relaxed);
	ResetCounters();
}

void FScenoVideoBufferCore::ResetCounters()
{
	Pushed.store(0, std::memory_order_relaxed);
	Dropped.store(0, std::memory_order_relaxed);
	Consumed.store(0, std::memory_order_relaxed);
	Overwritten.store(0, std::memory_order_relaxed);
}

uint8* FScenoVideoBufferCore::AcquireWriteBuffer()
{
	if (Slots.Num() != NumSlots || GetNumBytes() <= 0)
	{
		return nullptr;
	}

	const int32 Next = (WriteSlot + 1) % NumSlots;
	if (Next == Latest.load(std::memory_order_acquire) || Next == Reading.load(std::memory_order_acquire))
	{
		// Les trois emplacements sont utilises : la frame est abandonnee plutot que
		// d'ecraser une frame en cours de lecture (aucune dechirure possible).
		Dropped.fetch_add(1, std::memory_order_relaxed);
		return nullptr;
	}

	WriteSlot = Next;
	return Slots[Next].GetData();
}

void FScenoVideoBufferCore::Publish()
{
	const int32 Previous = Latest.exchange(WriteSlot, std::memory_order_acq_rel);
	if (Previous >= 0)
	{
		Overwritten.fetch_add(1, std::memory_order_relaxed);
	}
	Pushed.fetch_add(1, std::memory_order_relaxed);
}

const uint8* FScenoVideoBufferCore::AcquireReadBuffer(int32& OutSlot)
{
	const int32 Slot = Latest.exchange(-1, std::memory_order_acq_rel);
	if (Slot < 0 || !Slots.IsValidIndex(Slot))
	{
		OutSlot = INDEX_NONE;
		return nullptr;
	}

	Reading.store(Slot, std::memory_order_release);
	OutSlot = Slot;
	Consumed.fetch_add(1, std::memory_order_relaxed);
	return Slots[Slot].GetData();
}

void FScenoVideoBufferCore::ReleaseReadBuffer(int32 InSlot)
{
	if (Reading.load(std::memory_order_acquire) == InSlot)
	{
		Reading.store(-1, std::memory_order_release);
	}
}

FScenoVideoSink::FScenoVideoSink() = default;

FScenoVideoSink::~FScenoVideoSink()
{
	ReleaseUploadSlots();
}

void FScenoVideoSink::EnsureUploadSlots()
{
	const int32 NumBytes = Buffer.GetNumBytes();
	for (int32 Index = 0; Index < 2; ++Index)
	{
		if (UploadSlots[Index].Data == nullptr && NumBytes > 0)
		{
			UploadSlots[Index].Data = static_cast<uint8*>(FMemory::Malloc(NumBytes));
			UploadSlots[Index].bBusy.store(false, std::memory_order_relaxed);
		}
	}
}

void FScenoVideoSink::ReleaseUploadSlots()
{
	for (int32 Index = 0; Index < 2; ++Index)
	{
		if (UploadSlots[Index].Data != nullptr)
		{
			FMemory::Free(UploadSlots[Index].Data);
			UploadSlots[Index].Data = nullptr;
			UploadSlots[Index].bBusy.store(false, std::memory_order_relaxed);
		}
	}
}

bool FScenoVideoSink::SetFormat(int32 InWidth, int32 InHeight)
{
	if (InWidth <= 0 || InHeight <= 0)
	{
		return false;
	}

	if (Texture != nullptr && Texture->GetSizeX() == InWidth && Texture->GetSizeY() == InHeight)
	{
		return true;
	}

	ReleaseUploadSlots();
	Buffer.Configure(InWidth, InHeight, 4);
	EnsureUploadSlots();

	Texture = UTexture2D::CreateTransient(InWidth, InHeight, PF_B8G8R8A8);
	if (Texture == nullptr)
	{
		return false;
	}

	Texture->SRGB = true;
	Texture->NeverStream = true;
	Texture->Filter = TF_Nearest;
	Texture->AddressX = TA_Clamp;
	Texture->AddressY = TA_Clamp;
	Texture->UpdateResource();

	UE_LOG(LogScenoVideo, Log, TEXT("[ScenoVideo] Texture de sortie %dx%d creee."), InWidth, InHeight);
	return true;
}

bool FScenoVideoSink::PushFrame(const uint8* Bgra, int32 InWidth, int32 InHeight, double SourceSeconds)
{
	if (Bgra == nullptr || InWidth <= 0 || InHeight <= 0)
	{
		return false;
	}

	if (Buffer.GetWidth() != InWidth || Buffer.GetHeight() != InHeight)
	{
		// Changement de format : la texture est recreee par SetFormat cote game thread.
		return false;
	}

	uint8* Target = Buffer.AcquireWriteBuffer();
	if (Target == nullptr)
	{
		return false;
	}

	FMemory::Memcpy(Target, Bgra, Buffer.GetNumBytes());
	SlotSourceSeconds[Buffer.GetWriteSlotIndex()] = SourceSeconds;
	Buffer.Publish();
	return true;
}

bool FScenoVideoSink::FlushToTexture()
{
	if (Texture == nullptr)
	{
		return false;
	}

	int32 Slot = INDEX_NONE;
	const uint8* Source = Buffer.AcquireReadBuffer(Slot);
	if (Source == nullptr)
	{
		return false;
	}

	FUploadSlot& Upload = UploadSlots[NextUploadSlot];
	bool bEnqueued = false;

	if (Upload.Data != nullptr && !Upload.bBusy.load(std::memory_order_acquire))
	{
		FMemory::Memcpy(Upload.Data, Source, Buffer.GetNumBytes());
		Upload.bBusy.store(true, std::memory_order_release);
		NextUploadSlot = (NextUploadSlot + 1) % 2;

		FUpdateTextureRegion2D* Region = new FUpdateTextureRegion2D(
			0, 0, 0, 0, static_cast<uint32>(Buffer.GetWidth()), static_cast<uint32>(Buffer.GetHeight()));

		FUploadSlot* UploadSlotPtr = &Upload;
		Texture->UpdateTextureRegions(0, 1, Region, Buffer.GetBytesPerRow(), Buffer.GetBytesPerPixel(), Upload.Data,
			[UploadSlotPtr](uint8* /*SrcData*/, const FUpdateTextureRegion2D* Regions)
			{
				UploadSlotPtr->bBusy.store(false, std::memory_order_release);
				delete Regions;
			});

		const float LatencyMs = static_cast<float>((FPlatformTime::Seconds() - SlotSourceSeconds[Slot]) * 1000.0);
		LastLatencyMs = LatencyMs;
		LatencySumMs += LatencyMs;
		++LatencyCount;
		bEnqueued = true;
	}
	else
	{
		SkippedUploads.fetch_add(1, std::memory_order_relaxed);
	}

	Buffer.ReleaseReadBuffer(Slot);
	return bEnqueued;
}

bool FScenoVideoSink::CopyLatestFrame(TArray<uint8>& OutBgra, int32& OutWidth, int32& OutHeight)
{
	int32 Slot = INDEX_NONE;
	const uint8* Source = Buffer.AcquireReadBuffer(Slot);
	if (Source == nullptr)
	{
		return false;
	}

	OutBgra.SetNumUninitialized(Buffer.GetNumBytes(), EAllowShrinking::No);
	FMemory::Memcpy(OutBgra.GetData(), Source, Buffer.GetNumBytes());
	OutWidth = Buffer.GetWidth();
	OutHeight = Buffer.GetHeight();
	Buffer.ReleaseReadBuffer(Slot);
	return true;
}

float FScenoVideoSink::GetMeanLatencyMs() const
{
	return LatencyCount > 0 ? static_cast<float>(LatencySumMs / LatencyCount) : 0.f;
}


void ScenoVideoFrames::BuildTestPattern(uint8* Bgra, int32 Width, int32 Height)
{
	if (Bgra == nullptr || Width <= 0 || Height <= 0)
	{
		return;
	}

	const float WidthScale = 255.f / FMath::Max(1, Width - 1);
	const float HeightScale = 255.f / FMath::Max(1, Height - 1);

	for (int32 Y = 0; Y < Height; ++Y)
	{
		uint8* Row = Bgra + Y * Width * 4;
		for (int32 X = 0; X < Width; ++X)
		{
			const bool bChecker = (((X / 64) + (Y / 64)) & 1) != 0;
			Row[X * 4 + 0] = static_cast<uint8>(X * WidthScale);   // B
			Row[X * 4 + 1] = static_cast<uint8>(Y * HeightScale);  // G
			Row[X * 4 + 2] = bChecker ? 96 : 24;                   // R
			Row[X * 4 + 3] = 255;                                  // A
		}
	}

	// Reperes blancs aux quatre coins : ils servent de mire a la calibration 4 points et
	// restent visibles apres le fondu de bord d'une surface de mapping.
	const int32 Mark = FMath::Max(8, FMath::Min(Width, Height) / 12);
	for (int32 Y = 0; Y < Mark; ++Y)
	{
		uint8* TopRow = Bgra + Y * Width * 4;
		uint8* BottomRow = Bgra + (Height - 1 - Y) * Width * 4;
		for (int32 X = 0; X < Mark; ++X)
		{
			FMemory::Memcpy(TopRow + X * 4, "\xFF\xFF\xFF\xFF", 4);
			FMemory::Memcpy(TopRow + (Width - 1 - X) * 4, "\xFF\xFF\xFF\xFF", 4);
			FMemory::Memcpy(BottomRow + X * 4, "\xFF\xFF\xFF\xFF", 4);
			FMemory::Memcpy(BottomRow + (Width - 1 - X) * 4, "\xFF\xFF\xFF\xFF", 4);
		}
	}
}

bool ScenoVideoFrames::SaveBmp(const FString& Path, const uint8* Bgra, int32 Width, int32 Height)
{
	if (Bgra == nullptr || Width <= 0 || Height <= 0)
	{
		return false;
	}

	const int32 RowBytes = Width * 3;
	const int32 Padding = (4 - (RowBytes % 4)) % 4;
	const int32 ImageSize = (RowBytes + Padding) * Height;
	const int32 FileSize = 54 + ImageSize;

	TArray<uint8> File;
	File.SetNumZeroed(FileSize);

	auto WriteU16 = [&File](int32 Offset, uint16 Value)
	{
		File[Offset] = static_cast<uint8>(Value & 0xFF);
		File[Offset + 1] = static_cast<uint8>((Value >> 8) & 0xFF);
	};
	auto WriteU32 = [&File](int32 Offset, uint32 Value)
	{
		for (int32 Shift = 0; Shift < 32; Shift += 8)
		{
			File[Offset + Shift / 8] = static_cast<uint8>((Value >> Shift) & 0xFF);
		}
	};

	File[0] = 'B';
	File[1] = 'M';
	WriteU32(2, static_cast<uint32>(FileSize));
	WriteU32(10, 54);
	WriteU32(14, 40);
	WriteU32(18, static_cast<uint32>(Width));
	WriteU32(22, static_cast<uint32>(Height));
	WriteU16(26, 1);
	WriteU16(28, 24);
	WriteU32(34, static_cast<uint32>(ImageSize));

	uint8* Pixels = File.GetData() + 54;
	for (int32 Row = 0; Row < Height; ++Row)
	{
		// BMP : lignes de bas en haut.
		const int32 SourceRow = Height - 1 - Row;
		uint8* Destination = Pixels + Row * (RowBytes + Padding);
		const uint8* Source = Bgra + SourceRow * Width * 4;
		for (int32 Column = 0; Column < Width; ++Column)
		{
			Destination[Column * 3 + 0] = Source[Column * 4 + 0];
			Destination[Column * 3 + 1] = Source[Column * 4 + 1];
			Destination[Column * 3 + 2] = Source[Column * 4 + 2];
		}
	}

	const FString Directory = FPaths::GetPath(Path);
	if (!Directory.IsEmpty())
	{
		IFileManager::Get().MakeDirectory(*Directory, true);
	}
	return FFileHelper::SaveArrayToFile(File, *Path);
}
